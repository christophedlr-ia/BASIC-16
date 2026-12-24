/*
 * BASIC-16 runtime: ISAM tables. The file format is ours (see the wiki page
 * "ISAM"), not the one of BC 7.1's PROISAMD; what the statements do, errors
 * and positions included, is what was observed with it.
 *
 * A table is a list of slots, a byte (1: a record, 0: deleted) and the
 * columns, that lie one after the other in the table's pages. Deleted slots
 * are not used again before the table is empty. An index is a sorted list of
 * slot numbers, in pages that a directory page lists.
 */
#include "isam.h"

/* a table's page */
#define T_NAME  0                   /* 31 bytes, in capitals */
#define T_SLOT  32                  /* the size of a slot */
#define T_SLOTS 34                  /* number of slots */
#define T_COUNT 38                  /* number of records */
#define T_MAP   42                  /* a page: pages of page numbers */
#define T_DESC  44                  /* a page: the columns, as B$IOPN's
                                       description of the TYPE */
#define T_INDEX 46                  /* a page: the indexes */
#define T_NIDX  48

/* an index, in the T_INDEX page */
typedef struct Col {
    uchar type, size;
    ushort off;                     /* in the slot */
} Col;
#define MAXCOL 10
typedef struct Index {
    char name[31];                  /* as given */
    uchar ncols;
    uchar unique;
    uchar res;
    ushort dir;                     /* a page: the number of leaves, then
                                       their pages; a leaf: the number of
                                       slots, 0, then their numbers */
    Col cols[MAXCOL];
} Index;
#define MAXIDX (PSIZE / sizeof(Index))
#define MAXLEAF (PSIZE / 2 - 1)
#define PERLEAF (PSIZE / 4 - 1)

#define C_INT 3
#define C_LONG 4
#define C_DBL 5
#define C_CY 7
#define C_LSTR 8                    /* longer than 255: not in an index */
#define C_LTYPE 9
#define C_STR 12
#define C_TYPE 13

/* an open table: File.buf */
typedef struct Table {
    uchar db;
    uchar state;                    /* S_xxx */
    ushort tpage;
    ushort slot;                    /* T_SLOT */
    ushort rec;                     /* the size of the program's TYPE */
    ushort seg;                     /* a DOS block: the map, 3 slots */
    ushort nmap;
    ushort place, work, old;        /* the slots' segments */
    uchar index;                    /* the current one, from 1; or 0 */
    uchar moved;                    /* the record is not at its place any
                                       more: UPDATE changed the key */
    uchar lost;                     /* ... and then DELETE: no record until
                                       the next move */
    long cur;                       /* the current slot; the slot in place
                                       gives the place in the index */
} Table;
enum { S_BOF, S_ON, S_EOF };

/* the program's columns: in the map */
typedef struct Map {
    ushort from, to, size;          /* in the TYPE, in the slot */
} Map;

/* the index the functions below work with */
static Index ix;

#define TP(t) page((t)->db, (t)->tpage, 0)
#define MEM(seg) ((uchar __far *)MK_FP(seg, 0))

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? c - 32 : c;
}

/* a name of a table, an index, a column: consumed; 0 if it is not valid */
static int name_arg(SD *s, char *out)
{
    ushort i, n = s->len;
    int ok = n && n <= 30;
    for (i = 0; ok && i < n; ++i) {
        char c = s->p[i], u = upper(c);
        out[i] = c;
        if (!(u >= 'A' && u <= 'Z') &&
            !(i && ((c >= '0' && c <= '9') || c == '_')))
            ok = 0;
    }
    if (ok)
        out[n] = 0;
    str_done(s);
    return ok;
}

static int same(const char *a, const char __far *b)
{
    while (*a && upper(*a) == upper(*b)) {
        ++a;
        ++b;
    }
    return upper(*a) == upper(*b);
}

/* ------------------------------------------------------------------ */
/* Slots */

/* n bytes of a slot, from or (wr) to memory */
static void slot_io(Table *t, long slot, ushort off, uchar __far *m,
                    ushort n, int wr)
{
    unsigned long pos = (unsigned long)slot * t->slot + off;
    while (n) {
        ushort at = (ushort)pos & (PSIZE - 1), k = PSIZE - at, no, p;
        unsigned long q = pos >> 11;
        ushort hi = (ushort)(q >> 10), lo = ((ushort)q & 1023) * 2;
        ushort map = W(TP(t), T_MAP);
        if (k > n)
            k = n;
        if (hi >= PSIZE / 2)
            rt_error(61);
        no = W(page(t->db, map, 0), hi * 2);
        if (!no && wr) {
            no = page_new(t->db);
            W(page(t->db, map, 1), hi * 2) = no;
        }
        p = no ? W(page(t->db, no, 0), lo) : 0;
        if (!p && wr) {
            p = page_new(t->db);
            W(page(t->db, no, 1), lo) = p;
        }
        if (!p)
            rt_error(88);
        if (wr)
            copy(page(t->db, p, 1) + at, m, k);
        else
            copy(m, page(t->db, p, 0) + at, k);
        m += k;
        pos += k;
        n -= k;
    }
}

static int live(Table *t, long slot)
{
    uchar b = 0;
    if (slot < 0 || slot >= L(TP(t), T_SLOTS))
        return 0;
    slot_io(t, slot, 0, &b, 1, 0);
    return b;
}

/* the next record in the table after slot (d 1) or before it (d -1);
   -1: none */
static long neighbor(Table *t, long slot, int d)
{
    long n = L(TP(t), T_SLOTS);
    for (slot += d; slot >= 0 && slot < n; slot += d)
        if (live(t, slot))
            return slot;
    return -1;
}

/* ------------------------------------------------------------------ */
/* Indexes */

static void load_index(Table *t, uchar n)
{
    ushort p = W(TP(t), T_INDEX);
    copy(&ix, page(t->db, p, 0) + n * sizeof(Index), sizeof ix);
}

static int cmp_num(uchar type, const ushort __far *a, const ushort __far *b)
{
    int n = type == C_INT ? 1 : type == C_LONG ? 2 : 4, i;
    int sa = a[n - 1] >> 15, sb = b[n - 1] >> 15;
    if (type == C_DBL && !((a[3] | b[3]) & 0x7FFF) &&
        !(a[0] | a[1] | a[2] | b[0] | b[1] | b[2]))
        return 0;                   /* 0 and -0 */
    if (sa != sb)
        return sa ? -1 : 1;
    for (i = n - 1; i >= 0; --i)
        if (a[i] != b[i])
            return (a[i] < b[i]) != (type == C_DBL && sa) ? -1 : 1;
    return 0;
}

/* compares the first n columns of a slot in memory with a record */
static int cmp_slot(Table *t, const uchar __far *a, long slot, uchar n)
{
    static uchar col[256];
    uchar i;
    for (i = 0; i < n; ++i) {
        const Col *c = &ix.cols[i];
        const uchar __far *p = a + c->off;
        int r;
        slot_io(t, slot, c->off, col, c->size, 0);
        if (c->type == C_STR) {
            r = text_comp(p, c->size, col, c->size);
        } else if (c->type == C_TYPE) {     /* a record: its bytes */
            ushort k = 0;
            while (k < c->size && p[k] == col[k])
                ++k;
            r = k == c->size ? 0 : p[k] < col[k] ? -1 : 1;
        } else {
            r = cmp_num(c->type, (const ushort __far *)p,
                        (const ushort __far *)col);
        }
        if (r)
            return r;
    }
    return 0;
}

/* a position in an index */
typedef struct Pos {
    ushort leaf, i;                 /* leaf = the number of leaves: end */
} Pos;

static long entry(Table *t, const Pos *p)
{
    ushort leaf = W(page(t->db, ix.dir, 0), 2 + p->leaf * 2);
    return L(page(t->db, leaf, 0), 4 + p->i * 4);
}

static ushort leaf_size(Table *t, ushort leaf)
{
    ushort no = W(page(t->db, ix.dir, 0), 2 + leaf * 2);
    return W(page(t->db, no, 0), 0);
}

/* the first entry after the key (n columns in memory) and slot number:
   equal keys are in the order of the slots */
static void find(Table *t, const uchar __far *key, uchar n, long slot,
                 Pos *p)
{
    ushort lo = 0, hi = W(page(t->db, ix.dir, 0), 0), leaves = hi;
    p->i = 0;
    /* the last leaf that starts before */
    while (lo < hi) {
        ushort m = (lo + hi) >> 1;
        long e;
        int c;
        p->leaf = m;
        e = entry(t, p);
        c = cmp_slot(t, key, e, n);
        if (c > 0 || (!c && slot >= e))
            lo = m + 1;
        else
            hi = m;
    }
    if (!lo) {
        p->leaf = 0;
        return;
    }
    p->leaf = lo - 1;
    lo = 1;
    hi = leaf_size(t, p->leaf);
    while (lo < hi) {
        ushort m = (lo + hi) >> 1;
        long e;
        int c;
        p->i = m;
        e = entry(t, p);
        c = cmp_slot(t, key, e, n);
        if (c > 0 || (!c && slot >= e))
            lo = m + 1;
        else
            hi = m;
    }
    p->i = lo;
    if (lo >= leaf_size(t, p->leaf) && p->leaf + 1 < leaves) {
        ++p->leaf;
        p->i = 0;
    }
}

/* an entry there? (find gives the end as a place after the last leaf's) */
static int at_end(Table *t, const Pos *p)
{
    return p->leaf >= W(page(t->db, ix.dir, 0), 0) ||
           p->i >= leaf_size(t, p->leaf);
}

/* a key equal to the one in memory (all the columns) */
static int has_key(Table *t, const uchar __far *key)
{
    Pos p;
    find(t, key, ix.ncols, -1, &p);
    return !at_end(t, &p) && !cmp_slot(t, key, entry(t, &p), ix.ncols);
}

static void move_bytes(uchar __far *d, const uchar __far *s, ushort n)
{
    if ((ushort)d < (ushort)s) {
        while (n--)
            *d++ = *s++;
    } else {
        d += n;
        s += n;
        while (n--)
            *--d = *--s;
    }
}

static void index_add(Table *t, const uchar __far *key, long slot)
{
    Pos p;
    uchar __far *d;
    ushort no, n;
    find(t, key, ix.ncols, slot, &p);
    d = page(t->db, ix.dir, 0);
    if (!W(d, 0)) {
        no = page_new(t->db);
        d = page(t->db, ix.dir, 1);
        W(d, 0) = 1;
        W(d, 2) = no;
    }
    no = W(page(t->db, ix.dir, 0), 2 + p.leaf * 2);
    n = W(page(t->db, no, 0), 0);
    if (n == PERLEAF) {
        /* in two; at the very end, a new leaf alone */
        ushort keep = p.i == n ? n : n / 2, no2;
        if (W(page(t->db, ix.dir, 0), 0) == MAXLEAF)
            rt_error(61);
        no2 = page_new(t->db);
        copy(page(t->db, no2, 1) + 4, page(t->db, no, 0) + 4 + keep * 4,
             (n - keep) * 4);
        W(page(t->db, no2, 1), 0) = n - keep;
        W(page(t->db, no, 1), 0) = keep;
        d = page(t->db, ix.dir, 1);
        move_bytes(d + 2 + (p.leaf + 2) * 2, d + 2 + (p.leaf + 1) * 2,
                   (W(d, 0) - p.leaf - 1) * 2);
        W(d, 2 + (p.leaf + 1) * 2) = no2;
        ++W(d, 0);
        if (p.i >= keep && (p.i > keep || keep == n)) {
            p.i -= keep;
            no = no2;
            n -= keep;
        } else {
            n = keep;
        }
    }
    d = page(t->db, no, 1);
    move_bytes(d + 8 + p.i * 4, d + 4 + p.i * 4, (n - p.i) * 4);
    L(d, 4 + p.i * 4) = slot;
    W(d, 0) = n + 1;
}

static void index_del(Table *t, const uchar __far *key, long slot)
{
    Pos p;
    uchar __far *d;
    ushort no, n;
    find(t, key, ix.ncols, slot - 1, &p);
    if (at_end(t, &p) || entry(t, &p) != slot)
        rt_error(88);
    no = W(page(t->db, ix.dir, 0), 2 + p.leaf * 2);
    d = page(t->db, no, 1);
    n = --W(d, 0);
    move_bytes(d + 4 + p.i * 4, d + 8 + p.i * 4, (n - p.i) * 4);
    if (!n) {
        page_free(t->db, no);
        d = page(t->db, ix.dir, 1);
        n = --W(d, 0);
        move_bytes(d + 2 + p.leaf * 2, d + 4 + p.leaf * 2,
                   (n - p.leaf) * 2);
    }
}

/* ------------------------------------------------------------------ */
/* The position */

static void set_cur(Table *t, long slot)
{
    t->moved = t->lost = 0;
    t->cur = slot;
    t->state = S_ON;
    slot_io(t, slot, 0, MEM(t->place), t->slot, 0);
}

/* the record at p, or the end of the table */
static void set_pos(Table *t, const Pos *p)
{
    if (at_end(t, p))
        t->state = S_EOF;
    else
        set_cur(t, entry(t, p));
}

static long table_count(Table *t)
{
    return L(TP(t), T_COUNT);
}

/* MOVEFIRST and so on: 0, 4, 8, 12 */
static void move(Table *t, int how)
{
    Pos p;
    long slot;
    if (!table_count(t)) {
        t->state = S_BOF;
        return;
    }
    if (how == 8) {
        if (t->state == S_EOF)
            return;
        if (t->state == S_BOF)
            how = 0;
    } else if (how == 12) {
        if (t->state == S_BOF)
            return;
        if (t->state == S_EOF)
            how = 4;
    }
    if (!t->index) {
        slot = how == 0 ? neighbor(t, -1, 1)
             : how == 4 ? neighbor(t, L(TP(t), T_SLOTS), -1)
             : neighbor(t, t->cur, how == 8 ? 1 : -1);
        if (slot >= 0)
            set_cur(t, slot);
        else
            t->state = how == 12 ? S_BOF : S_EOF;
        return;
    }
    load_index(t, t->index - 1);
    p.leaf = p.i = 0;
    if (how == 4) {
        p.leaf = W(page(t->db, ix.dir, 0), 0) - 1;
        p.i = leaf_size(t, p.leaf) - 1;
    } else if (how == 8) {
        find(t, MEM(t->place), ix.ncols, t->cur, &p);
    } else if (how == 12) {
        find(t, MEM(t->place), ix.ncols, t->cur - 1, &p);
        if (p.i) {
            --p.i;
        } else if (p.leaf) {
            --p.leaf;
            p.i = leaf_size(t, p.leaf) - 1;
        } else {
            t->state = S_BOF;
            return;
        }
    }
    set_pos(t, &p);
}

/* the current record is needed: error 85 */
static void need_cur(Table *t)
{
    if (t->state != S_ON || t->lost)
        rt_error(85);
}

/* an open table, by its number */
static Table *table(int num)
{
    File *f = file_get(num);
    if (f->mode != M_ISAM)
        rt_error(54);
    return (Table *)f->buf;
}

/* ------------------------------------------------------------------ */
/* OPEN, CLOSE */

static ushort type_size(uchar code)
{
    return code == C_INT ? 2 : code == C_LONG ? 4 : 8;
}

/* the next column of a description */
static const char __far *next_col(const uchar __far **d, uchar *code,
                                  ushort *size)
{
    const uchar __far *p = *d;
    const char __far *name;
    *code = *p++;
    if (*code >= C_LSTR) {
        *size = W(p, 0);
        p += 2;
    } else {
        *size = type_size(*code);
    }
    name = (const char __far *)p;
    while (*p++)
        ;
    *d = p;
    return name;
}

/* the page of a table, 0 if there is none; *at: its place in the list */
static ushort find_table(uchar db, const char *name, ushort *at)
{
    ushort i, n = W(page(db, 0, 0), H_TABLES);
    for (i = 0; i < n; ++i) {
        ushort no = W(page(db, 0, 0), H_TABLES + 2 + i * 2);
        if (same(name, (const char __far *)page(db, no, 0) + T_NAME)) {
            *at = i;
            return no;
        }
    }
    return 0;
}

static ushort new_table(uchar db, const char *name,
                        const uchar __far *desc, ushort len, ushort slot)
{
    ushort no = page_new(db), map = page_new(db), d = page_new(db);
    ushort idx = page_new(db), n, i;
    uchar __far *p = page(db, no, 1);
    for (i = 0; name[i]; ++i)
        p[T_NAME + i] = upper(name[i]);
    W(p, T_SLOT) = slot;
    W(p, T_MAP) = map;
    W(p, T_DESC) = d;
    W(p, T_INDEX) = idx;
    copy(page(db, d, 1), desc, len);
    p = page(db, 0, 1);
    n = W(p, H_TABLES)++;
    W(p, H_TABLES + 2 + n * 2) = no;
    return no;
}

static Table *is_open(uchar db, ushort tpage)
{
    File *f;
    for (f = files; f; f = f->next)
        if (f->mode == M_ISAM && ((Table *)f->buf)->db == db &&
            ((Table *)f->buf)->tpage == tpage)
            return (Table *)f->buf;
    return 0;
}

static int info(File *f, int what)
{
    Table *t = (Table *)f->buf;
    if (!what)
        return t->state == S_EOF || !table_count(t) ? -1 : 0;
    tr_commit();
    dos_free(t->seg);
    --dbs[t->db].tables;
    db_close(t->db);
    file_free(f);
    return 0;
}

static long count(File *f)
{
    return table_count((Table *)f->buf);
}

static void fail(uchar db, int e)
{
    db_close(db);
    rt_error(e);
}

#pragma aux (bcproc) B_IOPN "B$IOPN"
void __far B_IOPN(SD *dbname, SD *tname, int num, int unused,
                  const uchar __far *desc)
{
    char name[31];
    int db;
    ushort n = W(desc, 0), i, len, at, tpage, rec = 0, para;
    const uchar __far *d = desc + 2;
    uchar code;
    ushort size;
    File *f;
    Table *t;
    (void)unused;
    db = name_arg(tname, name);
    if (num < 1 || num > 255 || !dbname->len)
        rt_error(52);
    if (file_find(num))
        rt_error(55);
    if (!db)
        rt_error(81);               /* Invalid name */
    for (i = 0; i < n; ++i) {
        next_col(&d, &code, &size);
        rec += size;
    }
    len = (ushort)d - (ushort)desc;
    tr_commit();
    db = db_open(path_z(dbname), 1);
    if (db < 0)
        rt_error(-db);
    tpage = find_table((uchar)db, name, &at);
    if (!tpage) {
        if (len > PSIZE)
            fail((uchar)db, E_FUNC);
        if (W(page((uchar)db, 0, 0), H_TABLES) >= H_MAX)
            fail((uchar)db, 67);
        tpage = new_table((uchar)db, name, desc, len, rec + 1);
    } else if (is_open((uchar)db, tpage)) {
        rt_error(55);
    }

    f = file_new(num, sizeof(Table));
    t = (Table *)f->buf;
    t->db = (uchar)db;
    t->tpage = tpage;
    t->slot = W(TP(t), T_SLOT);
    t->rec = rec;
    t->nmap = n;
    para = (t->slot + 15) >> 4;
    size = (n * sizeof(Map) + 15) >> 4;
    t->seg = dos_alloc(size + para * 3);
    if (!t->seg) {
        file_free(f);
        fail((uchar)db, E_MEMORY);
    }
    t->place = t->seg + size;
    t->work = t->place + para;
    t->old = t->work + para;

    /* the program's columns in the table */
    d = desc + 2;
    rec = 0;
    for (i = 0; i < n; ++i) {
        const char __far *name1 = next_col(&d, &code, &size);
        const uchar __far *c = page(t->db, W(TP(t), T_DESC), 0);
        Map __far *m = (Map __far *)MK_FP(t->seg, i * sizeof(Map));
        ushort k = W(c, 0), off = 1;
        int e = 84;                 /* Invalid column */
        c += 2;
        for (; k; --k) {
            uchar code2;
            ushort size2, j = 0;
            const char __far *name2 = next_col(&c, &code2, &size2);
            while (name1[j] && name1[j] == name2[j])
                ++j;
            if (name1[j] == name2[j]) {
                e = code == code2 && size == size2 ? 0 : E_TYPE;
                break;
            }
            off += size2;
        }
        if (e) {
            dos_free(t->seg);
            file_free(f);
            fail((uchar)db, e);
        }
        m->from = rec;
        m->to = off;
        m->size = size;
        rec += size;
    }
    f->mode = M_ISAM;
    f->kind = K_DISK;
    f->name = dbs[db].name[0];
    f->name2 = dbs[db].name[1];
    ++dbs[db].tables;
    isam_info = info;
    isam_count = count;
    move(t, 0);
}

/* ------------------------------------------------------------------ */
/* INSERT, UPDATE, RETRIEVE, DELETE */

/* the program's record from or to a slot in memory */
static void convert(Table *t, uchar __far *rec, uchar __far *slot, int to)
{
    const Map __far *m = (const Map __far *)MK_FP(t->seg, 0);
    ushort i;
    for (i = 0; i < t->nmap; ++i, ++m)
        if (to)
            copy(slot + m->to, rec + m->from, m->size);
        else
            copy(rec + m->from, slot + m->to, m->size);
}

static void check_size(Table *t, ushort size)
{
    if (size != t->rec)
        rt_error(E_TYPE);
}

#pragma aux (bcproc) B_SRET "B$SRET"
void __far B_SRET(int num, uchar __far *rec, ushort size)
{
    Table *t = table(num);
    check_size(t, size);
    need_cur(t);
    slot_io(t, t->cur, 0, MEM(t->work), t->slot, 0);
    convert(t, rec, MEM(t->work), 0);
}

#pragma aux (bcproc) B_SINS "B$SINS"
void __far B_SINS(int num, uchar __far *rec, ushort size)
{
    Table *t = table(num);
    uchar __far *w = MEM(t->work);
    const uchar __far *c;
    uchar i, n;
    ushort k, off = 1;
    long slot;
    check_size(t, size);
    /* the columns the program does not have: 0 and spaces */
    far_set(t->work, 0, 0, t->slot);
    w[0] = 1;
    c = page(t->db, W(TP(t), T_DESC), 0);
    k = W(c, 0);
    c += 2;
    for (; k; --k) {
        uchar code;
        ushort s;
        next_col(&c, &code, &s);
        if (code == C_STR || code == C_LSTR)
            far_set(t->work, off, ' ', s);
        off += s;
    }
    convert(t, rec, w, 1);
    n = (uchar)W(TP(t), T_NIDX);
    for (i = 0; i < n; ++i) {
        load_index(t, i);
        if (ix.unique && has_key(t, w))
            rt_error(86);           /* Duplicate value for unique index */
    }
    if (!table_count(t)) {
        L(page(t->db, t->tpage, 1), T_SLOTS) = 0;
        t->state = S_BOF;
    }
    slot = L(TP(t), T_SLOTS);
    slot_io(t, slot, 0, w, t->slot, 1);
    ++L(page(t->db, t->tpage, 1), T_SLOTS);
    ++L(page(t->db, t->tpage, 1), T_COUNT);
    for (i = 0; i < n; ++i) {
        load_index(t, i);
        index_add(t, w, slot);
    }
}

#pragma aux (bcproc) B_SUPD "B$SUPD"
void __far B_SUPD(int num, uchar __far *rec, ushort size)
{
    Table *t = table(num);
    uchar __far *w = MEM(t->work);
    uchar __far *o = MEM(t->old);
    uchar i, n;
    ulong changed = 0;
    check_size(t, size);
    need_cur(t);
    slot_io(t, t->cur, 0, o, t->slot, 0);
    copy(w, o, t->slot);
    convert(t, rec, w, 1);
    n = (uchar)W(TP(t), T_NIDX);
    for (i = 0; i < n; ++i) {
        load_index(t, i);
        if (cmp_slot(t, w, t->cur, ix.ncols)) {
            changed |= 1UL << i;
            if (ix.unique && has_key(t, w))
                rt_error(86);
        }
    }
    for (i = 0; i < n; ++i)
        if (changed & (1UL << i)) {
            load_index(t, i);
            index_del(t, o, t->cur);
        }
    slot_io(t, t->cur, 0, w, t->slot, 1);
    for (i = 0; i < n; ++i)
        if (changed & (1UL << i)) {
            load_index(t, i);
            index_add(t, w, t->cur);
        }
    /* the next moves start from where the record was */
    if (t->index && (changed & (1UL << (t->index - 1))))
        t->moved = 1;
    else if (!t->moved)
        copy(MEM(t->place), w, t->slot);
}

#pragma aux (bcproc) B_SDEL "B$SDEL"
void __far B_SDEL(int num)
{
    Table *t = table(num);
    uchar __far *o = MEM(t->old);
    uchar i, n, zero = 0, lost;
    long slot;
    need_cur(t);
    slot = t->cur;
    slot_io(t, slot, 0, o, t->slot, 0);
    n = (uchar)W(TP(t), T_NIDX);
    for (i = 0; i < n; ++i) {
        load_index(t, i);
        index_del(t, o, slot);
    }
    slot_io(t, slot, 0, &zero, 1, 1);
    --L(page(t->db, t->tpage, 1), T_COUNT);
    lost = t->moved && t->index;
    move(t, 8);                     /* the next record is the current one */
    t->lost = lost && t->state == S_ON;
}

/* ------------------------------------------------------------------ */
/* Moves, indexes */

#pragma aux (bcproc) B_SMOV "B$SMOV"
void __far B_SMOV(int num, int how)
{
    move(table(num), how);
}

#pragma aux (bcproc) B_FBOF "B$FBOF"
int __far B_FBOF(int num)
{
    Table *t = table(num);
    return t->state == S_BOF || !table_count(t) ? -1 : 0;
}

/* the number of an index, from 1, or 0 */
static uchar find_index(Table *t, const char *name)
{
    uchar i, n = (uchar)W(TP(t), T_NIDX);
    for (i = 0; i < n; ++i) {
        load_index(t, i);
        if (same(name, ix.name))
            return i + 1;
    }
    return 0;
}

/* consumes the name; error 83 if there is no such index */
static uchar index_arg(Table *t, SD *s)
{
    char name[31];
    uchar n = name_arg(s, name) ? find_index(t, name) : 0;
    if (!n)
        rt_error(83);               /* Index not found */
    return n;
}

#pragma aux (bcproc) B_SSIN "B$SSIN"
void __far B_SSIN(int num, SD *name)
{
    Table *t = table(num);
    if (!name || !name->len) {
        if (name)
            str_done(name);
        t->index = 0;
    } else {
        t->index = index_arg(t, name);
    }
    move(t, 0);
}

#pragma aux (bcproc) B_FIND "B$FIND"
SD *__far B_FIND(int num)
{
    Table *t = table(num);
    ushort n = 0;
    ix.name[0] = 0;
    if (t->index)
        load_index(t, t->index - 1);
    while (ix.name[n])
        ++n;
    return str_make(ix.name, n);
}

/* gives back the pages of the index in ix */
static void free_index(uchar db)
{
    ushort i, n = W(page(db, ix.dir, 0), 0);
    for (i = 0; i < n; ++i)
        page_free(db, W(page(db, ix.dir, 0), 2 + i * 2));
    page_free(db, ix.dir);
}

/* a: the number of columns, the columns (last one first), unique, i$, n */
#pragma aux (bcproc) is_index "*"
void __far is_index(ushort *a)
{
    ushort ncols = a[0], i, dir;
    Table *t = table(a[ncols + 3]);
    char name[31];
    uchar n;
    long slot;
    int e = 0;
    static Index nx;
    far_set(rt_ds, (ushort)&nx, 0, sizeof nx);
    if (!name_arg((SD *)a[ncols + 2], nx.name) || !ncols)
        rt_error(81);
    if (ncols > MAXCOL)
        rt_error(E_FUNC);
    if (find_index(t, nx.name))
        rt_error(E_DUPDEF);
    n = (uchar)W(TP(t), T_NIDX);
    if (n >= MAXIDX)
        rt_error(E_OVERFLOW);
    for (i = 0; i < ncols; ++i) {
        const uchar __far *c = page(t->db, W(TP(t), T_DESC), 0);
        ushort k = W(c, 0), off = 1;
        if (!name_arg((SD *)a[ncols - i], name))
            rt_error(81);
        c = page(t->db, W(TP(t), T_DESC), 0) + 2;
        for (; k; --k) {
            uchar code;
            ushort size;
            const char __far *col = next_col(&c, &code, &size);
            if (same(name, col)) {
                if (size > 255)
                    k = 0;
                nx.cols[i].type = code;
                nx.cols[i].size = (uchar)size;
                nx.cols[i].off = off;
                break;
            }
            off += size;
        }
        if (!k)
            rt_error(84);           /* Invalid column */
    }
    nx.ncols = (uchar)ncols;
    nx.unique = a[ncols + 1] != 0;
    tr_commit();
    nx.dir = dir = page_new(t->db);
    ix = nx;
    for (slot = neighbor(t, -1, 1); slot >= 0; slot = neighbor(t, slot, 1)) {
        slot_io(t, slot, 0, MEM(t->work), t->slot, 0);
        if (ix.unique && has_key(t, MEM(t->work))) {
            free_index(t->db);
            e = 86;
            break;
        }
        index_add(t, MEM(t->work), slot);
    }
    if (e)
        rt_error(e);
    copy(page(t->db, W(TP(t), T_INDEX), 1) + n * sizeof(Index), &nx,
         sizeof nx);
    ++W(page(t->db, t->tpage, 1), T_NIDX);
}

#pragma aux (bcproc) B_SDIN "B$SDIN"
void __far B_SDIN(int num, SD *name)
{
    Table *t = table(num);
    uchar n = index_arg(t, name);
    ushort k;
    uchar __far *p;
    tr_commit();
    free_index(t->db);
    k = --W(page(t->db, t->tpage, 1), T_NIDX);
    p = page(t->db, W(TP(t), T_INDEX), 1);
    move_bytes(p + (n - 1) * sizeof(Index), p + n * sizeof(Index),
               (k + 1 - n) * sizeof(Index));
    if (t->index == n) {
        t->index = 0;
        move(t, 0);
    } else if (t->index > n) {
        --t->index;
    }
}

/* a: the operator (0 =, 4 >=, 8 >), the size of the keys, the keys (last
   one first, each one a value then its type), n */
#pragma aux (bcproc) is_seek "*"
void __far is_seek(ushort *a)
{
    ushort *k = a + 2 + a[1] / 2;
    Table *t = table(*k);
    uchar n = 0, never = 0;
    uchar __far *w = MEM(t->work);
    Pos p;
    if (!t->index)
        rt_error(87);               /* Invalid operation on NULL index */
    load_index(t, t->index - 1);
    while (k > a + 2) {
        ushort type = *--k;
        Col *c = &ix.cols[n];
        if (n++ >= ix.ncols)
            rt_error(E_SYNTAX);
        if (type == 0xFFFF) {
            SD *s = (SD *)*--k;
            ushort len = s->len;
            if (c->type != C_STR)
                rt_error(E_TYPE);
            if (len > c->size)
                len = c->size;
            far_set(t->work, c->off, ' ', c->size);
            copy(w + c->off, s->p, len);
            str_done(s);
        } else if (type == C_INT || type == C_LONG) {
            long v;
            k -= type == C_INT ? 1 : 2;
            v = type == C_INT ? (long)*(int *)k : *(long *)k;
            if (c->type == C_LONG) {
                L(w, c->off) = v;
            } else {
                if (v != (int)v)
                    rt_error(E_OVERFLOW);
                if (c->type == C_INT)
                    W(w, c->off) = (int)v;
                else
                    never = 1;      /* (it finds nothing) */
            }
        } else {
            k -= 4;
            if (type != c->type)
                rt_error(E_TYPE);
            copy(w + c->off, k, 8);
        }
    }
    if (never) {
        t->state = S_EOF;
        return;
    }
    /* (a key without its last columns comes before the complete ones) */
    find(t, w, n, a[0] == 8 && n == ix.ncols ? 0x7FFFFFFFL : -1, &p);
    if (a[0] == 0 && (n < ix.ncols || at_end(t, &p) ||
                      cmp_slot(t, w, entry(t, &p), n)))
        t->state = S_EOF;
    else
        set_pos(t, &p);
}

/* ------------------------------------------------------------------ */

#pragma aux (bcproc) B_SDTB "B$SDTB"
void __far B_SDTB(SD *dbname, SD *tname)
{
    char name[31];
    int ok = name_arg(tname, name), d;
    uchar db;
    ushort at, no, n, i, j, map;
    uchar __far *p;
    d = db_open(path_z(dbname), 0);
    if (d < 0)
        rt_error(-d);
    db = (uchar)d;
    if (!ok)
        fail(db, 81);
    no = find_table(db, name, &at);
    if (!no)
        fail(db, 82);               /* Table not found */
    if (is_open(db, no))
        rt_error(55);
    tr_commit();
    n = W(page(db, no, 0), T_NIDX);
    for (i = 0; i < n; ++i) {
        copy(&ix, page(db, W(page(db, no, 0), T_INDEX), 0) +
                      i * sizeof(Index), sizeof ix);
        free_index(db);
    }
    map = W(page(db, no, 0), T_MAP);
    for (i = 0; i < PSIZE / 2; ++i) {
        ushort m = W(page(db, map, 0), i * 2);
        if (!m)
            break;
        for (j = 0; j < PSIZE / 2; ++j) {
            ushort q = W(page(db, m, 0), j * 2);
            if (!q)
                break;
            page_free(db, q);
        }
        page_free(db, m);
    }
    page_free(db, map);
    page_free(db, W(page(db, no, 0), T_DESC));
    page_free(db, W(page(db, no, 0), T_INDEX));
    page_free(db, no);
    p = page(db, 0, 1);
    n = --W(p, H_TABLES);
    move_bytes(p + H_TABLES + 2 + at * 2, p + H_TABLES + 4 + at * 2,
               (n - at) * 2);
    db_close(db);
}

/* ------------------------------------------------------------------ */
/* Transactions */

static void need_tr(int on)
{
    if (tr_on != on)
        rt_error(E_FUNC);
}

#pragma aux (bcproc) B_SBTR "B$SBTR"
void __far B_SBTR(void)
{
    need_tr(0);
    tr_begin();
}

#pragma aux (bcproc) B_SCTR "B$SCTR"
void __far B_SCTR(void)
{
    need_tr(1);
    tr_commit();
}

#pragma aux (bcproc) B_SCHK "B$SCHK"
void __far B_SCHK(void)
{
    db_flush();
}

#pragma aux (bcproc) B_FSAV "B$FSAV"
int __far B_FSAV(void)
{
    need_tr(1);
    return tr_save();
}

/* the records are back; one that is not there any more gives way to the
   next one, or else the last one */
static void again(void)
{
    File *f;
    for (f = files; f; f = f->next) {
        Table *t = (Table *)f->buf;
        if (f->mode != M_ISAM || t->state != S_ON)
            continue;
        if (live(t, t->cur)) {
            set_cur(t, t->cur);
            continue;
        }
        move(t, 8);
        if (t->state == S_EOF)
            move(t, 4);
    }
}

#pragma aux (bcproc) B_SROL "B$SROL"
void __far B_SROL(int n)
{
    need_tr(1);
    if (!tr_back(n ? n : tr_saves))
        rt_error(E_FUNC);
    again();
}

#pragma aux (bcproc) B_SRLA "B$SRLA"
void __far B_SRLA(void)
{
    need_tr(1);
    tr_back(0);
    again();
}
