/*
 * BASIC-16 runtime: ISAM's databases: files of 2 KB pages with buffers in
 * DOS memory. In a transaction, a page is copied to a temporary file before
 * its first change after each savepoint; going back puts the copies in
 * place again, the last one first.
 */
#include "isam.h"

typedef struct Buf {
    ushort no;
    uchar db;                       /* 0xFF: free */
    uchar dirty;
    uchar saved;                    /* already in the journal */
    ushort used;                    /* when */
} Buf;
#define MAXBUF 32
#define MINBUF 8
static Buf bufs[MAXBUF];
static uchar nbuf;
static ushort bufseg, now;
Db dbs[MAXDB];

uchar tr_on;
int tr_saves;
static ushort jh;                   /* the journal: DOS handle */
static char *jname;
static long jn;                     /* its records */
typedef struct JHead {
    ushort db, no;                  /* db 0xFF: savepoint no */
} JHead;
#define JSIZE (sizeof(JHead) + PSIZE)

static const char sign[8] = { 'B', '1', '6', 'I', 'S', 'A', 'M', 1 };

void copy(void __far *d, const void __far *s, ushort n)
{
    far_copy((ushort)((unsigned long)d >> 16), (ushort)d,
             (ushort)((unsigned long)s >> 16), (ushort)s, n);
}

static uchar __far *buf_mem(const Buf *b)
{
    return MK_FP(bufseg + (ushort)(b - bufs) * (PSIZE / 16), 0);
}

static void buf_flush(Buf *b)
{
    if (b->db != 0xFF && b->dirty) {
        raw_seek(dbs[b->db].h, (long)b->no * PSIZE, 0);
        raw_write(dbs[b->db].h, buf_mem(b), PSIZE);
        b->dirty = 0;
    }
}

static void journal(ushort db, ushort no, const void __far *data)
{
    JHead h;
    h.db = db;
    h.no = no;
    raw_seek(jh, jn * JSIZE, 0);
    raw_write(jh, &h, sizeof h);
    raw_write(jh, data, PSIZE);
    ++jn;
}

static Buf *get(uchar db, ushort no)
{
    Buf *b, *old = bufs;
    if (!++now) {
        for (b = bufs; b < bufs + nbuf; ++b)
            b->used = 0;
        now = 1;
    }
    for (b = bufs; b < bufs + nbuf; ++b) {
        if (b->no == no && b->db == db) {
            b->used = now;
            return b;
        }
        if (b->db == 0xFF ? old->db != 0xFF
                          : old->db != 0xFF && b->used < old->used)
            old = b;
    }
    buf_flush(old);
    old->db = 0xFF;                 /* (if the read fails) */
    raw_seek(dbs[db].h, (long)no * PSIZE, 0);
    if (raw_read(dbs[db].h, buf_mem(old), PSIZE) != PSIZE)
        rt_error(88);               /* Database needs repair */
    old->db = db;
    old->no = no;
    old->dirty = old->saved = 0;
    old->used = now;
    return old;
}

uchar __far *page(uchar db, ushort no, int wr)
{
    Buf *b = get(db, no);
    if (wr) {
        if (tr_on && !b->saved) {
            journal(db, no, buf_mem(b));
            b->saved = 1;
        }
        b->dirty = 1;
    }
    return buf_mem(b);
}

ushort page_new(uchar db)
{
    ushort no = W(page(db, 0, 0), H_FREE);
    uchar __far *p;
    if (no) {
        ushort next = W(page(db, no, 0), 0);
        W(page(db, 0, 1), H_FREE) = next;
    } else {
        no = W(page(db, 0, 0), H_PAGES);
        if (no == 0xFFFF)
            rt_error(61);
        raw_seek(dbs[db].h, (long)no * PSIZE, 0);
        raw_write(dbs[db].h, buf_mem(get(db, 0)), PSIZE);
        W(page(db, 0, 1), H_PAGES) = no + 1;
    }
    p = page(db, no, 1);
    far_set((ushort)((unsigned long)p >> 16), (ushort)p, 0, PSIZE);
    return no;
}

void page_free(uchar db, ushort no)
{
    ushort next = W(page(db, 0, 0), H_FREE);
    W(page(db, no, 1), 0) = next;
    W(page(db, 0, 1), H_FREE) = no;
}

void db_flush(void)
{
    Buf *b;
    int i;
    for (b = bufs; b < bufs + nbuf; ++b)
        buf_flush(b);
    for (i = 0; i < MAXDB; ++i)
        if (dbs[i].h) {
            Regs r;
            r.ax = 0x6800;          /* the directory entry too */
            r.bx = dbs[i].h;
            dos_call(&r);
        }
}

/* ------------------------------------------------------------------ */

int db_open(const char *path, int create)
{
    ushort name[2], h;
    int i, e, fresh = 0, slot = -1;
    File *f;
    uchar __far *p;
    full_name(path, name);
    for (i = 0; i < MAXDB; ++i) {
        if (!dbs[i].h)
            slot = i;
        else if (dbs[i].name[0] == name[0] && dbs[i].name[1] == name[1])
            return i;
    }
    for (f = files; f; f = f->next)
        if (f->kind == K_DISK && f->name == name[0] && f->name2 == name[1])
            return -55;
    if (slot < 0)
        return -67;                 /* Too many files */
    if (!bufseg) {
        for (nbuf = MAXBUF; nbuf >= MINBUF; nbuf -= 4) {
            bufseg = dos_alloc(nbuf * (PSIZE / 16));
            if (bufseg)
                break;
        }
        if (!bufseg)
            return -89;             /* Insufficient ISAM buffers */
        for (i = 0; i < nbuf; ++i)
            bufs[i].db = 0xFF;
    }
    e = dos_open(path, 2, &h);
    if (e == 2 && create) {
        e = dos_create(path, &h);
        fresh = 1;
    }
    if (e) {
        db_close(0xFF);
        return -dos_err(e);
    }
    dbs[slot].h = h;
    dbs[slot].name[0] = name[0];
    dbs[slot].name[1] = name[1];
    dbs[slot].tables = 0;
    if (fresh) {
        p = buf_mem(bufs);
        buf_flush(bufs);
        bufs[0].db = 0xFF;
        far_set((ushort)((unsigned long)p >> 16), (ushort)p, 0, PSIZE);
        copy(p, sign, sizeof sign);
        W(p, H_PAGES) = 1;
        raw_write(h, p, PSIZE);
    } else {
        char s[sizeof sign];
        e = raw_read(h, s, sizeof s) != sizeof s;
        for (i = 0; i < sizeof s; ++i)
            if (s[i] != sign[i])
                e = 1;
        if (e || (raw_seek(h, 0, 2) & (PSIZE - 1))) {
            db_close((uchar)slot);
            return -54;             /* not one of our databases */
        }
    }
    return slot;
}

void db_close(uchar db)
{
    int i;
    if (db != 0xFF) {
        if (dbs[db].tables || !dbs[db].h)
            return;
        for (i = 0; i < nbuf; ++i)
            if (bufs[i].db == db) {
                buf_flush(&bufs[i]);
                bufs[i].db = 0xFF;
            }
        dos_close(dbs[db].h);
        dbs[db].h = 0;
    }
    for (i = 0; i < MAXDB; ++i)
        if (dbs[i].h)
            return;
    /* the last one: the memory and the journal go too */
    if (bufseg) {
        dos_free(bufseg);
        bufseg = 0;
    }
    if (jh) {
        Regs r;
        dos_close(jh);
        jh = 0;
        r.ax = 0x4100;
        r.dx = (ushort)jname;
        dos_call(&r);
        near_free(jname);
        jname = 0;
    }
}

/* ------------------------------------------------------------------ */
/* Transactions */

static void not_saved(void)
{
    int i;
    for (i = 0; i < nbuf; ++i)
        bufs[i].saved = 0;
}

void tr_begin(void)
{
    if (!jh) {
        /* a temporary file in the current directory */
        Regs r;
        int e;
        jname = (char *)near_alloc(84);
        if (!jname)
            rt_error(E_MEMORY);
        r.ax = 0x1900;
        dos_call(&r);
        jname[0] = (char)('A' + (r.ax & 0xFF));
        jname[1] = ':';
        jname[2] = '\\';
        r.ax = 0x4700;
        r.dx = 0;
        r.si = (ushort)(jname + 3);
        dos_call(&r);
        r.ax = 0x5A00;
        r.cx = 0;
        r.dx = (ushort)jname;
        e = dos_call(&r);
        if (e) {
            near_free(jname);
            jname = 0;
            rt_error(dos_err(e));
        }
        jh = r.ax;
    }
    jn = 0;
    tr_saves = 0;
    not_saved();
    tr_on = 1;
}

void tr_commit(void)
{
    if (tr_on) {
        tr_on = 0;
        db_flush();
    }
}

int tr_save(void)
{
    journal(0xFF, ++tr_saves, buf_mem(bufs));
    not_saved();
    return tr_saves;
}

int tr_back(int n)
{
    if (n < 0 || n > tr_saves)
        return 0;
    while (jn) {
        JHead h;
        raw_seek(jh, (jn - 1) * JSIZE, 0);
        raw_read(jh, &h, sizeof h);
        --jn;
        if (h.db == 0xFF) {
            if (h.no == n)
                break;
        } else {
            Buf *b = get((uchar)h.db, h.no);
            raw_seek(jh, jn * JSIZE + sizeof h, 0);
            raw_read(jh, buf_mem(b), PSIZE);
            b->dirty = 1;
        }
    }
    tr_saves = n ? n - 1 : 0;
    not_saved();
    return 1;
}
