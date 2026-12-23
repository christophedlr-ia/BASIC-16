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
    d->size = 0;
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
    AD old;
    int i;

    for (i = 0; i < nd; ++i) {
        int upper = (int)args[3 + 2 * i];
        int lower = (int)args[4 + 2 * i];
        if (upper < lower)
            rt_error(E_SUBSCRIPT);
        count *= (unsigned long)(upper - lower + 1);
        if (count > 65535L)
            rt_error(E_SUBSCRIPT);
    }
    count *= esize;
    if (count > 65535L)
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
        far_set(seg, 0, 0, size);
    }

    if (mode == 2 && old.seg) {
        /* REDIM PRESERVE: the data as it was, up to the new size */
        ushort n = old.size < size ? old.size : size;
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
            far_copy(seg, off, old.seg, old.off, n);
        }
        release(d);
    }

    d->off = off;
    d->seg = seg;
    d->size = size;
    d->res = 0;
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
