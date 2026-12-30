/*
 * DBG16 - statements, files and procedures of a program (see srcmap.h).
 */
#include "srcmap.h"

#include <stdlib.h>
#include <string.h>

#include "../common/platform.h"

namespace b16 {

enum { LINE_ENTRY = 5 };                /* bytes in a DBG_LINES record */

const char *baseName(const char *path)
{
    const char *b = path;
    for (; *path; ++path)
        if (*path == '/' || *path == '\\' || *path == ':')
            b = path + 1;
    return b;
}

template <class T> static void freeList(T *&p)
{
    while (p) {
        T *n = p->next;
        free(p);
        p = n;
    }
}

void SrcMap::clear()
{
    freeList(files_);
    freeList(mods_);
    freeList(runs_);
    freeList(procs_);
}

SrcFile *SrcMap::addFile(const char *name)
{
    SrcFile **p = &files_;
    for (; *p; p = &(*p)->next)
        if (stricmp_a((*p)->name, name) == 0)
            return *p;
    *p = (SrcFile *)malloc(sizeof(SrcFile) + strlen(name));
    if (*p) {
        (*p)->next = 0;
        strcpy((*p)->name, name);
    }
    return *p;
}

bool SrcMap::load(DbgFile &f)
{
    struct Work {
        SrcFile *byNumber[256];
        DbgRecord r;
    };
    Work *w = (Work *)malloc(sizeof(Work));
    bool ok = w && load(f, w->r, w->byNumber);
    free(w);
    return ok;
}

bool SrcMap::load(DbgFile &f, DbgRecord &r, SrcFile **byNumber)
{
    Module **lastMod = &mods_;
    StmtRun **lastRun = &runs_;
    Proc **lastProc = &procs_;

    for (unsigned m = 0; m < f.modules(); ++m) {
        if (!f.module(m))
            break;
        memset(byNumber, 0, 256 * sizeof(SrcFile *));
        while (f.next(r)) {
            switch (r.tag) {
            case DBG_MODULE: {
                U16 seg = (U16)r.word(), off = (U16)r.word();
                r.byte();
                r.word();
                Module *d = (Module *)malloc(sizeof(Module) + strlen(r.rest()));
                if (!d)
                    return false;
                d->next = 0;
                d->seg = seg;
                d->off = off;
                d->size = 0;
                strcpy(d->name, r.rest());
                *lastMod = d;
                break;
            }
            case DBG_END:
                if (*lastMod)
                    (*lastMod)->size = (U16)r.word();
                break;
            case DBG_FILE: {
                unsigned n = r.byte();
                byNumber[n] = addFile(r.rest());
                if (!byNumber[n])
                    return false;
                break;
            }
            case DBG_LINES: {
                U16 seg = (U16)r.word(), start = (U16)r.word();
                SrcFile *file = byNumber[r.byte()];
                unsigned n = (r.len - r.pos) / LINE_ENTRY;
                if (!file || !n)
                    break;
                StmtRun *u = (StmtRun *)malloc(sizeof(StmtRun) +
                                               (n - 1) * sizeof(Stmt));
                if (!u)
                    return false;
                u->next = 0;
                u->file = file;
                u->seg = seg;
                u->count = (U16)n;
                u->min = 0xFFFF;
                u->max = 0;
                for (unsigned i = 0; i < n; ++i) {
                    Stmt &s = u->s[i];
                    s.off = (U16)(start + r.word());
                    s.line = (U16)r.word();
                    s.col = (U8)r.byte();
                    s.orig = BP_OPCODE;
                    if (s.off < u->min)
                        u->min = s.off;
                    if (s.off > u->max)
                        u->max = s.off;
                }
                *lastRun = u;
                lastRun = &u->next;
                break;
            }
            case DBG_PROC: {
                U16 seg = (U16)r.word(), off = (U16)r.word();
                U16 size = (U16)r.word();
                U8 kind = (U8)r.byte(), flags = (U8)r.byte();
                r.byte();
                r.word();
                Proc *q = (Proc *)malloc(sizeof(Proc) + strlen(r.rest()));
                if (!q)
                    return false;
                q->next = 0;
                q->seg = seg;
                q->off = off;
                q->size = size;
                q->kind = kind;
                q->flags = flags;
                strcpy(q->name, r.rest());
                for (char *c = q->name; *c; ++c)
                    if (*c == '@')
                        *c = '.';
                *lastProc = q;
                lastProc = &q->next;
                break;
            }
            default:
                break;
            }
        }
        if (*lastMod)
            lastMod = &(*lastMod)->next;
    }
    return true;
}

bool SrcMap::exact(U16 seg, U16 off, Place &p) const
{
    for (StmtRun *u = runs_; u; u = u->next) {
        if (u->seg != seg || off < u->min || off > u->max)
            continue;
        for (unsigned i = 0; i < u->count; ++i)
            if (u->s[i].off == off) {
                p.run = u;
                p.i = i;
                return true;
            }
    }
    return false;
}

bool SrcMap::at(U16 seg, U16 off, bool after, Place &p) const
{
    p.run = 0;
    if (after) {
        if (!off)
            return false;
        --off;
    }
    const Module *m = moduleAt(seg, off);
    if (!m)
        return false;
    for (StmtRun *u = runs_; u; u = u->next) {
        if (u->seg != seg || off < u->min || u->min < m->off ||
            (p.run && u->max < p.stmt().off))
            continue;
        for (unsigned i = 0; i < u->count; ++i)
            if (u->s[i].off <= off &&
                (!p.run || u->s[i].off > p.stmt().off)) {
                p.run = u;
                p.i = i;
            }
    }
    return p.run != 0;
}

bool SrcMap::line(const SrcFile *f, unsigned line, unsigned col,
                  Place &p) const
{
    p.run = 0;
    for (StmtRun *u = runs_; u; u = u->next) {
        if (u->file != f)
            continue;
        for (unsigned i = 0; i < u->count; ++i) {
            const Stmt &s = u->s[i];
            unsigned c = s.col ? s.col : 256;
            if (s.line < line || (s.line == line && c < col))
                continue;
            if (p.run) {
                const Stmt &b = p.stmt();
                unsigned bc = b.col ? b.col : 256;
                if (s.line > b.line || (s.line == b.line && c >= bc))
                    continue;
            }
            p.run = u;
            p.i = i;
        }
    }
    return p.run != 0;
}

bool SrcMap::notFirst(const Place &p) const
{
    Place q;
    return line(p.run->file, p.stmt().line, 0, q) &&
           q.stmt().line == p.stmt().line && q.stmt().col != p.stmt().col;
}

bool SrcMap::first(const Proc *q, Place &p) const
{
    p.run = 0;
    for (StmtRun *u = runs_; u; u = u->next) {
        if (u->seg != q->seg)
            continue;
        for (unsigned i = 0; i < u->count; ++i) {
            U16 off = u->s[i].off;
            if (off >= q->off && off - q->off < q->size &&
                (!p.run || off < p.stmt().off)) {
                p.run = u;
                p.i = i;
            }
        }
    }
    return p.run != 0;
}

bool SrcMap::last(const Proc *q, Place &p) const
{
    return at(q->seg, (U16)(q->off + q->size - 1), false, p) &&
           p.stmt().off >= q->off;
}

const SrcFile *SrcMap::file(const char *name) const
{
    const char *n = baseName(name);
    const SrcFile *f;
    for (f = files_; f; f = f->next)
        if (stricmp_a(baseName(f->name), n) == 0)
            return f;
    size_t len = strlen(n);
    if (!len || strchr(n, '.'))
        return 0;
    for (f = files_; f; f = f->next) {
        const char *b = baseName(f->name);
        const char *dot = strrchr(b, '.');
        if (!dot || (size_t)(dot - b) != len)
            continue;
        char stem[80];
        if (len >= sizeof stem)
            continue;
        memcpy(stem, b, len);
        stem[len] = '\0';
        if (stricmp_a(stem, n) == 0)
            return f;
    }
    return 0;
}

const Proc *SrcMap::proc(const char *name) const
{
    char n[90];
    size_t len = strlen(name);
    if (len && strchr("%&!#@$", name[len - 1]))
        --len;
    if (!len || len >= sizeof n)
        return 0;
    memcpy(n, name, len);
    n[len] = '\0';
    const Proc *q;
    for (q = procs_; q; q = q->next)
        if (stricmp_a(q->name, n) == 0)
            return q;
    /* the last part of a method's name, if it is the only one */
    const Proc *found = 0;
    for (q = procs_; q; q = q->next) {
        const char *dot = strrchr(q->name, '.');
        if (dot && stricmp_a(dot + 1, n) == 0) {
            if (found)
                return 0;
            found = q;
        }
    }
    return found;
}

const Proc *SrcMap::procAt(U16 seg, U16 off) const
{
    const Proc *best = 0;
    for (const Proc *q = procs_; q; q = q->next)
        if (q->seg == seg && off >= q->off && off - q->off < q->size &&
            (!best || q->size < best->size))
            best = q;
    return best;
}

const Module *SrcMap::moduleAt(U16 seg, U16 off) const
{
    for (const Module *m = mods_; m; m = m->next)
        if (m->seg == seg && off >= m->off && off - m->off < m->size)
            return m;
    return 0;
}

unsigned SrcMap::number(const Module *m) const
{
    unsigned n = 0;
    for (const Module *k = mods_; k && k != m; k = k->next)
        ++n;
    return n;
}

} // namespace b16
