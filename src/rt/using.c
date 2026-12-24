/*
 * BASIC-16 runtime: PRINT USING, as QBX formats it (observed with BC 7.1,
 * see the wiki page "Runtime").
 *
 * B$USNG gives the format, then the items come through the PRINT entry
 * points (out_hook). The literal text that follows a field is written
 * right after the item, up to the next field.
 */
#include "rt.h"

static SD fmt;                      /* the format (its own copy) */
static ushort at;                   /* next character of the format */

enum { F_NONE, F_NUM, F_FIRST, F_ALL, F_BLOCK };

static struct {
    uchar type;
    uchar plus;                     /* + first */
    uchar trail;                    /* '+', '-' last, or 0 */
    uchar star, dollar, comma, point;
    uchar places;                   /* integer positions, a $ not counted */
    uchar width;                    /* of the integer part, sign included */
    uchar dec;                      /* decimals */
    uchar exp;                      /* exponent digits: 0, 2 or 3 */
    ushort size;                    /* F_BLOCK */
    ushort end;                     /* the character after the field */
} fld;

static char ch(ushort i)
{
    return i < fmt.len ? fmt.p[i] : 0;
}

static ushort run(ushort i, char c)
{
    ushort n = 0;
    while (ch(i + n) == c)
        ++n;
    return n;
}

/* is there a field at i? fills fld */
static int field(ushort i)
{
    char c = ch(i);
    ushort k, start, n;
    fld.type = F_NONE;
    if (i >= fmt.len)
        return 0;
    if (c == '!' || c == '&') {
        fld.type = c == '!' ? F_FIRST : F_ALL;
        fld.end = i + 1;
        return 1;
    }
    if (c == '\\') {
        k = run(i + 1, ' ');
        if (ch(i + 1 + k) != '\\')
            return 0;
        fld.type = F_BLOCK;
        fld.size = k + 2;
        fld.end = i + k + 2;
        return 1;
    }
    start = i;
    fld.plus = c == '+';
    if (fld.plus)
        c = ch(++i);
    fld.star = fld.dollar = fld.comma = fld.point = 0;
    fld.dec = fld.exp = fld.trail = 0;
    n = 0;                          /* integer characters */
    if (c == '*' && ch(i + 1) == '*') {
        fld.star = 1;
        n = 2;
        if (ch(i + 2) == '$') {
            fld.dollar = 1;
            ++n;
        }
    } else if (c == '$' && ch(i + 1) == '$') {
        fld.dollar = 1;
        n = 2;
    } else if (c != '#' && !(c == '.' && ch(i + 1) == '#')) {
        return 0;
    }
    i += n;
    while (ch(i) == '#' || ch(i) == ',') {
        if (ch(i) == ',')
            fld.comma = 1;
        ++n;
        ++i;
    }
    if (ch(i) == '.') {
        fld.point = 1;
        ++i;
        k = run(i, '#');
        i += k;
        if (n + k + 1 > 24)
            rt_error(E_FUNC);
        fld.dec = (uchar)k;
    }
    if (n > 24)
        rt_error(E_FUNC);
    fld.places = (uchar)(n - fld.dollar);
    fld.width = (uchar)(n + fld.plus);
    k = run(i, '^');
    if (k >= 4) {
        fld.exp = k == 4 ? 2 : 3;
        i += k == 4 ? 4 : 5;
    }
    if (!fld.plus && (ch(i) == '+' || ch(i) == '-'))
        fld.trail = ch(i++);
    fld.type = F_NUM;
    fld.end = i;
    (void)start;
    return 1;
}

/* writes the text up to the next field; 0 at the end of the format */
static int literals(void)
{
    while (at < fmt.len) {
        char c;
        if (field(at))
            return 1;
        c = ch(at++);
        if (c == '_' && at < fmt.len)
            c = ch(at++);
        out_char(c);
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Numbers */

static char dig[24];                /* 0.d1d2... x 10^ie */
static int nd, ie;

/* rounds (half up) to the first n digits; n may be 0 or negative */
static void round_to(int n)
{
    int i, up;
    if (n >= nd)
        return;
    if (n < 0) {
        nd = 0;
        return;
    }
    up = dig[n] >= '5';
    nd = n;
    if (!up)
        return;
    for (i = n - 1; i >= 0; --i) {
        if (dig[i] != '9') {
            ++dig[i];
            return;
        }
        dig[i] = '0';
    }
    for (i = nd; i > 0; --i)
        dig[i] = dig[i - 1];
    dig[0] = '1';
    ++nd;
    ++ie;
}

static char digit(int i)
{
    return i >= 0 && i < nd ? dig[i] : '0';
}

static char out[80];
static int on;

static void add(char c)
{
    if (on < sizeof out)
        out[on++] = c;
}

/* mantissa and exponent, in the places of the field */
static void exponent(char letter, int neg, int over)
{
    int places = fld.places, slot = 0, id = places, first, e, i;
    char tmp[6];
    int k = 0;
    if (!fld.plus && !fld.trail) {
        slot = 1;                   /* one place is for the sign */
        --id;
    }
    if (id <= 0 && slot) {
        id = 0;
        if (!fld.dec && !places)
            id = 1;                 /* (no such field) */
        else if (!fld.dec) {
            id = 1;
            slot = neg ? 1 : 0;
            over |= neg;
        } else if (!places) {
            slot = neg;
            over |= neg;
        }
    }
    e = 0;
    if (nd) {
        int was = ie;
        round_to(id + fld.dec);
        if (ie != was)
            --nd;                   /* 9.99 became 10.0 */
        e = ie - id;
    }
    if (over)
        add('%');
    if (fld.plus)
        add(neg ? '-' : '+');
    if (slot) {
        if (neg)
            add('-');
        else if (!id && fld.dec)
            add('0');
        else
            add(fld.star ? '*' : ' ');
    }
    if (fld.dollar)
        add('$');
    first = nd ? 0 : id - 1;
    for (i = 0; i < id; ++i)
        add(i < first ? (fld.star ? '*' : ' ') : digit(i));
    if (fld.point)
        add('.');
    for (i = 0; i < fld.dec; ++i)
        add(digit(id + i));
    add(letter);
    add(e < 0 ? '-' : '+');
    if (e < 0)
        e = -e;
    do {
        tmp[k++] = (char)('0' + e % 10);
        e /= 10;
    } while (e);
    while (k < (fld.exp ? fld.exp : 2))
        tmp[k++] = '0';
    if (fld.exp != 3 && k > 2) {
        add('%');                   /* as QBX: the last digit only */
        add(tmp[0]);
    } else {
        while (k)
            add(tmp[--k]);
    }
}

static void number(int kind, const void *v)
{
    int neg, i, len, signs, zero, commas, w;
    char letter = (char)num_digits(kind, v, dig, &nd, &ie, &neg);
    on = 0;
    if (fld.exp) {
        exponent(letter, neg, 0);
    } else {
        char save[24];
        int snd = nd, sie = ie;
        for (i = 0; i < nd; ++i)
            save[i] = dig[i];
        if (nd)
            round_to(ie + fld.dec);
        if (!nd)
            ie = 0;
        zero = ie <= 0;
        len = zero ? 1 : ie;
        commas = fld.comma && !zero ? (ie - 1) / 3 : 0;
        signs = fld.plus || (neg && !fld.trail);
        if (zero && fld.point && fld.dec &&
            fld.places < (fld.plus ? 1 : signs + 1))
            len = 0;                /* no room for the 0 before the point */
        w = len + commas + (signs && !fld.plus);
        if (w > fld.places + 4) {
            nd = snd;
            ie = sie;
            for (i = 0; i < nd; ++i)
                dig[i] = save[i];
            exponent(letter, neg, 1);
        } else {
            w = len + commas + signs + fld.dollar;
            if (w > fld.width)
                add('%');
            for (; w < fld.width; ++w)
                add(fld.star ? '*' : ' ');
            if (signs)
                add(neg ? '-' : '+');
            if (fld.dollar)
                add('$');
            for (i = 0; i < len; ++i) {
                add(zero ? '0' : digit(i));
                if (commas && i < len - 1 && (len - 1 - i) % 3 == 0)
                    add(',');
            }
            if (fld.point)
                add('.');
            for (i = 0; i < fld.dec; ++i)
                add(digit(ie + i));
        }
    }
    if (fld.trail)
        add(neg ? '-' : fld.trail == '+' ? '+' : ' ');
    out_bytes(out, on);
}

/* ------------------------------------------------------------------ */

static void using_item(int kind, void *v, char sep)
{
    if (!literals()) {
        /* from the start again, which must have a field */
        ushort was = at;
        at = 0;
        while (at < fmt.len && !field(at))
            at += ch(at) == '_' ? 2 : 1;
        if (at >= fmt.len || !was)
            rt_error(E_FUNC);
        at = 0;
        literals();
    }
    if ((fld.type == F_NUM) != (kind != 3))
        rt_error(E_TYPE);
    at = fld.end;
    if (fld.type == F_NUM) {
        number(kind, v);
    } else {
        SD *s = (SD *)v;
        ushort n = fld.type == F_ALL ? s->len
                 : fld.type == F_FIRST ? 1 : fld.size;
        ushort k = s->len < n ? s->len : n;
        out_bytes(s->p, k);
        out_spaces(n - k);
    }
    literals();
    if (sep == 'E') {
        out_newline();
        out_screen();
    }
}

static void using_end(void)
{
    str_free(&fmt);
}

void __far B_SASS(SD *src, SD *dst);
#pragma aux (bcproc) B_SASS "B$SASS"

#pragma aux (bcproc) B_USNG "B$USNG"
void __far B_USNG(SD *f)
{
    B_SASS(f, &fmt);
    if (!fmt.len)
        rt_error(E_FUNC);
    at = 0;
    out_hook = using_item;
    out_end = using_end;
}
