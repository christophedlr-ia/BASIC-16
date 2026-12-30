/*
 * BASIC-16 runtime: dynamic arrays (DIM, REDIM, ERASE, LBOUND, UBOUND).
 *
 * The descriptor has the QBX layout (rt.h). A numeric or record array is
 * a DOS memory block (far, offset 0); a string array is a fixed block of
 * descriptors in DGROUP.
 */
#include "rt.h"

static ushort get_ds(void);
#pragma aux get_ds = "mov ax,ds" value [ax]

static unsigned long elements(const AD *d)
{
    unsigned long n = 1;
    int i;
    for (i = 0; i < d->ndims; ++i)
        n *= d->dims[2 * i];
    return n;
}

static void free_strings(SD *s, ushort count)
{
    while (count--)
        str_free(s++);
}

/* clears or copies up to 1 MB, from paragraph boundaries */
static void huge_clear(ushort seg, ulong n)
{
    for (; n > 0x8000UL; n -= 0x8000UL, seg += 0x800)
        far_set(seg, 0, 0, 0x8000U);
    far_set(seg, 0, 0, (ushort)n);
}

static void huge_copy(ushort to, ushort from, ulong n)
{
    for (; n > 0x8000UL; n -= 0x8000UL, to += 0x800, from += 0x800)
        far_copy(to, 0, from, 0, 0x8000U);
    far_copy(to, 0, from, 0, (ushort)n);
}

static ulong total_size(const AD *d)
{
    return d->size | (d->flags & AF_HUGE ? (ulong)d->res << 16 : 0);
}

static void release(AD *d)
{
    if (!d->seg)
        return;
    if (d->flags & AF_STRING) {
        free_strings((SD *)d->off, d->size / sizeof(SD));
        near_free((void *)d->off);
    } else {
        dos_free(d->seg);
    }
    d->off = d->seg = 0;
    d->size = d->res = 0;
}

/*
 * arr_dim(args, mode), from B$DDIM (0), B$RDIM (1), B$RDMP (2): args are
 * the descriptor, dimensions + flags << 8, the element size, then for
 * each dimension from the last one: upper, lower bound.
 */
#pragma aux (bcproc) arr_dim "*"
void __far arr_dim(ushort *args, int mode)
{
    AD *d = (AD *)args[0];
    int nd = args[1] & 0xFF;
    uchar flags = (uchar)(args[1] >> 8);
    ushort esize = args[2];
    unsigned long count = 1;
    long lin = 0;
    ushort size, off, seg;
    ulong most = flags & AF_HUGE ? 0xFFFFFUL : 65535UL;
    AD old;
    int i;

    for (i = 0; i < nd; ++i) {
        int upper = (int)args[3 + 2 * i];
        int lower = (int)args[4 + 2 * i];
        if (upper < lower)
            rt_error(E_SUBSCRIPT);
        {
            ulong n = (ushort)(upper - lower) + 1UL;
            if (count > most / n)
                rt_error(flags & AF_HUGE ? E_MEMORY : E_SUBSCRIPT);
            count *= n;
        }
    }
    if (count > most / esize)
        rt_error(flags & AF_HUGE ? E_MEMORY : E_SUBSCRIPT);
    count *= esize;
    /* as QBX: over 128 KB only when no element crosses a 64 KB limit */
    if (count > 0x20000UL && (esize & (esize - 1)))
        rt_error(E_SUBSCRIPT);
    size = (ushort)count;

    if (mode == 0 && d->seg)
        rt_error(E_DUPDEF);
    old = *d;
    if (mode != 2)
        release(d);

    if (flags & AF_STRING) {
        off = (ushort)near_alloc(size ? size : 2);
        if (!off)
            rt_error(E_MEMORY);
        seg = get_ds();
        far_set(seg, off, 0, size);
    } else {
        seg = dos_alloc((ushort)((count + 15) >> 4) ? (ushort)((count + 15) >> 4) : 1);
        if (!seg)
            rt_error(E_MEMORY);
        off = 0;
        huge_clear(seg, count);
    }

    if (mode == 2 && old.seg) {
        /* REDIM PRESERVE: the data as it was, up to the new size */
        ulong was = total_size(&old);
        ushort n = was < count ? (ushort)was : size;
        if (flags & AF_STRING) {
            SD *from = (SD *)old.off, *to = (SD *)off;
            ushort k, m = n / sizeof(SD);
            for (k = 0; k < m; ++k) {
                to[k] = from[k];
                str_owner(&to[k]);
                from[k].len = 0;
                from[k].p = 0;
            }
        } else {
            huge_copy(seg, old.seg, was < count ? was : count);
        }
        release(d);
    }

    d->off = off;
    d->seg = seg;
    d->size = size;
    d->res = (ushort)(count >> 16);
    d->ndims = (uchar)nd;
    d->flags = flags;
    d->esize = esize;
    for (i = 0; i < nd; ++i) {
        int upper = (int)args[3 + 2 * i];
        int lower = (int)args[4 + 2 * i];
        d->dims[2 * i] = (ushort)(upper - lower + 1);
        d->dims[2 * i + 1] = (ushort)lower;
    }
    /* linear index of the lower bounds: l1 + n1 * (l2 + n2 * ...) */
    for (i = 0; i < nd; ++i)
        lin = (int)d->dims[2 * i + 1] + (long)d->dims[2 * i] * lin;
    d->base = (ushort)(off - (ushort)lin * esize);
}

/*
 * arr_elem(d, subs), from B$HARY (qbxobj.asm): the address of an element;
 * the subscripts from the last one, as the dimensions. Checked, as by QBX.
 * In an array over 64 KB the offset returned is below 16, so that no
 * element crosses the end of a segment.
 */
#pragma aux (bcproc) arr_elem "*"
void __far *__far arr_elem(AD *d, const int *subs, int n)
{
    ulong at = 0;
    int i;
    if ((!d->seg && !(d->flags & AF_STATIC)) || n != d->ndims)
        rt_error(E_SUBSCRIPT);
    for (i = 0; i < n; ++i) {
        ushort k = (ushort)(subs[i] - (int)d->dims[2 * i + 1]);
        if (subs[i] < (int)d->dims[2 * i + 1] || k >= d->dims[2 * i])
            rt_error(E_SUBSCRIPT);
        at = at * d->dims[2 * i] + k;
    }
    at *= d->esize;
    if ((d->flags & AF_HUGE) && d->res)
        return MK_FP(d->seg + (ushort)(at >> 4), (ushort)at & 15);
    return MK_FP(d->seg, d->off + (ushort)at);
}

/* ERASE: frees a dynamic array, clears a static one */
#pragma aux (bcproc) B_ERAS "B$ERAS"
void __far B_ERAS(AD *d)
{
    if (d->flags & AF_STATIC) {
        unsigned long n = elements(d) * d->esize;
        if (d->flags & AF_STRING)
            free_strings((SD *)d->off, (ushort)(n / sizeof(SD)));
        else
            far_set(d->seg, d->off, 0, (ushort)n);
        return;
    }
    release(d);
}

static int bound(AD *d, int dim, int upper)
{
    int j;
    if ((!d->seg && !(d->flags & AF_STATIC)) || dim < 1 || dim > d->ndims)
        rt_error(E_SUBSCRIPT);
    j = d->ndims - dim;
    return (int)d->dims[2 * j + 1] + (upper ? (int)d->dims[2 * j] - 1 : 0);
}

#pragma aux (bcproc) B_LBND "B$LBND"
int __far B_LBND(AD *d, int dim)
{
    return bound(d, dim, 0);
}

#pragma aux (bcproc) B_UBND "B$UBND"
int __far B_UBND(AD *d, int dim)
{
    return bound(d, dim, 1);
}
