/*
 * BASIC-16 runtime: string space and string functions.
 *
 * Variable-length strings live in DGROUP. Their characters are blocks of
 * the string space: a 4-byte header (block size, address of the owning
 * descriptor, 0 when free), then the characters, padded to an even size.
 * A full string space is compacted: live blocks slide down and their
 * owners are updated, so no address of string characters may be kept
 * across an allocation (only descriptor addresses).
 *
 * Fixed blocks (descriptor arrays of string arrays) come from the top of
 * the same area, downward.
 *
 * A string function returns a temporary descriptor. Each routine that
 * receives a temporary consumes it (frees it), as in BC's runtime.
 */
#include "rt.h"

typedef struct Blk {
    ushort size;                    /* whole block, even */
    SD *owner;                      /* 0: free */
} Blk;

static char *s_lo, *s_top;          /* string blocks: [s_lo, s_top) */
static char *n_lo, *n_hi;           /* fixed blocks: [n_lo, n_hi) */

typedef struct NBlk {
    ushort size;                    /* whole block, even; bit 0: free */
} NBlk;

#define NTEMP 40
static SD temps[NTEMP];
static uchar t_used[NTEMP];
static ushort t_frame[NTEMP];       /* the frame whose code uses it */
extern ushort rt_frame;
#pragma aux rt_frame "*"

void str_init(char *lo, char *hi)
{
    int i;
    s_lo = s_top = lo;
    n_lo = n_hi = (char *)((ushort)hi & ~1u);
    for (i = 0; i < NTEMP; ++i)
        t_used[i] = 0;
}

char *str_limit(void)
{
    return n_hi;
}

/* free bytes, after a compaction */
static void compact(void);
ushort str_free_space(void)
{
    compact();
    return n_lo - s_top;
}

static void mem_copy(char *d, const char *s, ushort n)
{
    while (n--)
        *d++ = *s++;
}

static void compact(void)
{
    char *p = s_lo, *d = s_lo;
    while (p < s_top) {
        Blk *b = (Blk *)p;
        ushort size = b->size;
        if (b->owner) {
            if (d != p)
                mem_copy(d, p, size);
            ((Blk *)d)->owner->p = d + sizeof(Blk);
            d += size;
        }
        p += size;
    }
    s_top = d;
}

/* STACK: the string space now starts at lo; owners in the stack (from
   st up to its start) move with it. Returns 0 if there is no room */
int str_shift(char *lo, char *st)
{
    int delta = lo - s_lo;
    ushort n;
    char *p, *d;
    compact();
    n = s_top - s_lo;
    if (delta > 0 && (ushort)(n_lo - s_top) < (ushort)delta + 512)
        return 0;
    for (p = s_lo; p < s_top; p += ((Blk *)p)->size) {
        Blk *b = (Blk *)p;
        b->owner->p += delta;
        if ((char *)b->owner >= st && (char *)b->owner < s_lo)
            b->owner = (SD *)((char *)b->owner + delta);
    }
    p = s_lo;
    d = lo;
    if (delta > 0)
        while (n--)
            d[n] = p[n];
    else
        while (n--)
            *d++ = *p++;
    s_top += delta;
    s_lo = lo;
    return 1;
}

/* Gives s new characters (not initialized): its old ones must be freed */
static void str_alloc(SD *s, ushort len)
{
    ushort size;
    Blk *b;
    if (!len) {
        s->len = 0;
        s->p = 0;
        return;
    }
    if (len > 32767)
        rt_error(E_STRSPACE);
    size = sizeof(Blk) + ((len + 1) & ~1u);
    if ((ushort)(n_lo - s_top) < size) {
        compact();
        if ((ushort)(n_lo - s_top) < size)
            rt_error(E_STRSPACE);
    }
    b = (Blk *)s_top;
    b->size = size;
    b->owner = s;
    s_top += size;
    s->len = len;
    s->p = (char *)(b + 1);
}

static Blk *block_of(const SD *s)
{
    Blk *b;
    if (!s->len || s->p < s_lo + sizeof(Blk) || s->p >= s_top)
        return 0;
    b = (Blk *)s->p - 1;
    return b->owner == s ? b : 0;
}

void str_free(SD *s)
{
    Blk *b = block_of(s);
    if (b) {
        b->owner = 0;
        if ((char *)b + b->size == s_top)
            s_top = (char *)b;
    }
    s->len = 0;
    s->p = 0;
}

/* s's block (if any) now belongs to s, after s was moved */
void str_owner(SD *s)
{
    Blk *b;
    if (!s->len || s->p < s_lo + sizeof(Blk) || s->p >= s_top)
        return;
    b = (Blk *)s->p - 1;
    b->owner = s;
}

int str_is_temp(const SD *s)
{
    return s >= temps && s < temps + NTEMP;
}

SD *str_temp(ushort len)
{
    int i;
    for (i = 0; i < NTEMP; ++i)
        if (!t_used[i]) {
            t_used[i] = 1;
            t_frame[i] = rt_frame;
            str_alloc(&temps[i], len);
            return &temps[i];
        }
    rt_error(E_COMPLEX);
    return 0;
}

/* After an error, the frames inside f and the statement that f was running
   are left: their temporaries are freed, and the strings of the variables
   on the stack below lim (these frames) */
void str_leave(ushort f, ushort lim)
{
    char *p;
    int i;
    for (i = 0; i < NTEMP; ++i)
        if (t_used[i] && t_frame[i] <= f)
            str_done(&temps[i]);
    for (p = s_lo; p < s_top; p += ((Blk *)p)->size) {
        Blk *b = (Blk *)p;
        if ((ushort)b->owner >= (ushort)&stack_begin &&
            (ushort)b->owner < lim)
            b->owner = 0;
    }
}

void str_done(SD *s)
{
    if (str_is_temp(s)) {
        str_free(s);
        t_used[s - temps] = 0;
    }
}

/* d = p[0..len), p not in the string space */
void str_set(SD *d, const char *p, ushort len)
{
    str_free(d);
    str_alloc(d, len);
    mem_copy(d->p, p, len);
}

/* s = s + p[0..len), p not in the string space; s owns its characters */
void str_append(SD *s, const char *p, ushort len)
{
    Blk *b = block_of(s);
    ushort n = s->len + len, size = sizeof(Blk) + ((n + 1) & ~1u);
    SD t;
    if (!len)
        return;
    if (n > 32767)
        rt_error(E_STRSPACE);
    if (b && (char *)b + b->size == s_top && (ushort)(n_lo - (char *)b) >= size) {
        b->size = size;
        s_top = (char *)b + size;
        mem_copy(s->p + s->len, p, len);
        s->len = n;
        return;
    }
    t.len = 0;
    t.p = 0;
    str_alloc(&t, n);               /* may move s's characters */
    mem_copy(t.p, s->p, s->len);
    mem_copy(t.p + s->len, p, len);
    str_free(s);
    *s = t;
    str_owner(s);
}

SD *str_make(const char *p, ushort len)
{
    SD *t = str_temp(len);
    mem_copy(t->p, p, len);
    return t;
}

/* A temporary copy of s[start..start+len) (s may be a temporary) */
static SD *sub(SD *s, ushort start, ushort len)
{
    SD *t = str_temp(len);
    mem_copy(t->p, s->p + start, len);
    str_done(s);
    return t;
}

/* ------------------------------------------------------------------ */
/* Fixed blocks */

void *near_alloc(ushort size)
{
    char *p;
    size = (size + sizeof(NBlk) + 1) & ~1u;
    /* first fit among the free ones */
    for (p = n_lo; p < n_hi; p += ((NBlk *)p)->size & ~1u) {
        NBlk *b = (NBlk *)p;
        ushort bs = b->size & ~1u;
        if ((b->size & 1) && bs >= size) {
            if (bs - size >= 16) {
                /* split: the upper part stays free */
                ((NBlk *)(p + size))->size = (bs - size) | 1;
                b->size = size;
            } else {
                b->size = bs;
            }
            return b + 1;
        }
    }
    if ((ushort)(n_lo - s_top) < size) {
        compact();
        if ((ushort)(n_lo - s_top) < size)
            return 0;
    }
    n_lo -= size;
    ((NBlk *)n_lo)->size = size;
    return (NBlk *)n_lo + 1;
}

void near_free(void *v)
{
    NBlk *b = (NBlk *)v - 1;
    char *p;
    b->size |= 1;
    /* merge free blocks; give the lowest ones back to the string space */
    for (p = n_lo; p < n_hi;) {
        NBlk *f = (NBlk *)p;
        char *next = p + (f->size & ~1u);
        if ((f->size & 1) && next < n_hi && (((NBlk *)next)->size & 1)) {
            f->size = (f->size & ~1u) + (((NBlk *)next)->size & ~1u) | 1;
            continue;
        }
        p = next;
    }
    while (n_lo < n_hi && (((NBlk *)n_lo)->size & 1))
        n_lo += ((NBlk *)n_lo)->size & ~1u;
}

/* ------------------------------------------------------------------ */
/* Entry points */

/* a$ = b$: B$SASS(source, destination) */
#pragma aux (bcproc) B_SASS "B$SASS"
void __far B_SASS(SD *src, SD *dst)
{
    if (src == dst)
        return;
    str_free(dst);
    if (str_is_temp(src)) {
        /* take the temporary's characters */
        *dst = *src;
        str_owner(dst);
        src->len = 0;
        src->p = 0;
        t_used[src - temps] = 0;
        return;
    }
    str_alloc(dst, src->len);
    mem_copy(dst->p, src->p, src->len);
}

/* frees a$ (local strings at the end of a procedure) */
#pragma aux (bcproc) B_STDL "B$STDL"
void __far B_STDL(SD *s)
{
    if (str_is_temp(s))
        str_done(s);
    else
        str_free(s);
}

/*
 * The result of a string FUNCTION or DEF FN becomes a temporary: its
 * characters move to the temporary and the result variable is left
 * empty (it is in the frame that the procedure is about to leave; BC's
 * code does not free it).
 */
#pragma aux (bcproc) B_SCPF "B$SCPF"
SD *__far B_SCPF(SD *s)
{
    SD *t;
    ushort caller = ((ushort *)rt_frame)[-1];
    if (str_is_temp(s)) {
        if (caller)
            t_frame[s - temps] = caller;
        return s;
    }
    t = str_temp(0);
    if (caller)
        t_frame[t - temps] = caller;
    *t = *s;
    str_owner(t);
    s->len = 0;
    s->p = 0;
    return t;
}

#pragma aux (bcproc) B_SCAT "B$SCAT"
SD *__far B_SCAT(SD *a, SD *b)
{
    ushort n = a->len;
    SD *t;
    if ((unsigned long)n + b->len > 32767)
        rt_error(E_STRSPACE);
    t = str_temp(n + b->len);
    mem_copy(t->p, a->p, n);
    mem_copy(t->p + n, b->p, b->len);
    str_done(a);
    str_done(b);
    return t;
}

/* -1, 0 or 1 (crt0.asm makes the flags of B$SCMP) */
#pragma aux (bcproc) str_cmp "*"
int __far str_cmp(SD *a, SD *b)
{
    ushort n = a->len < b->len ? a->len : b->len;
    ushort i;
    int r = 0;
    for (i = 0; i < n; ++i)
        if (a->p[i] != b->p[i]) {
            r = (uchar)a->p[i] < (uchar)b->p[i] ? -1 : 1;
            break;
        }
    if (!r && a->len != b->len)
        r = a->len < b->len ? -1 : 1;
    str_done(a);
    str_done(b);
    return r;
}

/* SWAP a$, b$ (B$SWSD in crt0.asm) */
#pragma aux (bcproc) str_swap "*"
void __far str_swap(SD *a, SD *b)
{
    SD t = *a;
    *a = *b;
    *b = t;
    str_owner(a);
    str_owner(b);
}

#pragma aux (bcproc) B_FLEN "B$FLEN"
int __far B_FLEN(SD *s)
{
    int n = s->len;
    str_done(s);
    return n;
}

#pragma aux (bcproc) B_LEFT "B$LEFT"
SD *__far B_LEFT(SD *s, int n)
{
    if (n < 0)
        rt_error(E_FUNC);
    if ((ushort)n > s->len)
        n = s->len;
    return sub(s, 0, n);
}

#pragma aux (bcproc) B_RGHT "B$RGHT"
SD *__far B_RGHT(SD *s, int n)
{
    if (n < 0)
        rt_error(E_FUNC);
    if ((ushort)n > s->len)
        n = s->len;
    return sub(s, s->len - n, n);
}

/* MID$(s, start, length): length 7FFFh when omitted */
#pragma aux (bcproc) B_FMID "B$FMID"
SD *__far B_FMID(SD *s, int start, int len)
{
    if (start < 1 || len < 0)
        rt_error(E_FUNC);
    if ((ushort)start > s->len)
        return sub(s, 0, 0);
    if ((ushort)len > s->len - (start - 1))
        len = s->len - (start - 1);
    return sub(s, start - 1, len);
}

#pragma aux (bcproc) B_FCHR "B$FCHR"
SD *__far B_FCHR(int c)
{
    SD *t;
    if (c < 0 || c > 255)
        rt_error(E_FUNC);
    t = str_temp(1);
    t->p[0] = (char)c;
    return t;
}

#pragma aux (bcproc) B_FASC "B$FASC"
int __far B_FASC(SD *s)
{
    int c;
    if (!s->len)
        rt_error(E_FUNC);
    c = (uchar)s->p[0];
    str_done(s);
    return c;
}

static SD *repeat(int n, char c)
{
    SD *t;
    ushort i;
    if (n < 0)
        rt_error(E_FUNC);
    t = str_temp(n);
    for (i = 0; i < (ushort)n; ++i)
        t->p[i] = c;
    return t;
}

#pragma aux (bcproc) B_SPAC "B$SPAC"
SD *__far B_SPAC(int n)
{
    return repeat(n, ' ');
}

/* STRING$(n, s$) */
#pragma aux (bcproc) B_STRS "B$STRS"
SD *__far B_STRS(int n, SD *s)
{
    char c;
    if (!s->len)
        rt_error(E_FUNC);
    c = s->p[0];
    str_done(s);
    return repeat(n, c);
}

/* STRING$(n, code) */
#pragma aux (bcproc) B_STRI "B$STRI"
SD *__far B_STRI(int n, int c)
{
    if (c < 0 || c > 255)
        rt_error(E_FUNC);
    return repeat(n, (char)c);
}

static int instr(int start, SD *s, SD *t)
{
    ushort i, j;
    int r = 0;
    if (start < 1)
        rt_error(E_FUNC);
    if ((ushort)start <= s->len) {
        if (!t->len) {
            r = start;
        } else {
            for (i = start - 1; i + t->len <= s->len; ++i) {
                for (j = 0; j < t->len && s->p[i + j] == t->p[j]; ++j)
                    ;
                if (j == t->len) {
                    r = i + 1;
                    break;
                }
            }
        }
    }
    str_done(s);
    str_done(t);
    return r;
}

#pragma aux (bcproc) B_INS2 "B$INS2"
int __far B_INS2(SD *s, SD *t)
{
    return instr(1, s, t);
}

#pragma aux (bcproc) B_INS3 "B$INS3"
int __far B_INS3(int start, SD *s, SD *t)
{
    return instr(start, s, t);
}

static SD *map_case(SD *s, char lo, char hi, int delta)
{
    SD *t = sub(s, 0, s->len);
    ushort i;
    for (i = 0; i < t->len; ++i)
        if (t->p[i] >= lo && t->p[i] <= hi)
            t->p[i] = (char)(t->p[i] + delta);
    return t;
}

#pragma aux (bcproc) B_UCAS "B$UCAS"
SD *__far B_UCAS(SD *s)
{
    return map_case(s, 'a', 'z', 'A' - 'a');
}

#pragma aux (bcproc) B_LCAS "B$LCAS"
SD *__far B_LCAS(SD *s)
{
    return map_case(s, 'A', 'Z', 'a' - 'A');
}

#pragma aux (bcproc) B_LTRM "B$LTRM"
SD *__far B_LTRM(SD *s)
{
    ushort i = 0;
    while (i < s->len && s->p[i] == ' ')
        ++i;
    return sub(s, i, s->len - i);
}

#pragma aux (bcproc) B_RTRM "B$RTRM"
SD *__far B_RTRM(SD *s)
{
    ushort n = s->len;
    while (n && s->p[n - 1] == ' ')
        --n;
    return sub(s, 0, n);
}

/* STR$ */
#pragma aux (bcproc) B_STI2 "B$STI2"
SD *__far B_STI2(int v)
{
    char buf[12];
    return str_make(buf, fmt_long(buf, v));
}

#pragma aux (bcproc) B_STI4 "B$STI4"
SD *__far B_STI4(long v)
{
    char buf[12];
    return str_make(buf, fmt_long(buf, v));
}

static SD *radix(unsigned long v, int shift)
{
    char buf[12];
    int n = 0, i;
    ushort mask = (1 << shift) - 1;
    do {
        buf[n++] = "0123456789ABCDEF"[(ushort)v & mask];
        v >>= shift;
    } while (v);
    for (i = 0; i < n / 2; ++i) {
        char c = buf[i];
        buf[i] = buf[n - 1 - i];
        buf[n - 1 - i] = c;
    }
    return str_make(buf, n);
}

#pragma aux (bcproc) B_FHEX "B$FHEX"
SD *__far B_FHEX(long v)
{
    return radix(v, 4);
}

#pragma aux (bcproc) B_FOCT "B$FOCT"
SD *__far B_FOCT(long v)
{
    return radix(v, 3);
}

/* ------------------------------------------------------------------ */
/* Fixed-length strings and records */

/* B$LDFS(far address, length): a temporary holding a fixed string */
#pragma aux (bcproc) B_LDFS "B$LDFS"
SD *__far B_LDFS(const char __far *p, ushort len)
{
    SD *t = str_temp(len);
    ushort i;
    for (i = 0; i < len; ++i)
        t->p[i] = p[i];
    return t;
}

/*
 * B$ASSN(far source, length, far destination, length): a length of 0
 * means a string descriptor. A fixed destination is padded with spaces;
 * records have the same sizes.
 */
#pragma aux (bcproc) B_ASSN "B$ASSN"
void __far B_ASSN(char __far *src, ushort slen, char __far *dst, ushort dlen)
{
    SD *sd = 0;
    ushort n, i;
    if (!slen) {
        sd = (SD *)(ushort)(unsigned long)src;
        slen = sd->len;
        src = (char __far *)sd->p;
    }
    if (!dlen) {
        SD *dd = (SD *)(ushort)(unsigned long)dst;
        if (sd) {
            B_SASS(sd, dd);
            return;
        }
        str_free(dd);
        str_alloc(dd, slen);
        for (i = 0; i < slen; ++i)
            dd->p[i] = src[i];
        return;
    }
    n = slen < dlen ? slen : dlen;
    if (src < dst) {
        for (i = n; i--;)
            dst[i] = src[i];
    } else {
        for (i = 0; i < n; ++i)
            dst[i] = src[i];
    }
    for (i = n; i < dlen; ++i)
        dst[i] = ' ';
    if (sd)
        str_done(sd);
}

/*
 * a$ = x$ + y$ when neither is a temporary, as BC compiles it:
 * B$SACT(a, x, y). When a is x and its characters are the last block of
 * the string space, y is appended in place.
 */
#pragma aux (bcproc) B_SACT "B$SACT"
void __far B_SACT(SD *dst, SD *a, SD *b)
{
    Blk *blk = dst == a ? block_of(dst) : 0;
    if (blk && (char *)blk + blk->size == s_top && b->len &&
        (unsigned long)a->len + b->len <= 32767) {
        ushort n = a->len + b->len;
        ushort size = sizeof(Blk) + ((n + 1) & ~1u);
        if ((ushort)(n_lo - (char *)blk) >= size) {
            mem_copy(dst->p + dst->len, b->p, b->len);
            blk->size = size;
            s_top = (char *)blk + size;
            dst->len = n;
            str_done(b);
            return;
        }
    }
    B_SASS(B_SCAT(a, b), dst);
}
