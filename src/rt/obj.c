/*
 * BASIC-16 runtime: objects (classes, not in QBX).
 *
 * An object is a fixed block of DGROUP: the near address of its class
 * (CLASS@, written by BC16's CodeGen::classEnd), the number of references,
 * then its fields. It is freed with its last reference: SUB FINALIZE is
 * called (that of its class, then those of the base classes), then its strings, arrays and references are released.
 *
 * Objects without references wait in a list, linked by their count, so
 * that freeing a long chain of objects does not need a deep stack.
 */
#include "rt.h"

#define E_OBJECT 91

typedef struct Class {
    ushort size;
    const struct Class *base;
    void (__far *fin)(void);    /* SUB FINALIZE */
    ushort fields[1];           /* its own, see classEnd() */
} Class;

typedef struct Obj {
    const Class *cls;
    ushort refs;
} Obj;

#pragma aux (bcproc) arr_dim "*"
void __far arr_dim(ushort *args, int mode);
#pragma aux (bcproc) B_ERAS "B$ERAS"
void __far B_ERAS(AD *d);

/* Calls c->fin with ME = o (BC's convention, see bcproc). at, the BASIC
   code that is running, is left above ME for err.c (caller_of()). */
void call_fin(const Class *c, ushort o, unsigned long at);
#pragma aux call_fin = "push dx" "push cx" "push ax" \
    "call dword ptr 4[bx]" "add sp, 4" \
    parm [bx] [ax] [cx dx] modify [ax bx cx dx es];

unsigned long __far rt_caller_at(void);
#pragma aux rt_caller_at "rt_caller" value [dx ax] modify [bx cx]

static Obj *dead;

static void drop(Obj *o)
{
    if (o && --o->refs == 0) {
        o->refs = (ushort)dead;
        dead = o;
    }
}

static void drop_all(AD *d)
{
    ushort n = 1, i;
    ushort __far *p;
    if (!d->seg)
        return;
    for (i = 0; i < d->ndims; ++i)
        n *= d->dims[2 * i];
    p = (ushort __far *)MK_FP(d->seg, d->off);
    /* backwards: the first ones are then finalized first */
    for (p += n; n--;) {
        Obj *o = (Obj *)*--p;
        *p = 0;
        drop(o);
    }
}

/* Calls the FINALIZEs of o; 0 if one of them kept a reference */
static int finalize(Obj *o)
{
    const Class *c;
    unsigned long at;
    for (c = o->cls; c; c = c->base) {
        if (!c->fin)
            continue;
        at = rt_caller_at();                /* IP << 16 | CS */
        call_fin(c, (ushort)o, at);
        if (o->refs != 1) {
            --o->refs;
            return 0;
        }
    }
    return 1;
}

/* Releases the fields of o, then o itself */
static void dispose(Obj *o)
{
    const Class *c;
    const ushort *f;
    for (c = o->cls; c; c = c->base) {
        for (f = c->fields; *f; f += 2) {
            char *at = (char *)o + f[1];
            if (*f == 1) {
                str_free((SD *)at);
            } else if (*f == 2) {
                drop(*(Obj **)at);
            } else {
                if (f[2] == 2)
                    drop_all((AD *)at);
                B_ERAS((AD *)at);
                f += 3 + 2 * (f[3] & 0xFF);
            }
        }
    }
    near_free(o);
}

/* The objects whose FINALIZE is running, with the place of bury() on the
   stack: an error may leave FINALIZE for good. */
#define MAX_FINAL 8
static struct {
    Obj *o;
    ushort sp;
} final[MAX_FINAL];
static ushort nfinal;

/* Frees the objects without references. SUB FINALIZE may do it too. */
static void bury(void)
{
    Obj *o;
    ushort sp = (ushort)&o;
    while (nfinal && final[nfinal - 1].sp <= sp) {
        /* left by an error: FINALIZE is not called again */
        o = final[--nfinal].o;
        if (--o->refs == 0)
            dispose(o);
    }
    while ((o = dead) != 0) {
        ushort n = nfinal;
        dead = (Obj *)o->refs;
        o->refs = 1;
        if (n < MAX_FINAL) {
            final[n].o = o;
            final[n].sp = sp;
            nfinal = n + 1;
        }
        if (finalize(o)) {
            nfinal = n;
            dispose(o);
        }
        nfinal = n;
    }
}

/* A new object with one reference */
static void release(ushort o)
{
    drop((Obj *)o);
    bury();
}

#pragma aux (bcproc) B_OBJN "B$OBJN"
ushort __far B_OBJN(const Class *c)
{
    Obj *o = (Obj *)near_alloc(c->size);
    const ushort *f;
    char *p;
    ushort n;
    if (!o)
        rt_error(E_MEMORY);
    p = (char *)o;
    for (n = c->size; n--;)
        *p++ = 0;
    o->cls = c;
    obj_release = release;
    o->refs = 1;
    for (; c; c = c->base) {
        for (f = c->fields; *f; f += 2) {
            if (*f != 3)
                continue;
            n = f[3] & 0xFF;
            if (n) {
                /* arr_dim's arguments: descriptor, then as in the class */
                ushort args[3 + 2 * 8], i;
                args[0] = (ushort)o + f[1];
                for (i = 0; i < 2 + 2 * n; ++i)
                    args[1 + i] = f[3 + i];
                arr_dim(args, 0);
            }
            f += 3 + 2 * n;
        }
    }
    return (ushort)o;
}

/* TYPEOF o IS c */
#pragma aux (bcproc) B_OBJI "B$OBJI"
int __far B_OBJI(const Obj *o, const Class *c)
{
    const Class *k = o ? o->cls : 0;
    while (k && k != c)
        k = k->base;
    return k ? -1 : 0;
}

/* *to = o, whose reference moves to it */
#pragma aux (bcproc) B_OBJM "B$OBJM"
void __far B_OBJM(Obj *o, ushort __far *to)
{
    Obj *old = (Obj *)*to;
    *to = (ushort)o;
    drop(old);
    bury();
}

/* *to = o, with a new reference */
#pragma aux (bcproc) B_OBJS "B$OBJS"
void __far B_OBJS(Obj *o, ushort __far *to)
{
    if (o)
        ++o->refs;
    B_OBJM(o, to);
}

/* One more reference to o, which is returned */
#pragma aux (bcproc) B_OBJA "B$OBJA"
Obj *__far B_OBJA(Obj *o)
{
    if (o)
        ++o->refs;
    return o;
}

/* o, which must be NOTHING or of class c; owned: its reference is dropped
   when it is not */
#pragma aux (bcproc) B_OBJK "B$OBJK"
Obj *__far B_OBJK(Obj *o, const Class *c, int owned)
{
    if (o && !B_OBJI(o, c)) {
        if (owned) {
            drop(o);
            bury();
        }
        rt_error(E_TYPE);
    }
    return o;
}

/* Drops a reference in AX, or the one of a variable */
#pragma aux (bcproc) B_OBJR "B$OBJR"
void __far B_OBJR(Obj *o)
{
    drop(o);
    bury();
}

#pragma aux (bcproc) B_OBJD "B$OBJD"
void __far B_OBJD(Obj **var)
{
    Obj *o = *var;
    *var = 0;
    drop(o);
    bury();
}

/* ERASE, REDIM of an array of objects, before the array itself */
#pragma aux (bcproc) B_OBJE "B$OBJE"
void __far B_OBJE(AD *d)
{
    drop_all(d);
    bury();
}

/* ERASE of an array field with bounds: its elements are cleared */
#pragma aux (bcproc) B_OBJC "B$OBJC"
void __far B_OBJC(AD *d)
{
    if (!d->seg)
        return;
    d->flags |= AF_STATIC;
    B_ERAS(d);
    d->flags &= ~AF_STATIC;
}

#pragma aux (bcproc) B_OBJ0 "B$OBJ0"
void __far B_OBJ0(void)
{
    rt_error(E_OBJECT);
}
