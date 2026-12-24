/*
 * BASIC-16 runtime: strings of bytes (MKI$, CVI...), the Microsoft binary
 * format, MID$ statement, LSET, RSET, SWAP of fixed-length strings.
 */
#include "rt.h"

typedef struct Q8 {
    ushort w[4];
} Q8;

#pragma aux (bcproc) B_FMKI "B$FMKI"
SD *__far B_FMKI(int v) { return str_make((char *)&v, 2); }
#pragma aux (bcproc) B_FMKL "B$FMKL"
SD *__far B_FMKL(long v) { return str_make((char *)&v, 4); }
#pragma aux (bcproc) B_FMKS "B$FMKS"
SD *__far B_FMKS(long v) { return str_make((char *)&v, 4); }
#pragma aux (bcproc) B_FMKD "B$FMKD"
SD *__far B_FMKD(Q8 v) { return str_make((char *)&v, 8); }
#pragma aux (bcproc) B_FMKC "B$FMKC"
SD *__far B_FMKC(Q8 v) { return str_make((char *)&v, 8); }

static Q8 cv;

/* the first n bytes of s, in cv */
static Q8 *take(SD *s, ushort n)
{
    ushort i;
    if (s->len < n)
        rt_error(E_FUNC);
    for (i = 0; i < n; ++i)
        ((char *)&cv)[i] = s->p[i];
    str_done(s);
    return &cv;
}

#pragma aux (bcproc) B_FCVI "B$FCVI"
int __far B_FCVI(SD *s) { return take(s, 2)->w[0]; }
#pragma aux (bcproc) B_FCVL "B$FCVL"
long __far B_FCVL(SD *s) { return *(long *)take(s, 4); }
#pragma aux (bcproc) B_FCVS "B$FCVS"
Q8 *__far B_FCVS(SD *s) { return take(s, 4); }
#pragma aux (bcproc) B_FCVD "B$FCVD"
Q8 *__far B_FCVD(SD *s) { return take(s, 8); }
#pragma aux (bcproc) B_FCVC "B$FCVC"
Q8 *__far B_FCVC(SD *s) { return take(s, 8); }

/* MBF: the exponent byte (bias 129) last, the sign in the top bit of the
   byte before it, the rest of the mantissa below */
#pragma aux (bcproc) B_FMSF "B$FMSF"
SD *__far B_FMSF(unsigned long v)
{
    ushort e = (ushort)(v >> 23) & 0xFF;
    unsigned long m = v & 0x7FFFFFUL;
    if (!e)
        return B_FMKL(0);
    e += 2;
    if (e > 255)
        rt_error(E_OVERFLOW);
    if (v & 0x80000000UL)
        m |= 0x800000UL;
    return B_FMKL(m | ((unsigned long)e << 24));
}

#pragma aux (bcproc) B_MCVS "B$MCVS"
Q8 *__far B_MCVS(SD *s)
{
    unsigned long v = *(unsigned long *)take(s, 4), r = 0;
    ushort e = (ushort)(v >> 24);
    if (e > 2) {
        r = (v & 0x7FFFFFUL) | ((unsigned long)(e - 2) << 23);
        if (v & 0x800000UL)
            r |= 0x80000000UL;
    }
    *(unsigned long *)&cv = r;
    return &cv;
}

#pragma aux (bcproc) B_FMDF "B$FMDF"
SD *__far B_FMDF(Q8 v)
{
    Q8 r;
    int e = (v.w[3] >> 4) & 0x7FF;
    if (e <= 894) {
        r.w[0] = r.w[1] = r.w[2] = r.w[3] = 0;
        return B_FMKD(r);
    }
    e -= 894;
    if (e > 255)
        rt_error(E_OVERFLOW);
    r.w[0] = v.w[0] << 3;
    r.w[1] = (v.w[1] << 3) | (v.w[0] >> 13);
    r.w[2] = (v.w[2] << 3) | (v.w[1] >> 13);
    r.w[3] = ((v.w[3] << 3) & 0x7F) | (v.w[2] >> 13) |
             ((v.w[3] & 0x8000) ? 0x80 : 0) | (e << 8);
    return B_FMKD(r);
}

#pragma aux (bcproc) B_MCVD "B$MCVD"
Q8 *__far B_MCVD(SD *s)
{
    Q8 v = *take(s, 8);
    ushort e = v.w[3] >> 8;
    if (!e) {
        cv.w[0] = cv.w[1] = cv.w[2] = cv.w[3] = 0;
        return &cv;
    }
    cv.w[0] = (v.w[0] >> 3) | (v.w[1] << 13);
    cv.w[1] = (v.w[1] >> 3) | (v.w[2] << 13);
    cv.w[2] = (v.w[2] >> 3) | (v.w[3] << 13);
    cv.w[3] = ((v.w[3] >> 3) & 0xF) | ((e + 894) << 4) |
              ((v.w[3] & 0x80) ? 0x8000 : 0);
    return &cv;
}

/* ------------------------------------------------------------------ */

/* a variable: a descriptor (len 0) or a fixed-length string */
static char __far *target(char __far *p, ushort *len)
{
    if (!*len) {
        SD *s = (SD *)(ushort)(unsigned long)p;
        *len = s->len;
        return (char __far *)s->p;
    }
    return p;
}

/* MID$(v, start, n) = x$ */
#pragma aux (bcproc) B_SMID "B$SMID"
void __far B_SMID(char __far *p, ushort len, SD *x, int n, int start)
{
    ushort i, k;
    p = target(p, &len);
    if (start < 1 || n < 0 || (ushort)start > len)
        rt_error(E_FUNC);
    k = len - (start - 1);
    if ((ushort)n < k)
        k = n;
    if (x->len < k)
        k = x->len;
    for (i = 0; i < k; ++i)
        p[start - 1 + i] = x->p[i];
    str_done(x);
}

static void justify(SD *x, char __far *p, ushort len, int right)
{
    ushort n, i, pad;
    p = target(p, &len);
    n = x->len < len ? x->len : len;
    pad = len - n;
    if (right) {
        for (i = n; i--;)
            p[pad + i] = x->p[i];
        for (i = 0; i < pad; ++i)
            p[i] = ' ';
    } else {
        for (i = 0; i < n; ++i)
            p[i] = x->p[i];
        for (; i < len; ++i)
            p[i] = ' ';
    }
    str_done(x);
}

#pragma aux (bcproc) B_LSET "B$LSET"
void __far B_LSET(SD *x, char __far *p, ushort len) { justify(x, p, len, 0); }
#pragma aux (bcproc) B_RSET "B$RSET"
void __far B_RSET(SD *x, char __far *p, ushort len) { justify(x, p, len, 1); }

void __far B_ASSN(char __far *src, ushort slen, char __far *dst, ushort dlen);
#pragma aux (bcproc) B_ASSN "B$ASSN"
SD *__far B_LDFS(const char __far *p, ushort len);
#pragma aux (bcproc) B_LDFS "B$LDFS"
void __far str_swap(SD *a, SD *b);
#pragma aux (bcproc) str_swap "*"

/* SWAP of fixed-length strings and records; length 0: a descriptor */
#pragma aux (bcproc) B_SWPN "B$SWPN"
void __far B_SWPN(char __far *a, ushort la, char __far *b, ushort lb)
{
    ushort i;
    if (la && la == lb) {
        for (i = 0; i < la; ++i) {
            char c = a[i];
            a[i] = b[i];
            b[i] = c;
        }
    } else if (!la && !lb) {
        str_swap((SD *)(ushort)(unsigned long)a, (SD *)(ushort)(unsigned long)b);
    } else {
        SD t;
        t.len = 0;
        t.p = 0;
        B_ASSN(a, la, (char __far *)&t, 0);
        B_ASSN(b, lb, a, la);
        B_ASSN((char __far *)&t, 0, b, lb);
        str_free(&t);
    }
}
