/*
 * BASIC-16 runtime: SINGLE, DOUBLE and CURRENCY values (formatting,
 * parsing, PRINT, STR$, VAL, READ, RND, TIMER, CURRENCY products).
 *
 * The C code does not compute with floating-point types: fpu.asm does
 * that on the coprocessor (decimal digits, powers of ten). A SINGLE is
 * handled as its 4 bytes, a DOUBLE and a CURRENCY as 8 (Q8).
 *
 * As BC 7.1's runtime prints them (observed): 7 significant digits for a
 * SINGLE, 15 for a DOUBLE, rounded half up, trailing zeros dropped.
 * With value = 0.d1d2...dn x 10^E, the number is written in fixed
 * notation when E <= P (the precision) and, for E <= 0, when -E + n <= P;
 * otherwise as d1.d2...dnE+xx (D+xx for a DOUBLE), with at least two
 * exponent digits. A CURRENCY is always in fixed notation, with up to 4
 * decimals.
 */
#include "rt.h"

typedef struct Q8 {
    ushort w[4];
} Q8;

/* fpu.asm */
int __far fp_digits(const void *v, int kind, int ndig, char *out);
#pragma aux fp_digits "*" parm [si] [ax] [cx] [di] value [ax] \
    modify [ax bx cx dx]
int __far fp_make(const ushort *m, int e, void *out, int kind);
#pragma aux fp_make "*" parm [si] [ax] [di] [cx] value [ax] \
    modify [ax bx cx dx]
void __far fp_cy_double(const void *cy, void *d);
#pragma aux fp_cy_double "*" parm [si] [di] modify [ax bx cx dx]
int __far fp_double_cy(const void *d, void *cy);
#pragma aux fp_double_cy "*" parm [si] [di] value [ax] modify [ax bx cx dx]

long __far fp_long(const void *d);  /* rounded; out of range 80000000h */
#pragma aux fp_long "*" parm [si] value [dx ax]
void __far fp_single(const void *d, void *s);
#pragma aux fp_single "*" parm [si] [di]
void __far fp_double(const void *s, void *d);
#pragma aux fp_double "*" parm [si] [di]

#define FP_ZERO ((int)0x8000)

/* ------------------------------------------------------------------ */
/* 64-bit integers as 4 words, low first */

static void q_zero(ushort *q)
{
    q[0] = q[1] = q[2] = q[3] = 0;
}

static int q_is_zero(const ushort *q)
{
    return !(q[0] | q[1] | q[2] | q[3]);
}

static void q_neg(ushort *q)
{
    int i;
    unsigned long c = 1;
    for (i = 0; i < 4; ++i) {
        c += (ushort)~q[i];
        q[i] = (ushort)c;
        c >>= 16;
    }
}

/* q = q * 10 + d; returns the carry out (non-zero: overflow) */
static ushort q_mul10(ushort *q, ushort d)
{
    int i;
    unsigned long c = d;
    for (i = 0; i < 4; ++i) {
        c += (unsigned long)q[i] * 10;
        q[i] = (ushort)c;
        c >>= 16;
    }
    return (ushort)c;
}

/* q = q / 10; returns the remainder */
static ushort q_div10(ushort *q)
{
    int i;
    unsigned long r = 0;
    for (i = 3; i >= 0; --i) {
        unsigned long cur = (r << 16) | q[i];
        q[i] = (ushort)(cur / 10);
        r = cur % 10;
    }
    return (ushort)r;
}

static void q_inc(ushort *q)
{
    int i;
    for (i = 0; i < 4; ++i)
        if (++q[i])
            break;
}

/* ------------------------------------------------------------------ */
/* Formatting: buf gets the sign (' ' or '-') and the number */

static int put_exp(char *buf, int n, char letter, int e)
{
    char tmp[6];
    int k = 0;
    buf[n++] = letter;
    buf[n++] = e < 0 ? '-' : '+';
    if (e < 0)
        e = -e;
    do {
        tmp[k++] = (char)('0' + e % 10);
        e /= 10;
    } while (e);
    if (k < 2)
        tmp[k++] = '0';
    while (k)
        buf[n++] = tmp[--k];
    return n;
}

/* kind 4: SINGLE, 8: DOUBLE (v: its bytes) */
int fmt_float(char *buf, int kind, const void *v)
{
    int prec = kind == 4 ? 7 : 15;
    char d[16];
    int e, nd, ie, n = 0, i;
    int neg = (((const uchar *)v)[kind - 1] & 0x80) != 0;
    const ushort *w = (const ushort *)v;
    const char *sp = 0;
    /* infinities and NaNs, as QBX prints them: 1.#INF, -1.#IND (the
       coprocessor's NaN), 1.#QNAN */
    if (kind == 4 ? (w[1] & 0x7F80) == 0x7F80 : (w[3] & 0x7FF0) == 0x7FF0) {
        int inf, ind;
        if (kind == 4) {
            inf = !(w[1] & 0x7F) && !w[0];
            ind = (w[1] & 0x7F) == 0x40 && !w[0];
        } else {
            inf = !(w[3] & 0xF) && !w[2] && !w[1] && !w[0];
            ind = (w[3] & 0xF) == 8 && !w[2] && !w[1] && !w[0];
        }
        sp = inf ? "1.#INF" : neg && ind ? "1.#IND" : "1.#QNAN";
        buf[n++] = neg ? '-' : ' ';
        while (*sp)
            buf[n++] = *sp++;
        return n;
    }
    e = fp_digits(v, kind, prec, d);
    if (e == FP_ZERO) {
        buf[0] = ' ';
        buf[1] = '0';
        return 2;
    }
    buf[n++] = neg ? '-' : ' ';
    nd = prec;
    while (nd > 1 && d[nd - 1] == '0')
        --nd;
    ie = e + 1;                     /* 0.d1d2... x 10^ie */
    if (ie > prec || (ie <= 0 && nd - ie > prec)) {
        buf[n++] = d[0];
        if (nd > 1) {
            buf[n++] = '.';
            for (i = 1; i < nd; ++i)
                buf[n++] = d[i];
        }
        return put_exp(buf, n, kind == 4 ? 'E' : 'D', e);
    }
    if (ie <= 0) {
        buf[n++] = '.';
        for (i = ie; i < 0; ++i)
            buf[n++] = '0';
        for (i = 0; i < nd; ++i)
            buf[n++] = d[i];
        return n;
    }
    for (i = 0; i < ie; ++i)
        buf[n++] = i < nd ? d[i] : '0';
    if (nd > ie) {
        buf[n++] = '.';
        for (i = ie; i < nd; ++i)
            buf[n++] = d[i];
    }
    return n;
}

int fmt_cy(char *buf, const ushort *cy)
{
    ushort q[4];
    char tmp[24];
    int k = 0, n = 0, i, fr;
    q[0] = cy[0];
    q[1] = cy[1];
    q[2] = cy[2];
    q[3] = cy[3];
    buf[n++] = (q[3] & 0x8000) ? '-' : ' ';
    if (q[3] & 0x8000)
        q_neg(q);
    if (q_is_zero(q)) {
        buf[n++] = '0';
        return n;
    }
    for (i = 0; i < 4; ++i)
        tmp[k++] = (char)('0' + q_div10(q));
    while (!q_is_zero(q))
        tmp[k++] = (char)('0' + q_div10(q));
    for (i = k - 1; i >= 4; --i)
        buf[n++] = tmp[i];
    fr = 0;
    while (fr < 4 && tmp[fr] == '0')
        ++fr;
    if (fr < 4) {
        buf[n++] = '.';
        for (i = 3; i >= fr; --i)
            buf[n++] = tmp[i];
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* Parsing */

#define MAXD 40

typedef struct Num {
    char d[MAXD];                   /* significant digits, no leading 0 */
    int nd;
    int e;                          /* value = 0.d1d2... x 10^e */
    int neg;
    int ext;                        /* digits beyond MAXD were not 0 */
    int hex;                        /* &H / &O: value in hv */
    long hv;
} Num;

static Num num;

static int is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\n';
}

/*
 * Scans a number. Strict (READ, INPUT): blanks around it, an optional
 * type character at the end, nothing else; returns E_SYNTAX or
 * E_OVERFLOW (&H out of range). Loose (VAL): blanks anywhere are
 * ignored and the scan stops at the first character that does not fit;
 * a sign before &H is a Type mismatch.
 */
static int scan_num(const char *p, ushort n, int strict, Num *r)
{
    const char *e = p + n;
    int seen_point = 0, any = 0, exp = 0;
    r->nd = 0;
    r->e = 0;
    r->neg = 0;
    r->ext = 0;
    r->hex = 0;
#define SKIP() do { if (!strict) while (p < e && is_blank(*p)) ++p; } while (0)
    while (p < e && is_blank(*p))
        ++p;
    if (strict)
        while (e > p && is_blank(e[-1]))
            --e;
    if (p < e && (*p == '-' || *p == '+')) {
        r->neg = *p == '-';
        ++p;
        SKIP();
        if (!strict && p < e && *p == '&')
            return E_TYPE;
    }
    if (p < e && *p == '&') {
        int shift = 3, digits = 0;
        unsigned long m = 0;
        ++p;
        SKIP();
        if (p < e && (*p == 'H' || *p == 'h')) {
            shift = 4;
            ++p;
        } else if (p < e && (*p == 'O' || *p == 'o')) {
            ++p;
        }
        for (;;) {
            int d;
            char c;
            SKIP();
            if (p >= e)
                break;
            c = *p;
            if (c >= '0' && c <= '9')
                d = c - '0';
            else if (shift == 4 && c >= 'A' && c <= 'F')
                d = c - 'A' + 10;
            else if (shift == 4 && c >= 'a' && c <= 'f')
                d = c - 'a' + 10;
            else
                d = 99;
            if (d >= (1 << shift)) {
                if (strict && !(p + 1 == e && (c == '%' || c == '&')))
                    return E_SYNTAX;
                break;
            }
            if (m >> (32 - shift))
                return E_OVERFLOW;
            m = (m << shift) | d;
            ++digits;
            ++p;
        }
        if (strict && !digits)
            return E_SYNTAX;
        r->hex = 1;
        r->hv = m <= 0xFFFFUL ? (long)(short)(ushort)m : (long)m;
        return 0;
    }
    for (;;) {
        char c;
        SKIP();
        if (p >= e)
            break;
        c = *p;
        if (c >= '0' && c <= '9') {
            any = 1;
            if (seen_point && !r->nd && c == '0') {
                --r->e;             /* leading zeros of a fraction */
            } else if (r->nd || c != '0') {
                if (r->nd < MAXD)
                    r->d[r->nd++] = c;
                else if (c != '0')
                    r->ext = 1;
                if (!seen_point)
                    ++r->e;
            }
            ++p;
        } else if (c == '.' && !seen_point) {
            seen_point = 1;
            ++p;
        } else if (c == 'E' || c == 'e' || c == 'D' || c == 'd') {
            int eneg = 0;
            ++p;
            SKIP();
            if (p < e && (*p == '-' || *p == '+')) {
                eneg = *p == '-';
                ++p;
            }
            for (;;) {
                SKIP();
                if (p >= e || *p < '0' || *p > '9')
                    break;
                if (exp < 10000)
                    exp = exp * 10 + (*p - '0');
                ++p;
            }
            if (eneg)
                exp = -exp;
            break;
        } else {
            break;
        }
    }
    (void)any;
    if (strict && p < e) {
        char c = *p;
        if (!(p + 1 == e && (c == '%' || c == '&' || c == '!' || c == '#' ||
                             c == '@')))
            return E_SYNTAX;
    }
    if (r->nd)
        r->e += exp;
    else
        r->e = 0;
    return 0;
#undef SKIP
}

/* the scanned number as a SINGLE (kind 4) or DOUBLE in out */
static int num_float(const Num *r, int kind, void *out)
{
    ushort m[4];
    int i, k, e;
    q_zero(m);
    if (r->hex) {
        long v = r->hv;
        int neg = v < 0;
        unsigned long u = neg ? 0 - (unsigned long)v : (unsigned long)v;
        m[0] = (ushort)u;
        m[1] = (ushort)(u >> 16);
        if (neg)
            q_neg(m);
        return fp_make(m, 0, out, kind) ? E_OVERFLOW : 0;
    }
    k = r->nd < 18 ? r->nd : 18;
    for (i = 0; i < k; ++i)
        q_mul10(m, (ushort)(r->d[i] - '0'));
    if (r->nd > 18 && r->d[18] >= '5')
        q_inc(m);
    e = r->e - k;
    if (!k || r->e < -400)
        e = 0, q_zero(m);
    else if (r->e > 400)
        return E_OVERFLOW;
    if (r->neg)
        q_neg(m);
    return fp_make(m, e, out, kind) ? E_OVERFLOW : 0;
}

/* the scanned number as a CURRENCY (rounded to even) */
static int num_cy(const Num *r, ushort *q)
{
    int k, i, half = 0, rest = r->ext;
    q_zero(q);
    if (r->hex) {
        long v = r->hv;
        int neg = v < 0, j;
        unsigned long u = neg ? 0 - (unsigned long)v : (unsigned long)v;
        q[0] = (ushort)u;
        q[1] = (ushort)(u >> 16);
        for (j = 0; j < 4; ++j)
            q_mul10(q, 0);
        if (neg)
            q_neg(q);
        return 0;
    }
    k = r->e + 4;                   /* digits of value x 10000 */
    if (k > 19)
        return E_OVERFLOW;
    for (i = 0; i < k; ++i)
        if (q_mul10(q, (ushort)(i < r->nd ? r->d[i] - '0' : 0)))
            return E_OVERFLOW;
    if (k >= 0 && k < r->nd) {
        half = r->d[k] - '0';
        for (i = k + 1; i < r->nd; ++i)
            if (r->d[i] != '0')
                rest = 1;
    }
    if (half > 5 || (half == 5 && (rest || (q[0] & 1))))
        q_inc(q);
    if (q[3] & 0x8000) {
        if (!(r->neg && q[3] == 0x8000 && !q[2] && !q[1] && !q[0]))
            return E_OVERFLOW;
    }
    if (r->neg)
        q_neg(q);
    return 0;
}

/* READ / INPUT: the item p[0..n) as type 4, 8 or 0x18 into out; returns
   0 or the error */
int num_parse(const char *p, ushort n, int type, void *out)
{
    int err = scan_num(p, n, 1, &num);
    if (err)
        return err;
    if (type == 0x18)
        return num_cy(&num, (ushort *)out);
    return num_float(&num, type == 4 ? 4 : 8, out);
}

/*
 * INPUT #: the characters of an item, read as VAL does (what does not fit
 * is ignored), into a variable of the type: 2 INTEGER, 0x14 LONG, 4, 8,
 * 0x18. An INTEGER out of range is an Overflow; a LONG or a SINGLE is not.
 */
int num_loose(const char *p, ushort n, int type, void *out)
{
    Q8 d;
    long v;
    int err = scan_num(p, n, 0, &num);
    if (err)
        return err;
    if (type == 0x18)
        return num_cy(&num, (ushort *)out);
    err = num_float(&num, 8, &d);
    if (err)
        return err;
    if (type == 8) {
        *(Q8 *)out = d;
    } else if (type == 4) {
        fp_single(&d, out);
    } else {
        v = fp_long(&d);
        if (type == 2 && (v < -32768L || v > 32767L))
            return E_OVERFLOW;
        if (type == 2)
            *(int *)out = (int)v;
        else
            *(long *)out = v;
    }
    return 0;
}

/*
 * PRINT USING: the decimal digits of a value: 0.d1d2...dnd x 10^ie; nd is
 * 0 for 0. A SINGLE or a DOUBLE has 16 digits, as in QBX. d has room for
 * 20 characters. Returns 'E' or 'D' (the exponent letter).
 */
int num_digits(int kind, const void *v, char *d, int *nd, int *ie, int *neg)
{
    int i, k, e;
    if (kind == 4 || kind == 8) {
        Q8 q;
        if (kind == 4)
            fp_double(v, &q);
        else
            q = *(const Q8 *)v;
        *neg = (q.w[3] & 0x8000) != 0;
        if ((q.w[3] & 0x7FF0) == 0x7FF0) {
            d[0] = '1';             /* 1.#INF */
            *nd = *ie = 1;
        } else {
            e = fp_digits(&q, 8, 16, d);
            *nd = e == FP_ZERO ? 0 : 16;
            *ie = e == FP_ZERO ? 0 : e + 1;
        }
        return kind == 4 ? 'E' : 'D';
    }
    {
        ushort q[4];
        char tmp[20];
        if (kind == 0x18) {
            for (i = 0; i < 4; ++i)
                q[i] = ((const ushort *)v)[i];
        } else {
            q[0] = ((const ushort *)v)[0];
            q[1] = ((const ushort *)v)[1];
            q[2] = q[3] = (q[1] & 0x8000) ? 0xFFFF : 0;
        }
        *neg = (q[3] & 0x8000) != 0;
        if (*neg)
            q_neg(q);
        k = 0;
        while (!q_is_zero(q))
            tmp[k++] = (char)('0' + q_div10(q));
        for (i = 0; i < k; ++i)
            d[i] = tmp[k - 1 - i];
        *nd = k;
        *ie = kind == 0x18 && k ? k - 4 : k;
    }
    return 'E';
}

/* ------------------------------------------------------------------ */
/* PRINT and STR$ */

static char nbuf[40];

#pragma aux (bcproc) B_PSR4 "B$PSR4"
void __far B_PSR4(unsigned long v) { num_item(4, &v, ';'); }
#pragma aux (bcproc) B_PCR4 "B$PCR4"
void __far B_PCR4(unsigned long v) { num_item(4, &v, ','); }
#pragma aux (bcproc) B_PER4 "B$PER4"
void __far B_PER4(unsigned long v) { num_item(4, &v, 'E'); }
#pragma aux (bcproc) B_PSR8 "B$PSR8"
void __far B_PSR8(Q8 v) { num_item(8, &v, ';'); }
#pragma aux (bcproc) B_PCR8 "B$PCR8"
void __far B_PCR8(Q8 v) { num_item(8, &v, ','); }
#pragma aux (bcproc) B_PER8 "B$PER8"
void __far B_PER8(Q8 v) { num_item(8, &v, 'E'); }
#pragma aux (bcproc) B_PSCY "B$PSCY"
void __far B_PSCY(Q8 v) { num_item(24, &v, ';'); }
#pragma aux (bcproc) B_PCCY "B$PCCY"
void __far B_PCCY(Q8 v) { num_item(24, &v, ','); }
#pragma aux (bcproc) B_PECY "B$PECY"
void __far B_PECY(Q8 v) { num_item(24, &v, 'E'); }

#pragma aux (bcproc) B_STR4 "B$STR4"
SD *__far B_STR4(unsigned long v) { return str_make(nbuf, fmt_float(nbuf, 4, &v)); }
#pragma aux (bcproc) B_STR8 "B$STR8"
SD *__far B_STR8(Q8 v) { return str_make(nbuf, fmt_float(nbuf, 8, &v)); }
#pragma aux (bcproc) B_STCY "B$STCY"
SD *__far B_STCY(Q8 v) { return str_make(nbuf, fmt_cy(nbuf, v.w)); }

/* VAL(s$): the address of a DOUBLE */
static Q8 val_result;

#pragma aux (bcproc) B_FVAL "B$FVAL"
Q8 *__far B_FVAL(SD *s)
{
    int err = scan_num(s->p, s->len, 0, &num);
    str_done(s);
    if (!err)
        err = num_float(&num, 8, &val_result);
    if (err)
        rt_error(err);
    return &val_result;
}

/* ------------------------------------------------------------------ */
/* CURRENCY products: a = a * b / 10000, rounded to even (__aFcymul) */

void __far cy_mul(ushort *a, ushort *b);
#pragma aux cy_mul "*" parm [ax] [dx] modify [ax bx cx dx es]

void __far cy_mul(ushort *a, ushort *b)
{
    ushort x[4], y[4], p[8];
    int neg = 0, i, j;
    unsigned long r;
    for (i = 0; i < 4; ++i) {
        x[i] = a[i];
        y[i] = b[i];
    }
    if (x[3] & 0x8000) {
        q_neg(x);
        neg = !neg;
    }
    if (y[3] & 0x8000) {
        q_neg(y);
        neg = !neg;
    }
    for (i = 0; i < 8; ++i)
        p[i] = 0;
    for (i = 0; i < 4; ++i) {
        unsigned long c = 0;
        for (j = 0; j < 4; ++j) {
            c += (unsigned long)x[i] * y[j] + p[i + j];
            p[i + j] = (ushort)c;
            c >>= 16;
        }
        p[i + 4] = (ushort)c;
    }
    r = 0;
    for (i = 7; i >= 0; --i) {
        unsigned long cur = (r << 16) | p[i];
        p[i] = (ushort)(cur / 10000);
        r = cur % 10000;
    }
    if (r > 5000 || (r == 5000 && (p[0] & 1))) {
        for (i = 0; i < 8; ++i)
            if (++p[i])
                break;
    }
    if (p[4] | p[5] | p[6] | p[7] ||
        ((p[3] & 0x8000) &&
         !(neg && p[3] == 0x8000 && !p[2] && !p[1] && !p[0]))) {
        /* too large: 8000...0 without an error, as QBX */
        a[0] = a[1] = a[2] = 0;
        a[3] = 0x8000;
        return;
    }
    if (neg)
        q_neg(p);
    for (i = 0; i < 4; ++i)
        a[i] = p[i];
}

/* ------------------------------------------------------------------ */
/* RND, RANDOMIZE, TIMER */

/* BASIC's generator: seed = (seed * FD43FDh + C39EC3h) mod 2^24, value
   seed / 2^24 */
static unsigned long seed = 0x50000UL;
static unsigned long rnd_last;      /* bits of the last SINGLE */

static unsigned long rnd_step(void)
{
    unsigned long s = seed, v;
    int h;
    {
        /* (s * M) mod 2^24 without a 48-bit product: 12-bit halves */
        unsigned long sl = s & 0xFFF, sh = s >> 12;
        unsigned long ml = 0x3FD, mh = 0xFD4;
        s = (sl * ml + (((sh * ml + sl * mh) & 0xFFF) << 12) + 0xC39EC3UL)
            & 0xFFFFFFUL;
    }
    seed = s;
    if (!s)
        return rnd_last = 0;
    for (h = 23; !(s & (1UL << h)); --h)
        ;
    v = ((s << (23 - h)) & 0x7FFFFFUL) | ((unsigned long)(127 + h - 24) << 23);
    return rnd_last = v;
}

static unsigned long rnd_result;

#pragma aux (bcproc) B_RND0 "B$RND0"
unsigned long *__far B_RND0(void)
{
    rnd_result = rnd_step();
    return &rnd_result;
}

/* RND(n): n < 0 reseeds from n's bits, 0 gives the last value again */
#pragma aux (bcproc) B_RND1 "B$RND1"
unsigned long *__far B_RND1(unsigned long n)
{
    if (!(n & 0x7FFFFFFFUL)) {
        rnd_result = rnd_last;
        return &rnd_result;
    }
    if (n & 0x80000000UL)
        seed = ((n & 0xFFFFFFUL) + (n >> 24)) & 0xFFFFFFUL;
    rnd_result = rnd_step();
    return &rnd_result;
}

static void randomize(const Q8 *v)
{
    seed = (seed & 0xFF) |
           ((unsigned long)(ushort)(v->w[3] ^ v->w[2]) << 8);
}

#pragma aux (bcproc) B_RNZP "B$RNZP"
void __far B_RNZP(Q8 v)
{
    randomize(&v);
}

/* RANDOMIZE without a seed: asks for an integer, which becomes bits
   8-23 of the seed (observed) */
#pragma aux (bcproc) B_RNZ0 "B$RNZ0"
void __far B_RNZ0(void)
{
    static const char ask[] = "Random-number seed (-32768 to 32767)";
    long n;
    int err;
    out_bytes(ask, sizeof ask - 1);
    for (;;) {
        out_bytes("? ", 2);
        err = input_long(&n);
        if (!err && (n < -32768L || n > 32767L))
            err = E_OVERFLOW;
        if (!err)
            break;
        out_newline();
        if (err == E_OVERFLOW) {
            out_bytes("Overflow", 8);
            out_newline();
        }
        out_bytes("Redo from start", 15);
        out_newline();
    }
    seed = (seed & 0xFF) | ((unsigned long)(ushort)n << 8);
}

static void dos_time(uchar *t);
#pragma aux dos_time = "mov ah,2Ch" "int 21h" "mov [bx],cx" \
    "mov [bx+2],dx" parm [bx] modify [ax cx dx]

/* TIMER: seconds since midnight, as a SINGLE */
#pragma aux (bcproc) B_TIMR "B$TIMR"
unsigned long *__far B_TIMR(void)
{
    uchar t[4];                     /* minutes, hours, hundredths, s */
    ushort m[4];
    unsigned long hs;
    dos_time(t);
    hs = ((unsigned long)t[1] * 3600 + t[0] * 60 + t[3]) * 100 + t[2];
    q_zero(m);
    m[0] = (ushort)hs;
    m[1] = (ushort)(hs >> 16);
    fp_make(m, -2, &rnd_result, 4);
    return &rnd_result;
}
