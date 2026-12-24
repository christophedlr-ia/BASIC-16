/*
 * BASIC-16 runtime: READ / RESTORE (DATA) and INPUT / LINE INPUT.
 *
 * A module's BC_DS holds, for each DATA statement, the code offset of the
 * statement (a word), its text and a 0 byte; the list ends with FFFFh
 * then 01h. Header offset 0Ch points to the first text. Each module has
 * its own read position, kept here by code segment.
 *
 * INPUT reads and checks a whole line (B$INPP); the B$RDxx calls that
 * follow take its items in turn instead of DATA items, until B$PEOS.
 */
#include "rt.h"

#define NMOD 16
static struct {
    ushort cs;
    const char *pos;                /* next item; the word before the
                                       text of its DATA is FFFFh at the end */
} mods[NMOD];

/* INPUT: the line, and its items */
#define LINE_MAX 256
#define ITEMS_MAX 64
static char line[LINE_MAX + 1];
static ushort line_len;
static struct {
    ushort start, len;
    uchar quoted;
} items[ITEMS_MAX];
static int n_items, next_item;
static int input_mode;

void (*in_num)(int type, void *v);
void (*in_str)(char __far *p, ushort len);
void (*in_line)(char __far *p, ushort len);

static const char *module_start(ushort cs)
{
    return (const char *)*(const ushort __far *)MK_FP(cs, MH_DATA);
}

static int module_slot(ushort cs)
{
    int i;
    for (i = 0; i < NMOD; ++i)
        if (mods[i].cs == cs)
            return i;
    for (i = 0; i < NMOD; ++i)
        if (!mods[i].cs) {
            mods[i].cs = cs;
            mods[i].pos = module_start(cs);
            return i;
        }
    rt_error(E_MEMORY);
    return 0;
}

/* CLEAR, RUN: RESTORE for every module */
void data_reset(void)
{
    int i;
    for (i = 0; i < NMOD; ++i)
        mods[i].cs = 0;
}

#define AT_END(p) (*(const ushort *)((p) - 2) == 0xFFFFu)

/* the next DATA item of the calling module */
static void data_item(const char **s, ushort *n, int *quoted)
{
    int m = module_slot(rt_caller());
    const char *p = mods[m].pos, *e;
    if (AT_END(p))
        rt_error(E_DATA);
    while (*p == ' ' || *p == '\t')
        ++p;
    if (*p == '"') {
        *s = ++p;
        while (*p && *p != '"')
            ++p;
        *n = (ushort)(p - *s);
        *quoted = 1;
        if (*p == '"')
            ++p;
        while (*p && *p != ',')
            ++p;
    } else {
        *s = p;
        while (*p && *p != ',')
            ++p;
        e = p;
        while (e > *s && (e[-1] == ' ' || e[-1] == '\t'))
            --e;
        *n = (ushort)(e - *s);
        *quoted = 0;
    }
    if (*p == ',')
        ++p;
    else
        p += 3;                     /* the 0, then the next DATA's offset */
    mods[m].pos = p;
}

static void get_item(const char **s, ushort *n, int *quoted)
{
    if (input_mode) {
        if (next_item >= n_items)
            rt_error(E_DATA);
        *s = line + items[next_item].start;
        *n = items[next_item].len;
        *quoted = items[next_item].quoted;
        ++next_item;
        return;
    }
    data_item(s, n, quoted);
}

#pragma aux (bcproc) B_RSTA "B$RSTA"
void __far B_RSTA(void)
{
    ushort cs = rt_caller();
    mods[module_slot(cs)].pos = module_start(cs);
}

/* RESTORE label: from the first DATA at or after the label's offset */
#pragma aux (bcproc) B_RSTB "B$RSTB"
void __far B_RSTB(ushort label)
{
    ushort cs = rt_caller();
    const char *p = module_start(cs);
    while (!AT_END(p) && *(const ushort *)(p - 2) < label) {
        while (*p)
            ++p;
        p += 3;
    }
    mods[module_slot(cs)].pos = p;
}

/* ------------------------------------------------------------------ */
/* Numbers */

/*
 * Parses a number into *v: decimal with an optional fraction and
 * exponent, rounded to the nearest integer (half to even), or &H / &O.
 * Returns 0 on success, E_SYNTAX or E_OVERFLOW.
 */
static int parse_long(const char *p, ushort n, long *v)
{
    const char *e = p + n;
    int neg = 0, frac = 0, exp = 0, seen_point = 0;
    unsigned long m = 0;
    int dropped = 0, half = 0, rest = 0;
    while (p < e && (*p == ' ' || *p == '\t'))
        ++p;
    while (e > p && (e[-1] == ' ' || e[-1] == '\t'))
        --e;
    if (p == e) {
        *v = 0;
        return 0;
    }
    if (*p == '&') {
        int shift = 4;
        ++p;
        if (p < e && (*p == 'H' || *p == 'h'))
            ++p;
        else {
            shift = 3;
            if (p < e && (*p == 'O' || *p == 'o'))
                ++p;
        }
        if (p == e)
            return E_SYNTAX;
        for (; p < e; ++p) {
            int d;
            char c = *p;
            if (c >= '0' && c <= '9')
                d = c - '0';
            else if (shift == 4 && c >= 'A' && c <= 'F')
                d = c - 'A' + 10;
            else if (shift == 4 && c >= 'a' && c <= 'f')
                d = c - 'a' + 10;
            else
                return E_SYNTAX;
            if (d >= (1 << shift) || (m >> (32 - shift)))
                return d >= (1 << shift) ? E_SYNTAX : E_OVERFLOW;
            m = (m << shift) | d;
        }
        *v = (long)m;
        return 0;
    }
    if (*p == '-' || *p == '+') {
        neg = *p == '-';
        ++p;
    }
    for (; p < e; ++p) {
        char c = *p;
        if (c >= '0' && c <= '9') {
            if (seen_point)
                ++frac;
            if (m < 429496729UL) {
                m = m * 10 + (c - '0');
            } else {
                /* too many digits: only the rounding needs them */
                if (!seen_point)
                    ++dropped;
                else
                    --frac;
                if (!half && !rest)
                    half = c - '0';
                else if (c != '0')
                    rest = 1;
            }
        } else if (c == '.' && !seen_point) {
            seen_point = 1;
        } else if (c == 'E' || c == 'e' || c == 'D' || c == 'd') {
            int eneg = 0;
            ++p;
            if (p < e && (*p == '-' || *p == '+')) {
                eneg = *p == '-';
                ++p;
            }
            for (; p < e && *p >= '0' && *p <= '9'; ++p)
                if (exp < 1000)
                    exp = exp * 10 + (*p - '0');
            if (eneg)
                exp = -exp;
            break;
        } else if ((c == '%' || c == '&' || c == '!' || c == '#') &&
                   p + 1 == e) {
            break;
        } else {
            return E_SYNTAX;
        }
    }
    if (p < e)
        return E_SYNTAX;
    exp += dropped - frac;
    /* m * 10^exp, rounded */
    while (exp > 0) {
        if (m > 429496729L)
            return E_OVERFLOW;
        m *= 10;
        --exp;
    }
    if (exp < 0) {
        /* divide, keeping what rounding needs */
        while (exp < 0) {
            int d = (int)(m % 10);
            if (half)
                rest = 1;
            half = d;
            m /= 10;
            ++exp;
        }
    }
    if (half > 5 || (half == 5 && (rest || (m & 1))))
        ++m;
    if (m > 2147483648UL || (m == 2147483648UL && !neg))
        return E_OVERFLOW;
    *v = neg ? -(long)m : (long)m;
    return 0;
}

static long read_number(void)
{
    const char *s;
    ushort n;
    int quoted, r;
    long v;
    get_item(&s, &n, &quoted);
    if (quoted)
        rt_error(E_SYNTAX);
    r = parse_long(s, n, &v);
    if (r)
        rt_error(r);
    return v;
}

#pragma aux (bcproc) B_RDI2 "B$RDI2"
void __far B_RDI2(int __far *p)
{
    long v;
    if (in_num) {
        in_num(2, &v);
        *p = (int)v;
        return;
    }
    v = read_number();
    if (v < -32768L || v > 32767L)
        rt_error(E_OVERFLOW);
    *p = (int)v;
}

#pragma aux (bcproc) B_RDI4 "B$RDI4"
void __far B_RDI4(long __far *p)
{
    long v;
    if (in_num)
        in_num(0x14, &v);
    else
        v = read_number();
    *p = v;
}

/* SINGLE, DOUBLE, CURRENCY (type codes as in the INPUT table) */
static void read_typed(void __far *p, int type, ushort size)
{
    const char *s;
    ushort n, i;
    int quoted, r;
    uchar v[8];
    if (in_num) {
        in_num(type, v);
    } else {
        get_item(&s, &n, &quoted);
        if (quoted)
            rt_error(E_SYNTAX);
        r = num_parse(s, n, type, v);
        if (r)
            rt_error(r);
    }
    for (i = 0; i < size; ++i)
        ((uchar __far *)p)[i] = v[i];
}

#pragma aux (bcproc) B_RDR4 "B$RDR4"
void __far B_RDR4(void __far *p) { read_typed(p, 4, 4); }
#pragma aux (bcproc) B_RDR8 "B$RDR8"
void __far B_RDR8(void __far *p) { read_typed(p, 8, 8); }
#pragma aux (bcproc) B_RDCY "B$RDCY"
void __far B_RDCY(void __far *p) { read_typed(p, 0x18, 8); }

/* a string: len 0 for a descriptor (DGROUP), else a fixed string */
#pragma aux (bcproc) B_RDSD "B$RDSD"
void __far B_RDSD(char __far *p, ushort len)
{
    const char *s;
    ushort n, i;
    int quoted;
    if (in_str) {
        in_str(p, len);
        return;
    }
    get_item(&s, &n, &quoted);
    if (!len) {
        str_set((SD *)(ushort)(unsigned long)p, s, n);
        return;
    }
    for (i = 0; i < len; ++i)
        p[i] = i < n ? s[i] : ' ';
}

/* ------------------------------------------------------------------ */
/* INPUT */

/* reads a line from standard input (without CR LF); echoes it when the
   input is not the console */
static void read_line(int newline)
{
    char c;
    line_len = 0;
    if (con_in() && con_out()) {
        line_len = con_line(line, LINE_MAX);
        line[line_len] = 0;
        if (newline)
            out_newline();
        return;
    }
    for (;;) {
        if (dos_read(0, &c, 1) != 1) {
            if (!line_len)
                rt_error(62);       /* Input past end of file */
            break;
        }
        if (c == '\r')
            continue;
        if (c == '\n')
            break;
        if (c == 26 && !con_in()) {
            if (!line_len)
                rt_error(62);
            break;
        }
        if (line_len < LINE_MAX)
            line[line_len++] = c;
    }
    line[line_len] = 0;
    if (!con_in())
        out_bytes(line, line_len);
    if (newline)
        out_newline();
}

static void prompt_out(SD *prompt, int question)
{
    out_bytes(prompt->p, prompt->len);
    if (question)
        out_bytes("? ", 2);
}

/* splits line into items; 0 if their number is not n */
static int split(int n)
{
    ushort p = 0;
    n_items = 0;
    for (;;) {
        ushort s, e;
        uchar q = 0;
        while (p < line_len && (line[p] == ' ' || line[p] == '\t'))
            ++p;
        if (p < line_len && line[p] == '"') {
            s = ++p;
            while (p < line_len && line[p] != '"')
                ++p;
            e = p;
            q = 1;
            if (p < line_len)
                ++p;
            while (p < line_len && (line[p] == ' ' || line[p] == '\t'))
                ++p;
            if (p < line_len && line[p] != ',')
                return 0;
        } else {
            s = p;
            while (p < line_len && line[p] != ',')
                ++p;
            e = p;
            while (e > s && (line[e - 1] == ' ' || line[e - 1] == '\t'))
                --e;
        }
        if (n_items >= ITEMS_MAX)
            return 0;
        items[n_items].start = s;
        items[n_items].len = e - s;
        items[n_items].quoted = q;
        ++n_items;
        if (p >= line_len)
            break;
        ++p;                        /* the comma */
    }
    return n_items == n;
}

/*
 * B$INPP(prompt, far table): the table is the number of variables + 1, 0,
 * flags (1: no "? ", 2: no new line), then a type code per variable.
 */
#pragma aux (bcproc) B_INPP "B$INPP"
void __far B_INPP(SD *prompt, const uchar __far *table)
{
    int n = table[0] - 1, i;
    uchar flags = table[2];
    for (;;) {
        int ok;
        prompt_out(prompt, !(flags & 1));
        read_line(!(flags & 2));
        ok = split(n);
        for (i = 0; ok && i < n; ++i) {
            uchar t = table[3 + i];
            long v;
            if (t == 3)
                continue;
            if (items[i].quoted)
                ok = 0;
            else if (t == 4 || t == 8 || t == 0x18) {
                uchar tmp[8];
                if (num_parse(line + items[i].start, items[i].len, t, tmp))
                    ok = 0;
            } else if (parse_long(line + items[i].start, items[i].len, &v))
                ok = 0;
            else if (t == 2 && (v < -32768L || v > 32767L))
                ok = 0;
        }
        if (ok)
            break;
        if (flags & 2)
            out_newline();
        out_bytes("Redo from start", 15);
        out_newline();
    }
    str_done(prompt);
    input_mode = 1;
    next_item = 0;
}

void input_end(void)
{
    input_mode = 0;
    in_num = 0;
    in_str = 0;
    in_line = 0;
}

int input_long(long *v)
{
    read_line(1);
    return parse_long(line, line_len, v);
}

/* LINE INPUT: B$LNIN(prompt, far address of v$, length, flags) */
#pragma aux (bcproc) B_LNIN "B$LNIN"
void __far B_LNIN(SD *prompt, char __far *p, ushort len, ushort flags)
{
    ushort i;
    if (in_line) {
        str_done(prompt);
        in_line(p, len);
        input_end();
        return;
    }
    prompt_out(prompt, 0);
    str_done(prompt);
    read_line(!(flags & 2));
    if (!len) {
        str_set((SD *)(ushort)(unsigned long)p, line, line_len);
        return;
    }
    for (i = 0; i < len; ++i)
        p[i] = i < line_len ? line[i] : ' ';
}
