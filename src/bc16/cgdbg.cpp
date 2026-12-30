/*
 * BASIC-16 - code generation (see codegen.h): debugging information (/ZI),
 * in the records of common/dbginfo.h. It does not change the code.
 *
 * A statement is recorded where a debugger may stop: before its code, but
 * after the prologue for SUB, FUNCTION and DEF FN, after the jump over the
 * other branches for ELSEIF, CASE and CATCH, and where EXIT SUB goes for
 * END SUB. ELSE, END IF, TRY... are not places to stop at.
 */
#include "codegen.h"
#include "../common/dbginfo.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

struct CodeGen::Debug {
    enum { ENTRY = 5, MAX_ENTRIES = 48, BUF = 1000 };
    struct File {
        File *next;
        unsigned number;
        char name[1];
    };
    File *files;
    File *file;                     /* of the lines collected */
    unsigned nfiles;
    unsigned nlines;
    unsigned lastPc;
    unsigned char lines[MAX_ENTRIES * ENTRY];
    unsigned len;                   /* of buf */
    unsigned rec;                   /* the record being written */
    unsigned char buf[BUF];
};

void CodeGen::dbgByte(unsigned v)
{
    if (dbg_->len - dbg_->rec < 2 + 255)
        dbg_->buf[dbg_->len++] = (unsigned char)v;
}

void CodeGen::dbgWord(unsigned v)
{
    dbgByte(v & 0xFF);
    dbgByte((v >> 8) & 0xFF);
}

void CodeGen::dbgText(const char *s)
{
    while (*s)
        dbgByte((unsigned char)*s++);
}

void CodeGen::dbgType(TypeRef t)
{
    dbgByte(t.base);
    dbgWord(t.arg);
}

void CodeGen::dbgBegin(int tag)
{
    if (dbg_->len + 2 + 255 > Debug::BUF)
        dbgFlush();
    dbg_->rec = dbg_->len;
    dbg_->len += 2;
    dbg_->buf[dbg_->rec + 1] = (unsigned char)tag;
}

void CodeGen::dbgAt(int tag, unsigned seg, unsigned off)
{
    dbgBegin(tag);
    dbgWord(seg);
    dbgWord(off);
}

void CodeGen::dbgEnd()
{
    dbg_->buf[dbg_->rec] = (unsigned char)(dbg_->len - dbg_->rec - 2);
}

void CodeGen::dbgFlush()
{
    if (dbg_->len)
        w_->comment(DBG_COMENT, dbg_->buf, dbg_->len, 0x40);
    dbg_->len = 0;
}

void CodeGen::dbgStart(const char *module)
{
    if (!opt_.info)
        return;
    dbg_ = (Debug *)malloc(sizeof(Debug));
    if (!dbg_) {
        diag_.report(0, 0, D_OUT_OF_MEMORY);
        ok_ = false;
        return;
    }
    memset(dbg_, 0, sizeof(Debug));
    dbgAt(DBG_MODULE, SEG_CODE, 0);
    dbgByte(DBG_VERSION);
    dbgWord((errMode_ != ERR_NONE ? DMF_E : 0) |
            (errMode_ == ERR_X ? DMF_X : 0) | (opt_.debug ? DMF_D : 0) |
            (opt_.rowMajor ? DMF_ROWMAJOR : 0) |
            (opt_.hugeArr ? DMF_HUGE : 0) |
            (opt_.farStrings ? DMF_FARSTR : 0) | (opt_.mbf ? DMF_MBF : 0));
    dbgText(module);
    dbgEnd();
}

void CodeGen::dbgFree()
{
    if (!dbg_)
        return;
    while (dbg_->files) {
        Debug::File *n = dbg_->files->next;
        free(dbg_->files);
        dbg_->files = n;
    }
    free(dbg_);
    dbg_ = 0;
}

void CodeGen::dbgLines()
{
    if (!dbg_->nlines)
        return;
    dbgAt(DBG_LINES, SEG_CODE, 0);
    dbgByte(dbg_->file->number);
    for (unsigned i = 0; i < dbg_->nlines * Debug::ENTRY; ++i)
        dbgByte(dbg_->lines[i]);
    dbgEnd();
    dbg_->nlines = 0;
}

/* A statement starts at pc() */
void CodeGen::dbgStmt(const Stmt *s)
{
    if (!dbg_ || !active())
        return;
    unsigned pc = code_->pc();
    if (dbg_->nlines && dbg_->lastPc == pc)
        --dbg_->nlines;                     /* no code for the last one */
    const char *name = diag_.file() ? diag_.file() : "";
    if (!dbg_->file || strcmp(dbg_->file->name, name) != 0) {
        dbgLines();
        Debug::File *f = dbg_->files;
        while (f && strcmp(f->name, name) != 0)
            f = f->next;
        if (!f) {
            f = (Debug::File *)malloc(sizeof(Debug::File) + strlen(name));
            if (!f || dbg_->nfiles == 255) {
                free(f);
                diag_.report(0, 0, D_OUT_OF_MEMORY);
                ok_ = false;
                return;
            }
            strcpy(f->name, name);
            f->number = ++dbg_->nfiles;
            f->next = dbg_->files;
            dbg_->files = f;
            dbgBegin(DBG_FILE);
            dbgByte(f->number);
            dbgText(name);
            dbgEnd();
        }
        dbg_->file = f;
    }
    if (dbg_->nlines == Debug::MAX_ENTRIES)
        dbgLines();
    unsigned char *e = dbg_->lines + dbg_->nlines++ * Debug::ENTRY;
    e[0] = (unsigned char)(pc & 0xFF);
    e[1] = (unsigned char)(pc >> 8);
    e[2] = (unsigned char)(s->line & 0xFF);
    e[3] = (unsigned char)((s->line >> 8) & 0xFF);
    e[4] = (unsigned char)(s->col > 255 ? 0 : s->col);
    dbg_->lastPc = pc;
}

/* Before the code of s, unless it records its place itself */
void CodeGen::dbgBefore(const Stmt *s)
{
    switch (s->kind) {
    case S_LABEL: case S_CONST: case S_DEFTYPE: case S_TYPE:
    case S_TYPE_ELEM: case S_END_TYPE: case S_DECLARE: case S_META:
    case S_SHARED: case S_STATIC: case S_COMMON: case S_DATA:
    case S_SUB: case S_FUNCTION: case S_DEF_FN: case S_END_SUB:
    case S_END_FUNCTION: case S_END_DEF: case S_ELSEIF: case S_ELSE:
    case S_END_IF: case S_DO: case S_WHILE: case S_CASE:
    case S_END_SELECT: case S_CLASS: case S_TRY: case S_CATCH:
    case S_FINALLY: case S_END_TRY:
        break;
    default:
        dbgStmt(s);
        break;
    }
}

/* After it: a statement without code is not a place to stop at */
void CodeGen::dbgAfter(unsigned pc0)
{
    if (dbg_ && dbg_->nlines && dbg_->lastPc == pc0 && code_->pc() == pc0) {
        --dbg_->nlines;
        dbg_->lastPc = 0;                   /* the one before has code */
    }
}

static unsigned varFlags(const Symbol *s)
{
    return (s->flags & SYF_AS ? DVF_AS : 0) |
           (s->flags & SYF_SHARED ? DVF_SHARED : 0) |
           (s->flags & SYF_STATIC ? DVF_STATIC : 0) |
           (s->flags & SYF_PARAM ? DVF_PARAM : 0);
}

/* DBG_VAR, or DBG_ARRAY (dims >= 0), at m (0: no place) */
void CodeGen::dbgVar(const char *name, TypeRef t, unsigned flags,
                     const Mem *m, int dims)
{
    int tag = dims < 0 ? DBG_VAR : DBG_ARRAY;
    if (m && m->base == Mem::DATA)
        dbgAt(tag | DBG_ADDR, m->seg, (unsigned)m->disp);
    else
        dbgBegin(tag);
    dbgType(t);
    dbgByte(flags);
    dbgByte(!m ? DST_NONE : m->base == Mem::DATA ? DST_STATIC
               : m->base == Mem::PARAM ? DST_POINTER : DST_FRAME);
    dbgWord(m && m->base != Mem::DATA ? (unsigned)m->disp : 0);
    if (dims >= 0)
        dbgByte((unsigned)dims);
    dbgText(name);
    dbgEnd();
}

void CodeGen::dbgSymbol(Symbol *s)
{
    if (s->kind == SK_CONST && s->value) {
        const Value &v = *s->value;
        dbgBegin(DBG_CONST);
        dbgType(s->type);
        dbgText(s->name);
        dbgByte(0);
        if (v.type == TB_STRING) {
            for (int i = 0; i < v.slen; ++i)
                dbgByte((unsigned char)v.s[i]);
        } else {
            unsigned char b[8];
            if (v.type == TB_SINGLE || v.type == TB_DOUBLE)
                memcpy(b, &v.d, 8);
            else
                memcpy(b, &v.i, 8);
            for (int i = 0; i < 8; ++i)
                dbgByte(b[i]);
        }
        dbgEnd();
        return;
    }
    if (s->kind != SK_VAR && s->kind != SK_ARRAY)
        return;
    if (s->flags & SYF_ALIAS) {
        dbgBegin(DBG_SHARED);
        dbgType(s->target ? s->target->type : s->type);
        dbgByte(s->kind == SK_ARRAY);
        dbgText(s->name);
        dbgEnd();
        return;
    }
    unsigned flags = varFlags(s);
    if ((s->flags & SYF_PARAM) && proc_ && s->number < proc_->count &&
        (proc_->params[s->number].flags & DF_BYVAL))
        flags |= DVF_BYVAL;
    if (s->kind == SK_VAR) {
        if ((s->flags & SYF_PARAM) ? !proc_ && !fn_
                                   : !(s->flags & SYF_ALLOC)) {
            dbgVar(s->name, s->type, flags, 0, -1);
            return;
        }
        Expr e;
        memset(&e, 0, sizeof e);
        e.kind = E_VAR;
        e.sym = s;
        Mem m;
        if (varMem(&e, m))
            dbgVar(s->name, s->type, flags, &m, -1);
        return;
    }
    ArrInfo *a = arrays_;
    while (a && (a->sym != s || a->at))
        a = a->next;
    if (!a && (s->flags & SYF_PARAM) && proc_ && s->number < proc_->count) {
        Mem m;
        m.base = Mem::PARAM;
        m.seg = 0;
        m.disp = (int)paramOffset(proc_, s->number);
        m.off = 0;
        dbgVar(s->name, s->type, flags, &m, s->dims);
    } else if (!a || (a->isStatic && !a->placed)) {
        dbgVar(s->name, s->type, flags, 0, s->dims);
    } else if (!a->isStatic) {
        dbgVar(s->name, s->type, flags, &a->desc, a->dims);
    } else {
        dbgAt(DBG_STATICARRAY, a->seg, a->data);
        dbgType(s->type);
        dbgByte(flags);
        dbgByte(a->dims);
        for (int i = 0; i < a->dims && i < 50; ++i) {
            dbgWord((unsigned)a->lb[i] & 0xFFFFu);
            dbgWord(a->cnt[i]);
        }
        dbgText(s->name);
        dbgEnd();
    }
}

void CodeGen::dbgSymbols(const SymTable &t)
{
    for (int i = 0; i < SymTable::BUCKETS && active(); ++i)
        for (Symbol *s = t.bucket(i); s; s = s->next)
            dbgSymbol(s);
}

/* The procedure or DEF FN that ends: its code from start to pc(), its
   variables (called before they are forgotten) */
void CodeGen::dbgProc(const Symbol *p, unsigned start, const Mem *result)
{
    if (!dbg_ || !active())
        return;
    dbgAt(DBG_PROC, SEG_CODE, start);
    dbgWord(code_->pc() - start);
    dbgByte(p->kind == SK_SUB ? DPK_SUB
            : p->kind == SK_FUNCTION ? DPK_FUNCTION : DPK_DEFFN);
    dbgByte((p->flags & SYF_STATIC ? DPF_STATIC : 0) |
            (p->flags & SYF_METHOD && p->kind != SK_DEFFN ? DPF_METHOD : 0));
    dbgType(p->type);
    dbgText(p->name);
    dbgEnd();
    if (result) {
        const char *name = strrchr(p->name, '@');
        dbgVar(name ? name + 1 : p->name, p->type,
               DVF_RESULT | (p->flags & SYF_AS ? DVF_AS : 0), result, -1);
    }
    dbgSymbols(sema_.localTable());
    dbgBegin(DBG_ENDPROC);
    dbgEnd();
}

/* The class whose objects point to off in BC_CN */
void CodeGen::dbgClassAt(const Symbol *c, unsigned off)
{
    if (!dbg_)
        return;
    dbgAt(DBG_CLASSAT, SEG_CN, off);
    dbgWord(c->number);
    dbgEnd();
}

void CodeGen::dbgFinish(unsigned codeSize)
{
    if (!dbg_)
        return;
    dbgLines();
    const SymTable &g = sema_.globalTable();
    for (int i = 0; i < SymTable::BUCKETS; ++i)
        for (Symbol *s = g.bucket(i); s; s = s->next) {
            if (s->kind != SK_RECORD && s->kind != SK_CLASS)
                continue;
            bool cls = s->kind == SK_CLASS;
            dbgBegin(cls ? DBG_CLASS : DBG_TYPE);
            dbgWord(s->number);
            if (cls)
                dbgWord(s->target ? s->target->number : 0);
            dbgWord(s->size);
            dbgText(s->name);
            dbgEnd();
            for (Symbol *e = s->elems; e; e = e->next) {
                dbgBegin(cls ? DBG_FIELD : DBG_ELEM);
                dbgType(e->type);
                dbgWord(e->number);
                if (cls)
                    dbgByte(e->kind == SK_ARRAY ? e->dims : 0);
                dbgText(e->name);
                dbgEnd();
            }
        }
    dbgSymbols(g);
    dbgBegin(DBG_END);
    dbgWord(codeSize);
    dbgEnd();
    dbgFlush();
}

} // namespace b16
