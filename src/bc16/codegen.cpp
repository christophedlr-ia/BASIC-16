/*
 * BASIC-16 - code generation (see codegen.h).
 *
 * The instruction sequences and runtime entry points are those of BC 7.1
 * (/O), as observed in the objects it writes (wiki: "Code Generation").
 */
#include "codegen.h"

#include <stdlib.h>
#include <math.h>
#include <string.h>

#include "../common/version.h"

namespace b16 {


CodeGen::CodeGen(Diag &diag, Sema &sema, OmfOut &out)
    : diag_(diag), sema_(sema), w_(new OmfWriter(out)), code_(0), ok_(true),
      dataSize_(DATA_RESERVED), cnSize_(0), empty_(-1), externs_(0),
      nexterns_(0), nblocks_(0), fns_(0), aliases_(0), proc_(0),
      procStatic_(false), frame_(0), frameSite_(0), procExit_(0),
      procAfter_(0), paramBytes_(0), nfree_(0), nerase_(0), nobj_(0),
      nslots_(0), procSlot_(0), tries_(0), procs_(0), usesTry_(false),
      procStart_(0), headerFlags_(0), condValue_(false), keepBase_(false), fn_(0),
      fnExit_(0), fnAfter_(0), arrays_(0), optionBase_(0), dsSize_(0),
      commonSize_(0), blocks2_(0), lnVars_(0), lnDgroup_(0), fdepth_(0),
      fpDirty_(false), fidrqq_(false), nhoist_(0), errMode_(ERR_NONE),
      evMode_(EV_NONE), evCheck_(0), codeStart_(0), evPending_(false),
      evOff_(false), checkedLine_(-1),
      curLine_(0), entries_(0), lastEntries_(0), dbg_(0), fnStart_(0)
{
    memset(&opt_, 0, sizeof opt_);
    opt_.comBuffer = 0xFFFF;
    memset(&result_, 0, sizeof result_);
    memset(&callResult_, 0, sizeof callResult_);
    code_ = new CodeBuf(*w_, SEG_CODE, GRP_DGROUP);
    for (int i = 0; i < LABEL_BUCKETS; ++i)
        labels_[i] = 0;
}

CodeGen::~CodeGen()
{
    for (int k = 0; k < 2; ++k)
        for (Range *r = k ? tries_ : procs_, *n; r; r = n) {
            n = r->next;
            free(r);
        }
    while (entries_) {
        EntryBlock *n = entries_->next;
        free(entries_);
        entries_ = n;
    }
    while (arrays_) {
        ArrInfo *n = arrays_->next;
        free(arrays_);
        arrays_ = n;
    }
    while (blocks2_) {
        CommonBlock *n = blocks2_->next;
        free(blocks2_);
        blocks2_ = n;
    }
    while (fns_) {
        FnInfo *n = fns_->next;
        free(fns_);
        fns_ = n;
    }
    while (aliases_) {
        Alias *n = aliases_->next;
        free(aliases_);
        aliases_ = n;
    }
    while (externs_) {
        Extern *n = externs_->next;
        free(externs_);
        externs_ = n;
    }
    for (int i = 0; i < LABEL_BUCKETS; ++i) {
        while (labels_[i]) {
            BasicLabel *n = labels_[i]->next;
            free(labels_[i]);
            labels_[i] = n;
        }
    }
    dbgFree();
    delete code_;
    delete w_;
}

bool CodeGen::active() const
{
    return ok_ && diag_.severeCount() == 0;
}

void CodeGen::unsupported(int line, int col, const char *what)
{
    if (ok_ && diag_.severeCount() == 0)
        diag_.report(line, col, D_CG_UNSUPPORTED, what);
    ok_ = false;
}

void CodeGen::unsupported(const Expr *e, const char *what)
{
    unsupported(e->line, e->col, what);
}

/* A state the parser and the analysis should have excluded. */
void CodeGen::internal(int line, int col)
{
    unsupported(line, col, "internal error");
}

/* ---------------------------------------------------------------- */
/* Module layout                                                      */
/* ---------------------------------------------------------------- */

void CodeGen::begin(const char *source)
{
    /* File name without directory: THEADR; without extension: module. */
    const char *base = source;
    for (const char *p = source; *p; ++p)
        if (*p == '/' || *p == '\\' || *p == ':')
            base = p + 1;
    char theadr[80];
    char module[72];
    int n = 0, m = 0;
    for (const char *p = base; *p && n < 79; ++p) {
        char c = *p;
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        theadr[n++] = c;
        if (c == '.')
            m = -1;
        else if (m >= 0 && m < 64)
            module[m++] = c;
    }
    theadr[n] = '\0';
    if (m < 0) {
        m = 0;
        while (theadr[m] && theadr[m] != '.' && m < 64) {
            module[m] = theadr[m];
            ++m;
        }
    }
    module[m] = '\0';
    char codeName[72 + 6];
    strcpy(codeName, module);
    strcat(codeName, "_CODE");

    w_->header(theadr);
    w_->translator("BASIC-16 Compiler " B16_VERSION);
    w_->defaultLibrary(opt_.farStrings ? "bcl71efr" : "bcl71enr");

    unsigned none = w_->name("");
    unsigned cCode = w_->name("BC_CODE");
    unsigned cBlank = w_->name("BLANK");
    unsigned cVars = w_->name("BC_VARS");
    unsigned cSegs = w_->name("BC_SEGS");
    unsigned cData = w_->name("BC_DATA");
    unsigned nBrData = w_->name("BR_DATA");
    unsigned nBrSkys = w_->name("BR_SKYS");
    unsigned nCommon = w_->name("COMMON");
    unsigned nNmalloc = w_->name("NMALLOC");
    unsigned nEnmalloc = w_->name("ENMALLOC");
    unsigned nFt = w_->name("BC_FT");
    unsigned nCn = w_->name("BC_CN");
    unsigned nDs = w_->name("BC_DS");
    unsigned nSab = w_->name("BC_SAB");
    unsigned nSa = w_->name("BC_SA");
    unsigned nDgroup = w_->name("DGROUP");
    unsigned nCode = w_->name(codeName);
    (void)none;

    w_->segment(nCode, cCode, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    w_->segment(nBrData, cBlank, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    w_->segment(nBrSkys, cBlank, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    w_->segment(nCommon, cBlank, OMF_ALIGN_PARA, OMF_COMB_COMMON);
    w_->segment(cData, cData, OMF_ALIGN_WORD, OMF_COMB_PUBLIC);
    w_->segment(nNmalloc, cVars, OMF_ALIGN_WORD, OMF_COMB_COMMON);
    w_->segment(nEnmalloc, cVars, OMF_ALIGN_WORD, OMF_COMB_COMMON);
    w_->segment(nFt, cSegs, OMF_ALIGN_WORD, OMF_COMB_PUBLIC);
    w_->segment(nCn, cSegs, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    w_->segment(nDs, cSegs, OMF_ALIGN_PARA, OMF_COMB_PUBLIC);
    w_->segment(nSab, cSegs, OMF_ALIGN_WORD, OMF_COMB_PUBLIC);
    w_->segment(nSa, cSegs, OMF_ALIGN_WORD, OMF_COMB_PUBLIC);
    unsigned members[SEG_SA - SEG_BR_DATA + 1];
    for (int i = SEG_BR_DATA; i <= SEG_SA; ++i)
        members[i - SEG_BR_DATA] = (unsigned)i;
    w_->group(nDgroup, members, SEG_SA - SEG_BR_DATA + 1);
    lnVars_ = cVars;
    lnDgroup_ = nDgroup;

    /* Runtime pieces every BC module refers to */
    ext("$AC");
    ext("$DAC");
    ext("b$seg");
    ext("b$EVTFLG");
    ext("B$mpsbps");

    /* BC_SA: far pointer to the module header */
    static const unsigned char zero4[4] = { 0, 0, 0, 0 };
    OmfFixup f;
    f.loc = OMF_LOC_POINTER;
    f.selfRelative = false;
    f.frameMethod = OMF_M_TARGET;
    f.frameIndex = 0;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = SEG_CODE;
    f.displacement = 0;
    w_->data(SEG_SA, 0, zero4, 4, &f);

    moduleHeader(module);
    if (evMode_ != EV_NONE) {
        /* The event check, called (near) where events may be handled:
           cmp b$EVTFLG, 0 / jnz / ret, else B$EVK1 with a far return
           address */
        unsigned over = code_->newLabel();
        code_->jmp(over);
        evCheck_ = code_->newLabel();
        code_->bind(evCheck_);
        code_->ensure(16);
        code_->byte(0x83);
        code_->byte(0x3E);
        code_->extOffset(ext("b$EVTFLG"));
        code_->byte(0x00);
        code_->byte(0x75);                  /* jnz +1 */
        code_->byte(0x01);
        code_->retNear();
        code_->pop(R_AX);
        code_->pushCS();
        code_->push(R_AX);
        code_->jmpFar(ext("B$EVK1"));
        code_->bind(over);
    }
    codeStart_ = code_->pc();
    dbgStart(module);
}

/*
 * The 30h bytes at the start of the code segment, which the runtime reads:
 * "bl", the module name (8 characters), then the DGROUP offsets of BC_DS+2,
 * BC_DATA, BC_FT, COMMON and BC_CN, the size of the temporaries of the
 * module level (0: none), the ISAM and COM buffer sizes given by switches,
 * and flags.
 */
void CodeGen::moduleHeader(const char *name)
{
    code_->byte('b');
    code_->byte('l');                       /* 'm' without /O */
    int n = (int)strlen(name);
    for (int i = 0; i < 8; ++i)
        code_->byte(i < n ? (unsigned char)name[i] : ' ');
    code_->word(0);                         /* 0Ah */
    code_->dataOffset(SEG_DS, 2);           /* 0Ch */
    code_->dataOffset(SEG_DATA, 0);         /* 0Eh */
    code_->dataOffset(SEG_FT, 0);           /* 10h */
    for (int i = 0x12; i < 0x18; i += 2)
        code_->word(0);
    code_->dataOffset(SEG_COMMON, 0);       /* 18h */
    for (int i = 0x1A; i < 0x20; i += 2)
        code_->word(0);
    code_->dataOffset(SEG_CN, 0);           /* 20h */
    code_->word(0);                         /* 22h: temporaries */
    code_->word(opt_.isamBuffers);          /* 24h: /Ib */
    code_->word(opt_.isamIndexes);          /* 26h: /Ii */
    code_->word(opt_.isamEms);              /* 28h: /Ie */
    code_->word(0);
    code_->word(opt_.comBuffer);            /* 2Ch: /C */
    /* 2Eh: flags: 1h /D, 10h /S, 20h /X, 40h /E, 100h /R, 200h /Fs,
       400h /V, 800h /V or /W, 1000h /O (always: the program needs no
       run-time module), 2000h /Es, 4000h /Ah; 8000h: the ranges of TRY
       follow the statement table (see writeRanges(), not in BC) */
    unsigned flags = 0x1084;
    if (opt_.debug)
        flags |= 0x01;
    if (opt_.noPacking)
        flags |= 0x10;
    if (opt_.rowMajor)
        flags |= 0x100;
    if (opt_.farStrings)
        flags |= 0x200;
    if (opt_.shareEms)
        flags |= 0x2000;
    if (opt_.hugeArr)
        flags |= 0x4000;
    if (errMode_ != ERR_NONE)
        flags |= 0x40;
    if (errMode_ == ERR_X)
        flags |= 0x20;
    if (evMode_ != EV_NONE)
        flags |= 0x800;
    if (evMode_ == EV_V)
        flags |= 0x400;
    code_->word(flags);
    headerFlags_ = flags;
}

/* EXTDEF index of a runtime routine or external name */
unsigned CodeGen::ext(const char *name)
{
    for (Extern *e = externs_; e; e = e->next)
        if (strcmp(e->name, name) == 0)
            return e->index;
    Extern *e = (Extern *)malloc(sizeof(Extern) + strlen(name));
    if (!e) {
        ok_ = false;
        return 1;
    }
    strcpy(e->name, name);
    e->index = w_->external(name);
    e->next = externs_;
    externs_ = e;
    ++nexterns_;
    return e->index;
}

void CodeGen::callRt(const char *name)
{
    if (fpDirty_) {
        code_->fwait();
        fpDirty_ = false;
    }
    code_->callFar(ext(name));
}

/*
 * A string constant in BC_CN: its descriptor (length, offset), then its
 * text. With /Fs, the descriptor is that of a far string (the offset of a
 * handle, the offset of B$mpsbps + 2, which holds a segment); the handle,
 * an offset, the length and the text follow.
 */
unsigned CodeGen::strConst(const char *text, unsigned len)
{
    unsigned off = cnSize_;
    unsigned char d[2], n[2];
    n[0] = (unsigned char)(len & 0xFF);
    n[1] = (unsigned char)(len >> 8);
    d[0] = d[1] = 0;
    OmfFixup f;
    f.loc = OMF_LOC_OFFSET;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = GRP_DGROUP;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = SEG_CN;
    unsigned size = 4;
    if (opt_.farStrings) {
        f.displacement = (long)(off + 4);
        w_->data(SEG_CN, off, d, 2, &f);
        f.targetMethod = OMF_M_EXTERNAL;
        f.targetIndex = ext("B$mpsbps");
        f.displacement = 2;
        w_->data(SEG_CN, off + 2, d, 2, &f);
        f.targetMethod = OMF_M_SEGMENT;
        f.targetIndex = SEG_CN;
        f.displacement = (long)(off + 6);
        w_->data(SEG_CN, off + 4, d, 2, &f);
        w_->data(SEG_CN, off + 6, n, 2);
        size = 8;
    } else {
        w_->data(SEG_CN, off, n, 2);
        f.displacement = (long)(off + 4);
        w_->data(SEG_CN, off + 2, d, 2, &f);
    }
    if (len)
        w_->data(SEG_CN, off + size, text, len);
    size += len;
    if (size & 1) {
        w_->data(SEG_CN, off + size, d, 1);
        ++size;
    }
    if ((unsigned long)off + size > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = off + size;
    return off;
}

unsigned CodeGen::emptyStr()
{
    if (empty_ < 0)
        empty_ = (long)strConst("", 0);
    return (unsigned)empty_;
}

Mem CodeGen::dataMem(unsigned addr) const
{
    Mem m;
    m.base = Mem::DATA;
    m.seg = SEG_DATA;
    m.disp = (int)addr;
    m.off = 0;
    return m;
}

/* Hidden variable in BC_DATA (FOR limits, SELECT values) */
unsigned CodeGen::temp(unsigned size)
{
    unsigned a = dataSize_;
    dataSize_ += (size + 1) & ~1u;
    if (dataSize_ > 0xFF00u || dataSize_ < a) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
        dataSize_ = a;
    }
    return a;
}

Mem CodeGen::frameMem(unsigned size, bool isString)
{
    frame_ += (size + 1) & ~1u;
    if (frame_ > 0x7F00u) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    Mem m;
    m.base = Mem::BP;
    m.seg = 0;
    m.disp = -(int)(FRAME_RESERVED + frame_);
    m.off = 0;
    if (isString) {
        if (nfree_ >= MAX_FREE)
            unsupported(0, 0, "this many local strings");
        else
            free_[nfree_++] = m.disp;
    }
    return m;
}

Mem CodeGen::tempMem(unsigned size, bool isString)
{
    if (proc_ && !procStatic_)
        return frameMem(size, isString);
    return dataMem(temp(size));
}

/* Bytes a parameter of the procedure being defined takes on the stack.
   BC 7.1 ignores SEG in a SUB or FUNCTION definition: the parameter is a
   near address there (only the callers push far addresses). */
unsigned CodeGen::paramSize(const Param &p) const
{
    if (p.flags & DF_BYVAL)
        return p.type.base == TB_LONG || p.type.base == TB_SINGLE ? 4
               : p.type.base == TB_DOUBLE || p.type.base == TB_CURRENCY ? 8
               : 2;
    return 2;
}

/* The caller gives the address of the result: SINGLE, DOUBLE, CURRENCY (as
   BC) and records */
bool CodeGen::memResult(const Symbol *f) const
{
    return f->kind == SK_FUNCTION && (onFpu(kindOf(f->type)) ||
                                      f->type.base == TB_RECORD);
}

/* BP offset of parameter i of p: the last one is at [bp+6]. */
unsigned CodeGen::paramOffset(const Symbol *p, unsigned i) const
{
    /* a SINGLE... or record FUNCTION: the address of its result is at [bp+6] */
    unsigned off = memResult(p) ? 8 : 6;
    if (p->flags & SYF_METHOD)
        off += 2;                           /* ME */
    for (unsigned k = p->count; k-- > i + 1;)
        off += paramSize(p->params[k]);
    return off;
}

CodeGen::FnInfo *CodeGen::fnInfo(const Symbol *fn) const
{
    for (FnInfo *f = fns_; f; f = f->next)
        if (f->fn == fn)
            return f;
    return 0;
}

/*
 * Memory of a scalar variable (or of an element of a record variable):
 * a parameter, a local of the procedure's frame, or a variable of BC_DATA,
 * allocated when first used.
 */
bool CodeGen::varMem(const Expr *e, Mem &m)
{
    Symbol *s = e->sym;
    if (e->kind != E_VAR || !s) {
        unsupported(e, "arrays");
        return false;
    }
    if (s->kind != SK_VAR) {
        unsupported(e, s->kind == SK_FUNCTION || s->kind == SK_DEFFN
                           ? "functions" : "this kind of name");
        return false;
    }
    if (s->flags & SYF_PARAM) {
        if (fn_) {
            /* DEF FN parameters: static, one after the other */
            unsigned off = fn_->params;
            for (unsigned i = 0; i < s->number; ++i)
                off += (sema_.typeSize(fn_->fn->params[i].type) + 1) & ~1u;
            m = dataMem(off);
        } else if (proc_ && s->number < proc_->count) {
            const Param &p = proc_->params[s->number];
            m.base = (p.flags & DF_BYVAL) && (isNumeric(p.type.base) ||
                                              p.type.base == TB_OBJECT)
                         ? Mem::BP : Mem::PARAM;
            m.seg = 0;
            m.disp = (int)paramOffset(proc_, s->number);
            m.off = 0;
        } else {
            internal(e->line, e->col);
            return false;
        }
    } else {
        if (!(s->flags & SYF_ALLOC)) {
            unsigned size = sema_.typeSize(s->type);
            if (size == 0) {
                unsupported(e, typeName(s->type.base));
                return false;
            }
            if (s->type.base == TB_OBJECT && (s->flags & SYF_LOCAL) &&
                proc_ && !procStatic_)
                s->addr = (unsigned)objVar().disp;
            else if ((s->flags & SYF_LOCAL) && proc_ && !procStatic_)
                s->addr = (unsigned)frameMem(size,
                                             s->type.base == TB_STRING).disp;
            else
                s->addr = temp(size);
            s->flags |= SYF_ALLOC;
        }
        if ((s->flags & SYF_LOCAL) && proc_ && !procStatic_) {
            m.base = Mem::BP;
            m.seg = 0;
            m.disp = (int)s->addr;
            m.off = 0;
        } else {
            m = dataMem(s->addr);
            if (s->seg)
                m.seg = s->seg;             /* COMMON */
        }
    }
    if (e->flags & EF_ELEMENT)
        m = memPlus(m, (int)e->ival);
    return true;
}

unsigned CodeGen::basicLabel(const char *name)
{
    char up[48];
    upperName(up, sizeof up, name, (int)strlen(name));
    unsigned h = hashName(up) % LABEL_BUCKETS;
    for (BasicLabel *l = labels_[h]; l; l = l->next)
        if (strcmp(l->name, up) == 0)
            return l->id;
    BasicLabel *l = (BasicLabel *)malloc(sizeof(BasicLabel) + strlen(up));
    if (!l) {
        ok_ = false;
        return code_->newLabel();
    }
    strcpy(l->name, up);
    l->id = code_->newLabel();
    l->next = labels_[h];
    labels_[h] = l;
    return l->id;
}

bool CodeGen::finish()
{
    if (active()) {
        if (nblocks_ != 0)
            internal(0, 0);
        /* End of the module level: the program ends there. */
        callRt("B$CENP");
        if (stmtTable()) {
            /* The statement table, which the runtime reads to find the
               statement of an error (RESUME, RESUME NEXT) and its line
               (ERL): pairs (code offset, line number), then 0. With /X,
               one entry per statement and the last line number seen;
               with /E or /D, the line numbers only. Its offset is at 0Ah. */
            code_->patchWord(0x0A, code_->pc());
            for (EntryBlock *b = entries_; b; b = b->next)
                for (unsigned i = 0; i < b->n; ++i) {
                    code_->word(b->e[i].pc);
                    code_->word(b->e[i].line);
                }
            code_->word(0);
        }
        if (usesTry_ && (tries_ || procs_))
            writeRanges();
        code_->patchWord(0x1A, commonSize_);  /* size of blank COMMON */
        code_->flush();
        if (code_->pending() != 0)
            internal(0, 0);
        if (code_->failed()) {
            diag_.report(0, 0, D_CG_TOO_LARGE);
            ok_ = false;
        }
        /* BC_DS: the DATA statements, then the end mark */
        static const unsigned char dsEnd[3] = { 0xFF, 0xFF, 0x01 };
        w_->data(SEG_DS, dsSize_, dsEnd, 3);
        dbgFinish(code_->pc());
        w_->space(SEG_DATA, dataSize_);
        w_->space(SEG_COMMON, commonSize_);
        for (CommonBlock *b = blocks2_; b; b = b->next)
            w_->space(b->seg, b->size);
        w_->finish(false);
        if (!w_->ok()) {
            diag_.report(0, 0, D_CG_OBJECT);
            ok_ = false;
        }
    }
    return active();
}

/* ---------------------------------------------------------------- */
/* Statements                                                         */
/* ---------------------------------------------------------------- */

void CodeGen::statements(Stmt *s)
{
    for (; s; s = s->next)
        statement(s);
}

void CodeGen::statement(Stmt *s)
{
    if (!active())
        return;
    if (s->kind == S_CLASS || s->kind == S_TRY)
        usesTry_ = true;
    if (s->flags & SF_SCAN)
        return;                             /* a class: only declarations */
    if (s->kind == S_MEMBERS || s->kind == S_INHERITS)
        return;
    if (s->kind == S_END_CLASS) {
        classEnd(s);
        return;
    }
    freeFieldArrays();
    if (fdepth_ != 0) {
        /* a value left on the FPU stack by the previous statement */
        internal(s->line, s->col);
        return;
    }
    nhoist_ = 0;
    /* /V: the check after the previous statement (as BC: none after the
       last one); not after END, RETURN, GOTO and ON GOTO, nor after
       declarations, nor in EVENT OFF */
    if (s->kind != S_LABEL)
        evFlush();
    bool evAfter = false;
    if (evMode_ == EV_V) {
        switch (s->kind) {
        case S_LABEL: case S_CONST: case S_DEFTYPE: case S_TYPE:
        case S_TYPE_ELEM: case S_END_TYPE: case S_DECLARE: case S_META:
        case S_SHARED: case S_STATIC: case S_COMMON:
        case S_END: case S_RETURN: case S_GOTO: case S_ON_GOTO:
        case S_RESUME: case S_EXIT: case S_END_SUB: case S_END_FUNCTION:
        case S_END_DEF: case S_EVENT: case S_DIM:
            break;
        case S_GENERIC:
            evAfter = s->kw != KW_OPTION;
            break;
        default:
            evAfter = true;
            break;
        }
    }
    unsigned pc0 = code_->pc();
    if (dbg_)
        dbgBefore(s);
    if (errMode_ == ERR_X && s->kind != S_LABEL)
        stmtEntry(curLine_);
    if (opt_.debug)
        lineCheck(s);
    switch (s->kind) {
    case S_LABEL: {
        /* /W: a check at each label (not at the start of the program),
           after it: a jump to the label checks too */
        bool check = evMode_ == EV_W && !evOff_ && code_->pc() != codeStart_;
        code_->bind(basicLabel(s->name));
        if (stmtTable() && s->name[0] >= '0' && s->name[0] <= '9') {
            curLine_ = (unsigned)atol(s->name);
            stmtEntry(curLine_);
        }
        if (check)
            code_->call(evCheck_);
        break;
    }
    case S_ON_ERROR:
        onError(s);
        break;
    case S_RESUME:
        resume(s);
        break;
    case S_LET:
        let(s);
        break;
    case S_PRINT:
        print(s);
        break;
    case S_OPEN:
        openStmt(s);
        break;
    case S_GRAPH:
        graph(s);
        break;
    case S_GET_PUT:
        getPut(s);
        break;
    case S_ISAM:
        isamStmt(s);
        break;
    case S_LOCK:
        lockStmt(s);
        break;
    case S_MID:
        midStmt(s);
        break;
    case S_LSET:
        lsetStmt(s);
        break;
    case S_FIELD:
        /* B$FLDP(n), then B$FIEL(width, descriptor) for each variable */
        pushInt(s->a);
        callRt("B$FLDP");
        for (Expr *e = s->list; e && active(); e = e->next) {
            pushInt(e->a);
            Mem m;
            if (!lval(e->b, m))
                break;
            code_->loadAddr(R_AX, m);
            code_->push(R_AX);
            callRt("B$FIEL");
        }
        break;
    case S_NAME:
        value(s->a, K_STR);
        code_->push(R_AX);
        value(s->b, K_STR);
        code_->push(R_AX);
        callRt("B$NAME");
        break;
    case S_IF:
        ifStmt(s);
        break;
    case S_ELSEIF:
        elseIf(s, false);
        break;
    case S_ELSE:
        elseIf(s, true);
        break;
    case S_END_IF:
        endIf(s);
        break;
    case S_FOR:
        forStmt(s);
        break;
    case S_NEXT:
        nextStmt(s);
        break;
    case S_DO:
        doStmt(s);
        break;
    case S_LOOP:
        loopStmt(s);
        break;
    case S_WHILE:
        whileStmt(s);
        break;
    case S_WEND:
        wendStmt(s);
        break;
    case S_SELECT:
        selectStmt(s);
        break;
    case S_CASE:
        caseStmt(s);
        break;
    case S_END_SELECT:
        endSelect(s);
        break;
    case S_GOTO:
        if (evMode_ == EV_V && !evOff_)
            code_->call(evCheck_);
        code_->jmp(basicLabel(s->name));
        break;
    case S_EVENT:
        eventStmt(s);
        break;
    case S_GOSUB:
        if (rtGosub()) {
            /* the runtime keeps the GOSUB stack (to unwind it on errors) */
            movAxLabel(basicLabel(s->name));
            callRt("B$GOSA");
        } else {
            code_->call(basicLabel(s->name));
        }
        break;
    case S_RETURN:
        if (rtGosub()) {
            callRt(s->name ? "B$RELA" : "B$RETA");
            if (s->name)
                code_->jmp(basicLabel(s->name));
        } else if (s->name) {
            /* RETURN label: drop the return address */
            code_->pop(R_AX);
            code_->jmp(basicLabel(s->name));
        } else {
            code_->retNear();
        }
        break;
    case S_ON_GOTO:
        onGoto(s);
        break;
    case S_EXIT:
        exitStmt(s);
        break;
    case S_END:
        endStmt(s);
        break;
    case S_DIM:
        dimStmt(s);
        break;
    case S_CONST:
    case S_DEFTYPE:
    case S_TYPE:
    case S_TYPE_ELEM:
    case S_END_TYPE:
        break;
    case S_DECLARE:
        declare(s);
        break;
    case S_META:
        /* $INCLUDE, $STATIC; $DYNAMIC only matters for arrays */
        break;
    case S_GENERIC:
        generic(s);
        break;
    case S_CALL:
        callStmt(s);
        break;
    case S_TRY:
        tryStmt(s);
        break;
    case S_CATCH:
        catchStmt(s);
        break;
    case S_FINALLY:
        finallyStmt(s);
        break;
    case S_END_TRY:
        endTry(s);
        break;
    case S_THROW:
        throwStmt(s);
        break;
    case S_METHOD:
        methodStmt(s);
        break;
    case S_SUB:
    case S_FUNCTION:
        procStmt(s);
        break;
    case S_END_SUB:
    case S_END_FUNCTION:
        endProc(s);
        break;
    case S_SHARED:
    case S_STATIC:
        break;
    case S_DEF_FN:
        defFn(s);
        break;
    case S_END_DEF:
        endDef(s);
        break;
    case S_INPUT:
        if (s->kw == KW_LINE)
            lineInput(s);
        else
            inputStmt(s);
        break;
    case S_DATA:
        dataStmt(s);
        break;
    case S_READ:
        readStmt(s);
        break;
    case S_RESTORE:
        restoreStmt(s);
        break;
    case S_COMMON:
        commonStmt(s);
        break;
    default:
        unsupported(s->line, s->col, "this statement");
        break;
    }
    dropSlots();
    dbgAfter(pc0);
    /* a DIM that allocates (dynamic arrays) is a statement too */
    if (s->kind == S_DIM && evMode_ == EV_V && code_->pc() != pc0)
        evAfter = true;
    if (evAfter && active())
        evMark();
}

/* /D: B$LINA (Ctrl+Break is checked) before the first statement of each
   line, but not before declarations */
void CodeGen::lineCheck(const Stmt *s)
{
    switch (s->kind) {
    case S_LABEL: case S_CONST: case S_DEFTYPE: case S_TYPE:
    case S_TYPE_ELEM: case S_END_TYPE: case S_DECLARE: case S_META:
    case S_SHARED: case S_STATIC: case S_COMMON: case S_DATA:
    case S_SUB: case S_FUNCTION: case S_DEF_FN:
        return;
    default:
        break;
    }
    if (s->line != checkedLine_)
        callRt("B$LINA");
    checkedLine_ = s->line;
}

/* target = value */
void CodeGen::let(Stmt *s)
{
    if (s->a->kind == E_BUILTIN) {
        /* ERR = n: B$ERRS(n); DATE$ = d$: B$SDAT; TIME$ = t$: B$STIM */
        if (s->a->kw == KW_ERR) {
            pushInt(s->b);
            callRt("B$ERRS");
        } else {
            pushStr(s->b);
            callRt(s->a->kw == KW_DATE_S ? "B$SDAT" : "B$STIM");
        }
        return;
    }
    if (s->a->type.base == TB_RECORD) {
        /* a whole record: B$ASSN(far source, size, far target, size) */
        unsigned size = sema_.typeSize(s->a->type);
        if (!size || !pushFar(s->b))
            return;
        code_->movRegImm(R_AX, size);
        code_->push(R_AX);
        if (!pushFar(s->a))
            return;
        code_->movRegImm(R_AX, size);
        code_->push(R_AX);
        callRt("B$ASSN");
        return;
    }
    if (s->a->kind == E_METHOD) {
        methodCall(s->a);                   /* SET of a property */
        return;
    }
    int k = kindOf(s->a->type);
    if (k == K_BAD) {
        unsupported(s->a, typeName(s->a->type.base));
        return;
    }
    if (k == K_OBJ) {
        objLet(s->a, s->b);
        return;
    }
    Symbol *t = s->a->sym;
    if (t && proc_ && t == proc_ && t->kind == SK_FUNCTION &&
        !(s->a->flags & EF_RESULT)) {
        store(s->a, k, result_, s->b);      /* F = value in FUNCTION F */
        return;
    }
    if (t && fn_ && t == fn_->fn) {
        store(s->a, k, fn_->result, s->b);  /* FNx = value in DEF FNx */
        return;
    }
    if (k == K_STR && (s->a->type.base == TB_FIXSTR || fixVar(s->b))) {
        /* B$ASSN(far source, length, far destination, length): 0 for a
           variable-length string (its descriptor) */
        pushStrRef(s->b);
        Mem m;
        if (!lval(s->a, m))
            return;
        pushFarMem(m);
        code_->movRegImm(R_AX, s->a->type.base == TB_FIXSTR ? s->a->type.arg : 0);
        code_->push(R_AX);
        callRt("B$ASSN");
        return;
    }
    if (!stable(s->a)) {
        storeVolatile(s->a, k, s->b);       /* an array element */
        return;
    }
    Mem m;
    if (!lval(s->a, m))
        return;
    store(s->a, k, m, s->b);
}

void CodeGen::store(const Expr *target, int k, const Mem &m, Expr *v)
{
    (void)target;
    long n;
    if (k == K_OBJ) {
        objStore(m, v);
        return;
    }
    Mem hi = memPlus(m, 2);
    Value c;
    if (onFpu(k)) {
        if (numConst(v, c)) {
            /* a constant: its bytes */
            unsigned short w[4];
            constWords(c, k, w);
            for (unsigned i = 0; i < kindSize(k) / 2; ++i)
                code_->movMemImm(memPlus(m, 2 * (int)i), w[i]);
            return;
        }
        value(v, k);
        fpStore(m, k);
        return;
    }
    if ((k == K_INT || k == K_LONG) && !intConst(v, n) &&
        isFloat(kindOf(v->type))) {
        /* rounded by FISTP */
        value(v, kindOf(v->type));
        fpStore(m, k);
        return;
    }
    switch (k) {
    case K_INT:
        if (intConst(v, n)) {
            code_->movMemImm(m, lo16(fistp16(n, k)));
            return;
        }
        value(v, K_INT);
        code_->movMemReg(m, R_AX);
        break;
    case K_LONG:
        if (intConst(v, n)) {
            code_->movMemImm(m, lo16(n));
            code_->movMemImm(hi, hi16(n));
            return;
        }
        value(v, K_LONG);
        code_->movMemReg(m, R_AX);
        code_->movMemReg(hi, R_DX);
        break;
    default:
        if (v->kind == E_BINARY && v->kw == KW_NONE && v->op == T_PLUS &&
            !sema_.constant(v, c) && simpleStr(v->a) && simpleStr(v->b)) {
            /* a$ = x$ + y$ with no temporary: B$SACT(a, x, y), as BC */
            code_->loadAddr(R_AX, m);
            code_->push(R_AX);
            value(v->a, K_STR);
            code_->push(R_AX);
            value(v->b, K_STR);
            code_->push(R_AX);
            callRt("B$SACT");
            break;
        }
        /* B$SASS(source, destination) */
        value(v, K_STR);
        code_->push(R_AX);
        code_->loadAddr(R_AX, m);
        code_->push(R_AX);
        callRt("B$SASS");
        break;
    }
}

/*
 * PRINT: one runtime call per item, B$Pxyy: x = S (followed by ';'),
 * C (by ','), E (end of the statement: new line); yy = I2, I4, R4, R8,
 * CY or SD (string).
 */
void CodeGen::print(Stmt *s)
{
    if (s->a) {
        /* PRINT #n: B$CHOU(n) selects the file */
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$CHOU");
    }
    if (s->kw == KW_LPRINT)
        callRt("B$LPRT");
    if (s->b) {
        /* USING: B$USNG(format), then the items, all followed by ';'
           (B$PSxx; the last one B$PExx), B$PEOS after a final separator */
        pushStr(s->b);
        callRt("B$USNG");
        Expr *item = 0;
        bool sep = false;
        for (Expr *e = s->list; e && active(); e = e->next) {
            if (e->kind == E_SEP) {
                if (item)
                    printItem(item, T_SEMICOLON);
                item = 0;
                sep = true;
                continue;
            }
            if (item)
                printItem(item, T_SEMICOLON);
            item = e;
            sep = false;
        }
        if (item)
            printItem(item, 0);
        else if (sep)
            callRt("B$PEOS");
        else
            printItem(0, 0);
        return;
    }
    if (s->kw == KW_WRITE) {
        /* WRITE: B$WRIT, then the items as with PRINT ... ; ... (the
           runtime adds the commas and quotes); WRITE alone: a new line */
        if (s->list)
            callRt("B$WRIT");
        Expr *last = 0;
        for (Expr *e = s->list; e; e = e->next)
            if (e->kind != E_SEP)
                last = e;
        for (Expr *e = s->list; e && active(); e = e->next)
            if (e->kind != E_SEP)
                printItem(e, e == last ? 0 : T_SEMICOLON);
        if (!last)
            printItem(0, 0);
        return;
    }
    Expr *item = 0;
    bool sep = false;
    for (Expr *e = s->list; e && active(); e = e->next) {
        if (e->kind == E_SEP) {
            printItem(item, e->op);
            item = 0;
            sep = true;
            continue;
        }
        if (item)
            printItem(item, T_SEMICOLON);
        item = e;
        sep = false;
    }
    /* No new line after a final separator, or after a final TAB or SPC
       (BC 7.1); then a file or the printer gets B$PEOS. */
    bool open = sep;
    if (item && item->kind == E_BUILTIN &&
        (item->kw == KW_TAB || item->kw == KW_SPC)) {
        value(item->args, K_INT);
        code_->push(R_AX);
        callRt(item->kw == KW_TAB ? "B$FTAB" : "B$FSPC");
        open = true;
    } else if (item || !sep) {
        printItem(item, 0);
    }
    if (open && (s->a || s->kw == KW_LPRINT))
        callRt("B$PEOS");
}

void CodeGen::printItem(Expr *e, int sep)
{
    char name[8] = "B$P?xx";
    name[3] = sep == T_SEMICOLON ? 'S' : sep == T_COMMA ? 'C' : 'E';
    const char *kind = "SD";
    if (!e) {
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
        code_->push(R_AX);
    } else if (e->kind == E_BUILTIN && (e->kw == KW_TAB || e->kw == KW_SPC)) {
        value(e->args, K_INT);
        code_->push(R_AX);
        callRt(e->kw == KW_TAB ? "B$FTAB" : "B$FSPC");
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
        code_->push(R_AX);
    } else {
        Value v;
        int k = kindOf(e->type);
        if (onFpu(k) && sema_.constant(e, v) &&
            (v.type == TB_SINGLE || v.type == TB_DOUBLE ||
             v.type == TB_CURRENCY)) {
            /* A constant: its bits are pushed, high word first. */
            unsigned short w[4];
            int nw;
            if (v.type == TB_SINGLE) {
                float f = (float)v.d;
                memcpy(w, &f, 4);
                nw = 2;
                kind = "R4";
            } else if (v.type == TB_DOUBLE) {
                memcpy(w, &v.d, 8);
                nw = 4;
                kind = "R8";
            } else {
                long long c = v.i;
                for (int i = 0; i < 4; ++i)
                    w[i] = (unsigned short)((c >> (16 * i)) & 0xFFFF);
                nw = 4;
                kind = "CY";
            }
            for (int i = nw - 1; i >= 0; --i) {
                code_->movRegImm(R_AX, w[i]);
                code_->push(R_AX);
            }
        } else if (k == K_INT) {
            value(e, K_INT);
            code_->push(R_AX);
            kind = "I2";
        } else if (k == K_LONG) {
            value(e, K_LONG);
            code_->push(R_DX);
            code_->push(R_AX);
            kind = "I4";
        } else if (k == K_STR) {
            value(e, K_STR);
            code_->push(R_AX);
        } else if (onFpu(k)) {
            pushValue(e, k);
            kind = k == K_SNG ? "R4" : k == K_DBL ? "R8" : "CY";
        } else {
            unsupported(e, typeName(e->type.base));
            return;
        }
    }
    name[4] = kind[0];
    name[5] = kind[1];
    callRt(name);
}

CodeGen::Block *CodeGen::push(int kind, int line, int col)
{
    if (nblocks_ >= MAX_BLOCKS) {
        unsupported(line, col, "blocks nested this deep");
        return 0;
    }
    Block *b = &blocks_[nblocks_++];
    memset(b, 0, sizeof *b);
    b->kind = (unsigned char)kind;
    return b;
}

CodeGen::Block *CodeGen::top(int kind, int line, int col)
{
    if (nblocks_ == 0 || blocks_[nblocks_ - 1].kind != kind) {
        internal(line, col);
        return 0;
    }
    return &blocks_[nblocks_ - 1];
}

void CodeGen::ifStmt(Stmt *s)
{
    if (s->flags & SF_BLOCK) {
        Block *b = push(B_IF, s->line, s->col);
        if (!b)
            return;
        b->next = code_->newLabel();
        cond(s->a, false, b->next);
        return;
    }
    /* IF c THEN label: one conditional jump */
    if (s->body && !s->body->next && s->body->kind == S_GOTO &&
        !s->elseBody) {
        cond(s->a, true, basicLabel(s->body->name));
        return;
    }
    unsigned other = code_->newLabel();
    cond(s->a, false, other);
    evMark();
    statements(s->body);
    if (s->elseBody) {
        unsigned end = code_->newLabel();
        evFlush();
        /* the jump over ELSE is a statement for RESUME NEXT */
        if (errMode_ == ERR_X)
            stmtEntry(curLine_);
        code_->jmp(end);
        code_->bind(other);
        evMark();
        statements(s->elseBody);
        code_->bind(end);
    } else {
        code_->bind(other);
    }
}

void CodeGen::elseIf(Stmt *s, bool isElse)
{
    Block *b = top(B_IF, s->line, s->col);
    if (!b)
        return;
    if (!b->exit)
        b->exit = code_->newLabel();
    code_->jmp(b->exit);
    if (b->next)
        code_->bind(b->next);
    b->next = 0;
    if (!isElse) {
        dbgStmt(s);
        b->next = code_->newLabel();
        cond(s->a, false, b->next);
    }
}

void CodeGen::endIf(Stmt *s)
{
    Block *b = top(B_IF, s->line, s->col);
    if (!b)
        return;
    if (b->next)
        code_->bind(b->next);
    if (b->exit)
        code_->bind(b->exit);
    --nblocks_;
}

/*
 * FOR v = start TO limit [STEP step], as BC does it:
 *
 *         limit, step -> hidden variables (unless constant)
 *         ax = start
 *         jmp test
 *   top:  body
 *         ax = v + step        (at NEXT)
 *   test: v = ax
 *         cmp v, limit; jle top (jge if the step is negative)
 *   exit:
 */
void CodeGen::forStmt(Stmt *s)
{
    int k = kindOf(s->a->type);
    if (k != K_INT && k != K_LONG && !onFpu(k)) {
        unsupported(s->a, typeName(s->a->type.base));
        return;
    }
    Mem var;
    if (s->a->kind == E_OBJFLD ? !lval(s->a, var) : !varMem(s->a, var))
        return;
    Block *b = push(B_FOR, s->line, s->col);
    if (!b)
        return;
    b->vk = (unsigned char)k;
    b->var = var;
    if (onFpu(k)) {
        /* Limit and step: constants in BC_CN or hidden variables; the
           start value stays in ST0 (K_CY: on the CPU stack) until the
           test, which stores it. */
        Value v;
        if (numConst(s->c, v)) {
            b->limMem = constMem(v, k);
        } else {
            b->limMem = tempMem(kindSize(k), false);
            store(0, k, b->limMem, s->c);
        }
        if (!s->d || numConst(s->d, v)) {
            if (!s->d) {
                memset(&v, 0, sizeof v);
                v.type = TB_INTEGER;
                v.i = 1;
            }
            b->stepImm = true;
            b->step = (v.type == TB_INTEGER || v.type == TB_LONG ||
                       v.type == TB_CURRENCY) ? (v.i < 0 ? -1 : 1)
                                              : (v.d < 0 ? -1 : 1);
            b->stepMem = constMem(v, k);
        } else {
            b->stepMem = tempMem(kindSize(k), false);
            store(0, k, b->stepMem, s->d);
        }
        value(s->b, k);
        b->test = code_->newLabel();
        b->top = code_->newLabel();
        b->exit = code_->newLabel();
        code_->jmp(b->test);
        if (isFloat(k))
            --fdepth_;              /* stored at the test */
        code_->bind(b->top);
        return;
    }
    unsigned size = k == K_INT ? 2 : 4;
    if (intConst(s->c, b->lim)) {
        b->limImm = true;
    } else {
        b->limMem = tempMem(size, false);
        value(s->c, k);
        code_->movMemReg(b->limMem, R_AX);
        if (k == K_LONG)
            code_->movMemReg(memPlus(b->limMem, 2), R_DX);
    }
    if (!s->d) {
        b->stepImm = true;
        b->step = 1;
    } else if (intConst(s->d, b->step)) {
        b->stepImm = true;
    } else {
        b->stepMem = tempMem(size, false);
        value(s->d, k);
        code_->movMemReg(b->stepMem, R_AX);
        if (k == K_LONG)
            code_->movMemReg(memPlus(b->stepMem, 2), R_DX);
    }
    value(s->b, k);
    b->test = code_->newLabel();
    b->top = code_->newLabel();
    b->exit = code_->newLabel();
    code_->jmp(b->test);
    code_->bind(b->top);
}

void CodeGen::nextStmt(Stmt *s)
{
    int n = 0;
    for (Expr *e = s->list; e; e = e->next)
        ++n;
    if (n == 0)
        n = 1;
    while (n-- > 0 && active()) {
        Block *b = top(B_FOR, s->line, s->col);
        if (!b)
            return;
        closeFor(*b);
        --nblocks_;
    }
}

void CodeGen::closeFor(const Block &b)
{
    if (onFpu(b.vk)) {
        closeForFp(b);
        return;
    }
    Mem vhi = memPlus(b.var, 2);
    Opnd step;
    step.kind = b.stepImm ? Opnd::IMM : Opnd::MEM;
    step.imm = b.step;
    step.mem = b.stepMem;
    /* v + step */
    code_->movRegMem(R_AX, b.var);
    if (b.vk == K_LONG)
        code_->movRegMem(R_DX, vhi);
    alu(A_ADD, step, false);
    if (b.vk == K_LONG)
        alu(A_ADC, step, true);
    into();
    code_->bind(b.test);
    code_->movMemReg(b.var, R_AX);
    if (b.vk == K_LONG)
        code_->movMemReg(vhi, R_DX);

    Opnd lim;
    lim.kind = b.limImm ? Opnd::IMM : Opnd::MEM;
    lim.imm = b.lim;
    lim.mem = b.limMem;

    /* Compares v with the limit; for K_INT, v is in AX. */
    for (int pass = 0; pass < 2; ++pass) {
        int sign;               /* 1: step >= 0, -1: step < 0 */
        unsigned negative = 0;
        if (b.stepImm) {
            if (pass == 1)
                break;
            sign = b.step >= 0 ? 1 : -1;
        } else if (pass == 0) {
            /* Sign of the step, known at run time */
            negative = code_->newLabel();
            if (b.vk == K_INT) {
                code_->aluMemImm(A_CMP, b.stepMem, 0);
            } else {
                code_->aluMemImm(A_CMP, memPlus(b.stepMem, 2), 0);
            }
            code_->jcc(CC_L, negative);
            sign = 1;
        } else {
            sign = -1;
        }
        if (b.vk == K_INT) {
            if (pass == 1)
                code_->movRegMem(R_AX, b.var);
            alu(A_CMP, lim, false);
        } else {
            code_->pushMem(vhi);
            code_->pushMem(b.var);
            if (lim.kind == Opnd::IMM) {
                code_->movRegImm(R_AX, hi16(lim.imm));
                code_->push(R_AX);
                code_->movRegImm(R_AX, lo16(lim.imm));
                code_->push(R_AX);
            } else {
                code_->pushMem(memPlus(lim.mem, 2));
                code_->pushMem(lim.mem);
            }
            callRt("B$CPI4");
        }
        code_->jcc(sign > 0 ? CC_LE : CC_GE, b.top);
        if (negative) {
            code_->jmp(b.exit);
            code_->bind(negative);
        }
    }
    code_->bind(b.exit);
}

/* NEXT of a SINGLE, DOUBLE or CURRENCY loop: as closeFor */
void CodeGen::closeForFp(const Block &b)
{
    int k = b.vk;
    fpLoad(b.var, k);
    if (k == K_CY) {
        fpLoad(b.stepMem, k);
        callRt("__aFcyadd");
    } else {
        fpu();
        code_->fpuMem(k == K_SNG ? 0 : 4, 0, b.stepMem);   /* fadd */
    }
    code_->bind(b.test);
    fpStore(b.var, k);
    Value zero;
    memset(&zero, 0, sizeof zero);
    zero.type = TB_INTEGER;
    for (int pass = 0; pass < 2; ++pass) {
        int sign;
        unsigned negative = 0;
        if (b.stepImm) {
            if (pass == 1)
                break;
            sign = (int)b.step;
        } else if (pass == 0) {
            /* sign of the step, at run time */
            negative = code_->newLabel();
            if (k == K_CY) {
                fpLoad(b.stepMem, k);
                fpConst(zero, k);
                callRt("B$CPCY");
                code_->jcc(CC_L, negative);
            } else {
                fpConst(zero, k);
                fpLoad(b.stepMem, k);
                callRt("B$FCMP");
                fdepth_ -= 2;
                code_->jcc(CC_B, negative);
            }
            sign = 1;
        } else {
            sign = -1;
        }
        if (k == K_CY) {
            fpLoad(b.var, k);
            fpLoad(b.limMem, k);
            callRt("B$CPCY");
            code_->jcc(sign > 0 ? CC_LE : CC_GE, b.top);
        } else {
            fpLoad(b.limMem, k);
            fpLoad(b.var, k);
            callRt("B$FCMP");
            fdepth_ -= 2;
            code_->jcc(sign > 0 ? CC_BE : CC_AE, b.top);
        }
        if (negative) {
            code_->jmp(b.exit);
            code_->bind(negative);
        }
    }
    code_->bind(b.exit);
}

void CodeGen::doStmt(Stmt *s)
{
    Block *b = push(B_DO, s->line, s->col);
    if (!b)
        return;
    b->top = code_->newLabel();
    b->exit = code_->newLabel();
    code_->bind(b->top);
    dbgStmt(s);
    if (s->op == KW_WHILE)
        cond(s->a, false, b->exit);
    else if (s->op == KW_UNTIL)
        cond(s->a, true, b->exit);
}

void CodeGen::loopStmt(Stmt *s)
{
    Block *b = top(B_DO, s->line, s->col);
    if (!b)
        return;
    if (s->op == KW_WHILE)
        cond(s->a, true, b->top);
    else if (s->op == KW_UNTIL)
        cond(s->a, false, b->top);
    else
        code_->jmp(b->top);
    code_->bind(b->exit);
    --nblocks_;
}

void CodeGen::whileStmt(Stmt *s)
{
    Block *b = push(B_WHILE, s->line, s->col);
    if (!b)
        return;
    b->top = code_->newLabel();
    b->exit = code_->newLabel();
    code_->bind(b->top);
    dbgStmt(s);
    cond(s->a, false, b->exit);
}

void CodeGen::wendStmt(Stmt *s)
{
    Block *b = top(B_WHILE, s->line, s->col);
    if (!b)
        return;
    code_->jmp(b->top);
    code_->bind(b->exit);
    --nblocks_;
}

/*
 * SELECT CASE v: v is copied to a hidden variable; each CASE compares it
 * with its items and jumps to its body, or on to the next CASE.
 */
void CodeGen::selectStmt(Stmt *s)
{
    int k = kindOf(s->a->type);
    if (k == K_BAD) {
        unsupported(s->a, typeName(s->a->type.base));
        return;
    }
    Block *b = push(B_SELECT, s->line, s->col);
    if (!b)
        return;
    b->vk = (unsigned char)k;
    b->var = tempMem(kindSize(k), k == K_STR);
    b->exit = code_->newLabel();
    store(s->a, k, b->var, s->a);
}

void CodeGen::caseStmt(Stmt *s)
{
    Block *b = top(B_SELECT, s->line, s->col);
    if (!b)
        return;
    if (b->caseSeen)
        code_->jmp(b->exit);
    if (b->next)
        code_->bind(b->next);
    b->next = 0;
    b->caseSeen = true;
    if (s->flags & SF_ELSE)
        return;
    dbgStmt(s);
    unsigned body = code_->newLabel();
    b->next = code_->newLabel();
    for (Expr *item = s->list; item && active(); item = item->next)
        caseTest(*b, item, body);
    code_->jmp(b->next);
    code_->bind(body);
}

static int relCond(int op, bool isUnsigned)
{
    switch (op) {
    case T_EQ: return CC_E;
    case T_NE: return CC_NE;
    case T_LT: return isUnsigned ? CC_B : CC_L;
    case T_LE: return isUnsigned ? CC_BE : CC_LE;
    case T_GT: return isUnsigned ? CC_A : CC_G;
    default:   return isUnsigned ? CC_AE : CC_GE;
    }
}

void CodeGen::caseTest(const Block &b, Expr *item, unsigned body)
{
    int k;
    if (item->kind == E_RANGE) {
        unsigned skip = code_->newLabel();
        compareSel(b, item->a, k);
        code_->jcc(relCond(T_LT, unsignedCmp(k)), skip);
        compareSel(b, item->b, k);
        code_->jcc(relCond(T_LE, unsignedCmp(k)), body);
        code_->bind(skip);
    } else if (item->kind == E_CASE_IS) {
        compareSel(b, item->a, k);
        code_->jcc(relCond(item->op, unsignedCmp(k)), body);
    } else {
        compareSel(b, item, k);
        code_->jcc(CC_E, body);
    }
}

/*
 * Flags of (selected value) compared with x; kind: how they compare. x is
 * converted to the type of the selected value, as BC 7.1 does: with
 * SELECT CASE I%, CASE 2.4 and CASE L& (65538) both match I% = 2.
 */
void CodeGen::compareSel(const Block &b, Expr *x, int &kind)
{
    Mem hi = memPlus(b.var, 2);
    int kx = kindOf(x->type);
    kind = b.vk;
    if (isFloat(b.vk)) {
        if (fdepth_ == 0)
            hoistCalls(x);
        value(x, b.vk);
        fpLoad(b.var, b.vk);
        callRt("B$FCMP");
        fdepth_ -= 2;
        return;
    }
    if (b.vk == K_CY) {
        fpLoad(b.var, K_CY);
        value(x, K_CY);
        callRt("B$CPCY");
        return;
    }
    if (b.vk == K_STR) {
        kind = K_STR;
        code_->loadAddr(R_AX, b.var);
        code_->push(R_AX);
        value(x, K_STR);
        code_->push(R_AX);
        callRt("B$SCMP");
        return;
    }
    if (kx == K_BAD) {
        unsupported(x, typeName(x->type.base));
        kind = K_INT;
        return;
    }
    if (kind == K_INT) {
        Opnd o;
        if (simple(x, K_INT, o)) {
            code_->movRegMem(R_AX, b.var);
        } else {
            value(x, K_INT);
            code_->movRegReg(R_CX, R_AX);
            code_->movRegMem(R_AX, b.var);
            o.kind = Opnd::REG;
            o.reg = R_CX;
        }
        alu(A_CMP, o, false);
        return;
    }
    code_->pushMem(hi);
    code_->pushMem(b.var);
    value(x, K_LONG);
    code_->push(R_DX);
    code_->push(R_AX);
    callRt("B$CPI4");
}

void CodeGen::endSelect(Stmt *s)
{
    Block *b = top(B_SELECT, s->line, s->col);
    if (!b)
        return;
    if (b->next)
        code_->bind(b->next);
    code_->bind(b->exit);
    --nblocks_;
}

/*
 * ON n GOTO/GOSUB l1, l2...: BX = n, then a call to the runtime followed
 * by a table: the number of labels (a byte) and their offsets (words).
 */
void CodeGen::onGoto(Stmt *s)
{
    value(s->a, K_INT);
    code_->movRegReg(R_BX, R_AX);
    callRt(s->kw == KW_GOSUB ? "B$OGSA" : "B$OGTA");
    int n = 0;
    for (Expr *e = s->list; e; e = e->next)
        ++n;
    if (n > 255) {
        unsupported(s->line, s->col, "more than 255 labels");
        return;
    }
    code_->byte((unsigned)n);
    for (Expr *e = s->list; e; e = e->next)
        code_->address(basicLabel(e->name));
}

void CodeGen::exitStmt(Stmt *s)
{
    /* the FINALLY of each TRY that is left */
    for (int i = nblocks_ - 1; i >= 0; --i) {
        Block *b = &blocks_[i];
        if ((s->kw == KW_FOR && b->kind == B_FOR) ||
            (s->kw == KW_DO && b->kind == B_DO))
            break;
        if (b->kind != B_TRY)
            continue;
        if (s->kw == KW_NONE) {
            /* EXIT TRY */
            if (b->part == 1)
                tryCall(b, "B$TRYE");
            code_->jmp(b->exit);
            return;
        }
        leaveTry(b);
    }
    if (rtGosub() &&
        (s->kw == KW_SUB || s->kw == KW_FUNCTION || s->kw == KW_DEF))
        callRt("B$EXTS");
    if (s->kw == KW_SUB || s->kw == KW_FUNCTION) {
        if (!proc_)
            internal(s->line, s->col);
        else
            code_->jmp(procExit_);
        return;
    }
    if (s->kw == KW_DEF) {
        if (!fn_)
            internal(s->line, s->col);
        else
            code_->jmp(fnExit_);
        return;
    }
    int kind = s->kw == KW_FOR ? B_FOR : B_DO;
    for (int i = nblocks_ - 1; i >= 0; --i)
        if (blocks_[i].kind == kind) {
            code_->jmp(blocks_[i].exit);
            return;
        }
    internal(s->line, s->col);
}

void CodeGen::movAxLabel(unsigned label)
{
    code_->ensure(3);
    code_->byte(0xB8);
    code_->address(label);
}

void CodeGen::stmtEntry(unsigned line)
{
    unsigned pc = code_->pc();
    EntryBlock *b = lastEntries_;
    if (b && b->n > 0 && b->e[b->n - 1].pc == pc) {
        b->e[b->n - 1].line = (unsigned short)line;   /* no code between */
        return;
    }
    if (!b || b->n == ENTRY_BLOCK) {
        EntryBlock *nb = (EntryBlock *)malloc(sizeof(EntryBlock));
        if (!nb) {
            ok_ = false;
            return;
        }
        nb->next = 0;
        nb->n = 0;
        if (b)
            b->next = nb;
        else
            entries_ = nb;
        lastEntries_ = b = nb;
    }
    b->e[b->n].pc = (unsigned short)pc;
    b->e[b->n].line = (unsigned short)line;
    ++b->n;
}

/* ON [LOCAL] ERROR GOTO label | 0, ON [LOCAL] ERROR RESUME NEXT:
   B$OEGA(far address) sets the handler of the module, B$OEGP(near
   address) the one of the procedure; FFFFh disables, FFFEh is RESUME
   NEXT. */
void CodeGen::onError(Stmt *s)
{
    if (s->kw == KW_RESUME)
        code_->movRegImm(R_AX, 0xFFFE);
    else if (strcmp(s->name, "0") == 0)
        code_->movRegImm(R_AX, 0xFFFF);
    else
        movAxLabel(basicLabel(s->name));
    if (!(s->flags & SF_LOCAL))
        code_->pushCS();
    code_->push(R_AX);
    callRt((s->flags & SF_LOCAL) ? "B$OEGP" : "B$OEGA");
}

void CodeGen::resume(Stmt *s)
{
    if (s->kw == KW_NEXT) {
        callRt("B$RESN");
    } else if (s->name) {
        movAxLabel(basicLabel(s->name));
        callRt("B$RESA");
    } else {
        callRt("B$RES0");
    }
}

void CodeGen::endStmt(Stmt *s)
{
    if (s->a) {
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$CENC");
    } else {
        callRt("B$CEND");
    }
}

/*
 * Statements with optional arguments (LOCATE, COLOR): for each argument,
 * 0 if it is omitted, else 1 and its value; then the number of words.
 */
void CodeGen::argsCall(Stmt *s, const char *routine)
{
    unsigned words = 0;
    for (Expr *a = s->list; a && active(); a = a->next) {
        if (a->kind == E_NONE) {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
            ++words;
        } else {
            code_->movRegImm(R_AX, 1);
            code_->push(R_AX);
            value(a, K_INT);
            code_->push(R_AX);
            words += 2;
        }
    }
    code_->movRegImm(R_AX, words);
    code_->push(R_AX);
    callRt(routine);
}

void CodeGen::generic(Stmt *s)
{
    switch (s->kw) {
    case KW_CLS:
        if (s->list && s->list->kind != E_NONE)
            value(s->list, K_INT);
        else
            code_->movRegImm(R_AX, 0xFFFF);
        code_->push(R_AX);
        callRt("B$SCLS");
        break;
    case KW_BEEP:
        callRt("B$BEEP");
        break;
    case KW_STOP:
        callRt("B$STOP");
        break;
    case KW_SYSTEM:
        callRt("B$CEND");
        break;
    case KW_LOCATE:
        argsCall(s, "B$LOCT");
        break;
    case KW_COLOR:
        argsCall(s, "B$COLR");
        break;
    case KW_SWAP:
        swapStmt(s);
        break;
    case KW_OPTION:
        if (!s->list || !intConst(s->list, optionBase_))
            internal(s->line, s->col);
        break;
    case KW_ERASE:
        eraseStmt(s);
        break;
    case KW_ERROR:
        value(s->list, K_INT);
        code_->push(R_AX);
        callRt("B$SERR");
        break;
    case KW_RANDOMIZE:
        if (s->list && s->list->kind != E_NONE) {
            /* B$RNZP(seed as a DOUBLE) */
            pushValue(s->list, K_DBL);
            callRt("B$RNZP");
        } else {
            callRt("B$RNZ0");               /* asks for the seed */
        }
        break;
    default:
        if (!fileStmt(s))
            unsupported(s->line, s->col, keywordText(s->kw));
        break;
    }
}

void CodeGen::swapStmt(Stmt *s)
{
    Expr *a = s->list, *b = a ? a->next : 0;
    if (!a || !b) {
        internal(s->line, s->col);
        return;
    }
    int k = kindOf(a->type);
    bool rec = a->type.base == TB_RECORD;
    if (k == K_BAD && !rec) {
        unsupported(a, typeName(a->type.base));
        return;
    }
    Mem ma, mb;
    if (rec || a->type.base == TB_FIXSTR || b->type.base == TB_FIXSTR) {
        /* B$SWPN(far a, length, far b, length): fixed-length strings and
           records (their size), as BC 7.1 */
        for (int i = 0; i < 2 && active(); ++i) {
            Expr *x = i == 0 ? a : b;
            if (!pushFar(x))
                return;
            code_->movRegImm(R_AX, rec ? sema_.typeSize(x->type) :
                                   x->type.base == TB_FIXSTR ? x->type.arg : 0);
            code_->push(R_AX);
        }
        callRt("B$SWPN");
        return;
    }
    if (k == K_STR) {
        /* the addresses: near, even for array elements */
        if (!lval(a, ma))
            return;
        code_->loadAddr(R_AX, ma);
        code_->push(R_AX);
        if (!lval(b, mb))
            return;
        code_->loadAddr(R_SI, mb);
        code_->pop(R_DI);
        callRt("B$SWSD");
        return;
    }
    int words = (int)kindSize(k) / 2;
    if (!stable(a) || !stable(b)) {
        /* elements: t = a: a = b: b = t, through the stack (the bytes,
           high word first) */
        for (int i = 0; i < 2 && active(); ++i) {
            Mem m;
            if (!lval(i == 0 ? a : b, m))
                return;
            for (int w = words - 1; w >= 0; --w)
                code_->pushMem(memPlus(m, 2 * w));
        }
        for (int i = 0; i < 2 && active(); ++i) {
            Mem m;
            if (!lval(i == 0 ? a : b, m))
                return;
            for (int w = 0; w < words; ++w) {
                code_->pop(R_AX);
                code_->movMemReg(memPlus(m, 2 * w), R_AX);
            }
        }
        return;
    }
    if (!lval(a, ma) || !lval(b, mb))
        return;
    for (int half = 0; half < words; ++half) {
        code_->movRegMem(R_AX, ma);
        code_->xchgRegMem(R_AX, mb);
        code_->movMemReg(ma, R_AX);
        ma = memPlus(ma, 2);
        mb = memPlus(mb, 2);
    }
}

/* ---------------------------------------------------------------- */
/* Expressions                                                        */
/* ---------------------------------------------------------------- */

int CodeGen::kindOf(TypeRef t) const
{
    switch (t.base) {
    case TB_INTEGER:
        return K_INT;
    case TB_LONG:
        return K_LONG;
    case TB_STRING:
    case TB_FIXSTR:                         /* as a value: B$LDFS */
        return K_STR;
    case TB_SINGLE:
        return K_SNG;
    case TB_DOUBLE:
        return K_DBL;
    case TB_CURRENCY:
        return K_CY;
    case TB_OBJECT:
        return K_OBJ;
    default:
        return K_BAD;
    }
}

/* Rounds half to even, as BASIC converts to integers. */
static long roundEven(double d)
{
    double f = d < 0 ? -d : d;
    double r = (double)(long)f;
    double frac = f - r;
    if (frac > 0.5 || (frac == 0.5 && ((long)r & 1)))
        r += 1.0;
    return d < 0 ? -(long)r : (long)r;
}

/* An integral constant (a floating-point one is rounded). */
bool CodeGen::intConst(Expr *e, long &n)
{
    Value v;
    if (!e || !sema_.constant(e, v))
        return false;
    switch (v.type) {
    case TB_INTEGER:
    case TB_LONG:
        n = (long)v.i;
        return true;
    case TB_SINGLE:
    case TB_DOUBLE:
        if (v.d > 2147483647.0 || v.d < -2147483648.0)
            return false;
        n = roundEven(v.d);
        return true;
    case TB_CURRENCY:
        n = roundEven((double)v.i / 10000.0);
        return true;
    default:
        return false;
    }
}

/* A rounded floating-point constant made an INTEGER: out of range, BC's
   FISTP gives 8000h (sema rejects integer constants out of range) */
long CodeGen::fistp16(long n, int k)
{
    return k == K_INT && (n < -32768L || n > 32767L) ? -32768L : n;
}

void CodeGen::loadImm(long n, int k)
{
    code_->movRegImm(R_AX, lo16(n));
    if (k == K_LONG)
        code_->movRegImm(R_DX, hi16(n));
}

void CodeGen::value(Expr *e, int want)
{
    if (!e) {
        internal(0, 0);
        return;
    }
    if (!active())
        return;
    long n;
    Value v;
    if (onFpu(want)) {
        if (numConst(e, v)) {
            fpConst(v, want);
            return;
        }
    } else if (want != K_STR && intConst(e, n)) {
        /* (a LONG used as an address keeps its low word) */
        if (sema_.constant(e, v) && isFloat(kindOf(e->type)))
            n = fistp16(n, want);
        loadImm(n, want);
        return;
    }
    if (want == K_STR && sema_.constant(e, v) && v.type == TB_STRING) {
        code_->movRegOffset(R_AX, SEG_CN, strConst(v.s, (unsigned)v.slen));
        return;
    }
    int k = kindOf(e->type);
    if (k == K_BAD) {
        unsupported(e, typeName(e->type.base));
        return;
    }
    if ((k == K_STR) != (want == K_STR)) {
        internal(e->line, e->col);
        return;
    }
    if ((onFpu(k) || onFpu(want)) && fdepth_ == 0)
        hoistCalls(e);
    if (isFloat(want) && (k == K_INT || k == K_LONG)) {
        /* an integer variable is loaded with FILD */
        Expr *x = e;
        while (x->kind == E_PAREN)
            x = x->a;
        Mem m;
        if (x->kind == E_VAR && !x->hoist && x->sym &&
            x->sym->kind == SK_VAR) {
            if (varMem(x, m))
                fpLoad(m, k);
            return;
        }
    }
    gen(e, k);
    if (k != want && !(isFloat(k) && isFloat(want)))
        convert(k, want);
}

/* /D: INTO, after an operation that sets the overflow flag */
void CodeGen::into()
{
    if (opt_.debug)
        code_->byte(0xCE);
}

/* mov al, 1 / add al, 7Fh / into */
void CodeGen::forceOverflow()
{
    code_->byte(0xB0);
    code_->byte(0x01);
    code_->byte(0x04);
    code_->byte(0x7F);
    code_->byte(0xCE);
}

/* AX = e, an address or a port: 0 to 65535, or -32768 to 32767 (a LONG or
   a floating-point value; /D: overflow outside 0-65535 and negative
   values whose high word is not FFFFh, as BC) */
void CodeGen::address(Expr *e)
{
    long n;
    if (intConst(e, n)) {
        loadImm(n, K_INT);
        return;
    }
    if (kindOf(e->type) == K_INT) {
        value(e, K_INT);
        return;
    }
    value(e, K_LONG);
    if (!opt_.debug)
        return;
    code_->ensure(16);
    code_->aluRegReg(A_AND, R_DX, R_DX);
    unsigned z1 = code_->jccShort(CC_E);
    code_->byte(0x42);                      /* inc dx */
    unsigned z2 = code_->jccShort(CC_E);
    forceOverflow();
    code_->land(z1);
    code_->land(z2);
}

/* Converts the value just computed from kind `from` to kind `to`. */
void CodeGen::convert(int from, int to)
{
    switch (to) {
    case K_INT:
    case K_LONG:
        if (from == K_INT) {
            if (to == K_LONG)
                code_->cwd();
        } else if (from == K_LONG) {
            /* to K_INT: the low word */
            if (opt_.debug) {
                /* overflow unless DX is the sign of AX */
                code_->ensure(16);
                code_->movRegReg(R_CX, R_DX);
                code_->cwd();
                code_->aluRegReg(A_CMP, R_DX, R_CX);
                unsigned site = code_->jccShort(CC_E);
                forceOverflow();
                code_->land(site);
            }
        } else if (isFloat(from)) {
            callRt(to == K_INT ? "B$FIS2" : "B$FIST");
            --fdepth_;
        } else {
            callRt(to == K_INT ? "B$I2CY" : "B$I4CY");
        }
        break;
    case K_SNG:
    case K_DBL:
        if (from == K_INT || from == K_LONG) {
            callRt(from == K_INT ? "B$FIL2" : "B$FILD");
            fpPush();
        } else if (from == K_CY) {
            callRt("B$FPCY");
            fpPush();
        }
        break;
    case K_CY:
        if (from == K_INT || from == K_LONG) {
            callRt(from == K_INT ? "B$CYI2" : "B$CYI4");
        } else if (isFloat(from)) {
            callRt("B$CYFP");
            --fdepth_;
        }
        break;
    default:
        break;
    }
}

/* ---------------------------------------------------------------- */
/* Floating point and currency                                        */
/* ---------------------------------------------------------------- */

/* The first FPU instruction declares FIDRQQ, as BC does: it pulls the
   floating-point emulator (or its 8087 support) out of the runtime. */
void CodeGen::fpu()
{
    if (!fidrqq_) {
        ext("FIDRQQ");
        fidrqq_ = true;
    }
    fpDirty_ = true;
}

void CodeGen::fpPush()
{
    if (++fdepth_ > FPU_DEPTH) {
        unsupported(0, 0, "floating-point expressions this complex");
        fdepth_ = 0;
    }
}

/* BX = address of m (es:bx for an element of a far array) */
void CodeGen::cyAddr(const Mem &m)
{
    if (m.base == Mem::ESBX) {
        if (m.disp) {
            Mem b = m;
            b.base = Mem::BX;
            b.seg = 0;
            code_->leaRegMem(R_BX, b);
        }
        return;
    }
    code_->loadAddr(R_BX, m);
}

/* Loads m, of kind k (integers with FILD), on the FPU stack (K_CY: on
   the CPU stack). */
void CodeGen::fpLoad(const Mem &m, int k)
{
    switch (k) {
    case K_INT:  fpu(); code_->fpuMem(7, 0, m); break;      /* fild m16 */
    case K_LONG: fpu(); code_->fpuMem(3, 0, m); break;      /* fild m32 */
    case K_SNG:  fpu(); code_->fpuMem(1, 0, m); break;      /* fld m32 */
    case K_DBL:  fpu(); code_->fpuMem(5, 0, m); break;      /* fld m64 */
    case K_CY:
        cyAddr(m);
        callRt(m.base == Mem::ESBX ? "__aFcylde" : "__aFcyld");
        return;
    default:
        internal(0, 0);
        return;
    }
    fpPush();
}

/* Stores (and pops) the value on the FPU stack into m, of kind k (an
   integer with FISTP, rounded); K_CY: the value on the CPU stack. */
void CodeGen::fpStore(const Mem &m, int k)
{
    switch (k) {
    case K_INT:  code_->fpuMem(7, 3, m); break;             /* fistp m16 */
    case K_LONG: code_->fpuMem(3, 3, m); break;             /* fistp m32 */
    case K_SNG:  code_->fpuMem(1, 3, m); break;             /* fstp m32 */
    case K_DBL:  code_->fpuMem(5, 3, m); break;             /* fstp m64 */
    case K_CY:
        cyAddr(m);
        callRt(m.base == Mem::ESBX ? "__aFcyste" : "__aFcyst");
        return;
    default:
        internal(0, 0);
        return;
    }
    --fdepth_;
    code_->fwait();             /* the memory is written before it is read */
    fpDirty_ = false;
}

/* A numeric constant */
bool CodeGen::numConst(Expr *e, Value &v)
{
    if (!e || !sema_.constant(e, v))
        return false;
    return v.type == TB_INTEGER || v.type == TB_LONG ||
           v.type == TB_SINGLE || v.type == TB_DOUBLE ||
           v.type == TB_CURRENCY;
}

/* The bytes of constant v in kind k (K_SNG: 2 words, else 4) */
void CodeGen::constWords(const Value &v, int k, unsigned short *w)
{
    double d = v.type == TB_CURRENCY ? (double)v.i / 10000.0
             : (v.type == TB_INTEGER || v.type == TB_LONG) ? (double)v.i
             : v.d;
    if (k == K_SNG) {
        float f = (float)d;
        memcpy(w, &f, 4);
    } else if (k == K_DBL) {
        memcpy(w, &d, 8);
    } else {
        long long c;
        if (v.type == TB_CURRENCY)
            c = v.i;
        else if (v.type == TB_INTEGER || v.type == TB_LONG)
            c = v.i * 10000;
        else {
            /* rounded half to even, as the conversion of the runtime */
            double x = d * 10000.0;
            double f = floor(x);
            double r = x - f;
            if (r > 0.5 || (r == 0.5 && fmod(f, 2.0) != 0.0))
                f += 1.0;
            c = (long long)f;
        }
        for (int i = 0; i < 4; ++i)
            w[i] = (unsigned short)((c >> (16 * i)) & 0xFFFF);
    }
}

/* Constant v of kind k in BC_CN */
Mem CodeGen::constMem(const Value &v, int k)
{
    unsigned short w[4];
    constWords(v, k, w);
    unsigned size = k == K_SNG ? 4 : 8;
    unsigned char b[8];
    for (unsigned i = 0; i < size / 2; ++i) {
        b[2 * i] = (unsigned char)(w[i] & 0xFF);
        b[2 * i + 1] = (unsigned char)(w[i] >> 8);
    }
    unsigned off = cnSize_;
    w_->data(SEG_CN, off, b, size);
    if ((unsigned long)off + size > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = off + size;
    Mem m;
    m.base = Mem::DATA;
    m.seg = SEG_CN;
    m.disp = (int)off;
    m.off = 0;
    return m;
}

void CodeGen::fpConst(const Value &v, int k)
{
    fpLoad(constMem(v, k), k);
}

/*
 * A memory operand for a floating-point operation: a constant (put in
 * BC_CN in kind k) or a scalar variable (INTEGER and LONG ones through
 * FIADD...). esc: the ESC opcode of the operation for that operand.
 */
bool CodeGen::fpOperand(Expr *x, int k, Mem &m, int &esc)
{
    while (x->kind == E_PAREN)
        x = x->a;
    Value v;
    if (numConst(x, v)) {
        m = constMem(v, k);
        esc = k == K_SNG ? 0 : 4;
        return true;
    }
    int kx = kindOf(x->type);
    if (x->kind == E_VAR && !x->hoist && x->sym && x->sym->kind == SK_VAR &&
        (kx == K_INT || kx == K_LONG || isFloat(kx))) {
        if (!varMem(x, m))
            return false;
        esc = kx == K_SNG ? 0 : kx == K_DBL ? 4 : kx == K_INT ? 6 : 2;
        return true;
    }
    return false;
}

static bool fpSimple(const Expr *x)
{
    while (x->kind == E_PAREN)
        x = x->a;
    if (x->kind == E_INT || x->kind == E_FLOAT)
        return true;
    if (x->kind != E_VAR || x->hoist || !x->sym)
        return false;
    if (x->sym->kind == SK_CONST)
        return x->type.base != TB_STRING;
    /* as fpOperand(): an INTEGER, LONG, SINGLE or DOUBLE variable */
    return x->sym->kind == SK_VAR &&
           (x->type.base == TB_INTEGER || x->type.base == TB_LONG ||
            x->type.base == TB_SINGLE || x->type.base == TB_DOUBLE);
}

/*
 * SINGLE / DOUBLE + - * / ^. As BC: the left operand in ST0, then the
 * right one from memory if it is a constant or a variable, else computed
 * and popped (FADDP...). When only the left operand is simple, the right
 * one is computed first and the left one applied from memory (FSUBR,
 * FDIVR for - and /): long expressions then fit in the FPU stack.
 */
void CodeGen::fpBinary(Expr *e, int k)
{
    int op = e->op;
    if (op == T_CARET) {
        /* B$POW4 / B$POW8: ST0 = base, ST1 = exponent */
        value(e->b, k);
        value(e->a, k);
        callRt(k == K_SNG ? "B$POW4" : "B$POW8");
        --fdepth_;
        return;
    }
    int reg = op == T_PLUS ? 0 : op == T_STAR ? 1 : op == T_MINUS ? 4 : 6;
    Mem m;
    int esc;
    if (fpSimple(e->a) && !fpSimple(e->b)) {
        value(e->b, k);
        if (!fpOperand(e->a, k, m, esc))
            return;
        fpu();
        code_->fpuMem(esc, reg >= 4 ? reg + 1 : reg, m);   /* reversed */
        return;
    }
    value(e->a, k);
    if (fpOperand(e->b, k, m, esc)) {
        fpu();
        code_->fpuMem(esc, reg, m);
        return;
    }
    if (!active())
        return;
    value(e->b, k);
    /* faddp / fmulp / fsubp / fdivp st(1), st: st(1) = st(1) op st */
    fpu();
    code_->fpuReg(6, reg == 0 ? 0xC1 : reg == 1 ? 0xC9 : reg == 4 ? 0xE9
                                                                 : 0xF9);
    --fdepth_;
}

/* CURRENCY + - * on the CPU stack */
void CodeGen::cyBinary(Expr *e)
{
    value(e->a, K_CY);
    value(e->b, K_CY);
    callRt(e->op == T_PLUS ? "__aFcyadd" : e->op == T_MINUS ? "__aFcysub"
                                                           : "__aFcymul");
}

/* m = [bx] after sub sp, size; mov bx, sp */
void CodeGen::stackTop(unsigned size, Mem &m)
{
    code_->aluRegImm(A_SUB, R_SP, (int)size);
    code_->movRegReg(R_BX, R_SP);
    m.base = Mem::BX;
    m.seg = 0;
    m.disp = 0;
    m.off = 0;
}

/* Pushes the value of e as kind k (an argument by value): high word
   first. */
void CodeGen::pushValue(Expr *e, int k)
{
    Value v;
    if (k == K_CY) {
        value(e, K_CY);
        return;
    }
    if (!isFloat(k)) {
        value(e, k);
        if (k == K_LONG)
            code_->push(R_DX);
        code_->push(R_AX);
        return;
    }
    int words = k == K_SNG ? 2 : 4;
    if (numConst(e, v)) {
        unsigned short w[4];
        constWords(v, k, w);
        for (int i = words - 1; i >= 0; --i) {
            code_->movRegImm(R_AX, w[i]);
            code_->push(R_AX);
        }
        return;
    }
    Expr *x = e;
    while (x->kind == E_PAREN)
        x = x->a;
    if (x->kind == E_VAR && !x->hoist && x->sym && x->sym->kind == SK_VAR &&
        kindOf(x->type) == k) {
        Mem m;
        if (!varMem(x, m))
            return;
        for (int i = words - 1; i >= 0; --i)
            code_->pushMem(memPlus(m, 2 * i));
        return;
    }
    value(e, k);
    Mem m;
    stackTop((unsigned)words * 2, m);
    fpStore(m, k);
}

/* dst = src, size bytes (no FPU: an exact copy) */
void CodeGen::copyWords(const Mem &dst, const Mem &src, unsigned size)
{
    for (unsigned i = 0; i < size; i += 2) {
        code_->movRegMem(R_CX, memPlus(src, (int)i));
        code_->movMemReg(memPlus(dst, (int)i), R_CX);
    }
}

/*
 * Calls of FUNCTIONs and DEF FNs inside e are made first, their results
 * kept in temporaries (as BC does): a procedure may use the whole FPU
 * stack. The arguments of a call are evaluated by the call itself.
 */
void CodeGen::hoistCalls(Expr *e)
{
    if (!e || e->hoist || !active())
        return;
    if (!isCall(e)) {
        switch (e->kind) {
        case E_BINARY:
            hoistCalls(e->a);
            hoistCalls(e->b);
            break;
        case E_UNARY:
        case E_PAREN:
        case E_FIELD:
        case E_OBJFLD:
        case E_CAST:
        case E_TYPEOF:
            hoistCalls(e->a);
            break;
        case E_BUILTIN:
        case E_INDEX:
            hoistCalls(e->a);
            for (Expr *x = e->args; x; x = x->next)
                hoistCalls(x);
            break;
        default:
            break;
        }
        return;
    }
    if (nhoist_ >= MAX_HOIST) {
        unsupported(e, "this many function calls in one statement");
        return;
    }
    int k = kindOf(e->type);
    bool rec = recordFn(e) != 0;
    if (k == K_BAD && !rec) {
        unsupported(e, typeName(e->type.base));
        return;
    }
    Mem t;
    if (rec) {
        callFn(e);
        t = callResult_;
    } else if (k == K_OBJ) {
        callFn(e);
        t = objSlot();
        objSet(t, true);
    } else if (e->sym->kind == SK_FUNCTION) {
        callFn(e);
        if (onFpu(k)) {
            t = callResult_;
        } else {
            t = tempMem(kindSize(k), false);
            code_->movMemReg(t, R_AX);
            if (k == K_LONG)
                code_->movMemReg(memPlus(t, 2), R_DX);
        }
    } else {
        fnCall(e->sym, e->args, e->line, e->col);
        t = tempMem(kindSize(k), false);
        if (isFloat(k)) {
            fpPush();                       /* the result is in ST0 */
            fpStore(t, k);
        } else if (k == K_CY) {
            FnInfo *info = fnInfo(e->sym);
            if (info)
                copyWords(t, info->result, 8);
        } else {
            code_->movMemReg(t, R_AX);
            if (k == K_LONG)
                code_->movMemReg(memPlus(t, 2), R_DX);
        }
    }
    if (!active())
        return;
    hoist_[nhoist_++] = t;
    e->hoist = (unsigned char)nhoist_;
}


void CodeGen::gen(Expr *e, int k)
{
    Mem m;
    bool rec = recordFn(e) != 0;            /* an element: lval() */
    if (e->hoist && !rec) {
        /* a call made before the expression */
        m = hoist_[e->hoist - 1];
        if (onFpu(k)) {
            fpLoad(m, k);
        } else {
            code_->movRegMem(R_AX, m);
            if (k == K_LONG)
                code_->movRegMem(R_DX, memPlus(m, 2));
        }
        return;
    }
    if (!rec && isCall(e)) {
        if (e->sym->kind == SK_FUNCTION) {
            callFn(e);
            if (onFpu(k))
                fpLoad(callResult_, k);
        } else {
            fnCall(e->sym, e->args, e->line, e->col);
            if (isFloat(k)) {
                fpPush();                   /* the result is in ST0 */
            } else if (k == K_CY) {
                FnInfo *info = fnInfo(e->sym);
                if (info)
                    fpLoad(info->result, K_CY);
            }
        }
        return;
    }
    switch (e->kind) {
    case E_VAR:
    case E_INDEX:
    case E_FIELD:
    case E_OBJFLD:
    case E_METHOD:                          /* an element of a record */
        if (!lval(e, m))
            return;
        if (onFpu(k)) {
            fpLoad(m, k);
            return;
        }
        if (k == K_STR && e->type.base == TB_FIXSTR) {
            /* B$LDFS(far address, length): a temporary descriptor */
            pushFarMem(m);
            code_->movRegImm(R_AX, e->type.arg);
            code_->push(R_AX);
            callRt("B$LDFS");
            return;
        }
        if (k == K_STR) {
            code_->loadAddr(R_AX, m);
            return;
        }
        code_->movRegMem(R_AX, m);
        if (k == K_LONG)
            code_->movRegMem(R_DX, memPlus(m, 2));
        return;
    case E_PAREN:
        value(e->a, k);
        return;
    case E_UNARY:
        value(e->a, k);
        if (onFpu(k)) {
            if (e->op == T_MINUS) {
                if (k == K_CY) {
                    callRt("__aFcychs");
                } else {
                    fpu();
                    code_->fpuReg(1, 0xE0);     /* fchs */
                }
            }
            return;
        }
        if (e->kw == KW_NOT) {
            code_->group3Reg(G3_NOT, R_AX);
            if (k == K_LONG)
                code_->group3Reg(G3_NOT, R_DX);
        } else if (e->op == T_MINUS) {
            code_->group3Reg(G3_NEG, R_AX);
            if (k == K_LONG) {
                code_->aluRegImm(A_ADC, R_DX, 0);
                code_->group3Reg(G3_NEG, R_DX);
            }
            into();
        }
        return;
    case E_BINARY:
        if (e->kw == KW_IS) {
            objCompare(e);
            setBool(CC_E);
            return;
        }
        binary(e, k);
        return;
    case E_TYPEOF:
        objTypeOf(e);
        return;
    case E_BUILTIN:
        builtin(e, k);
        return;
    default:
        internal(e->line, e->col);
        return;
    }
}

/* A constant or a variable of kind k, usable as a direct operand. */
bool CodeGen::simple(Expr *e, int k, Opnd &o)
{
    while (e->kind == E_PAREN)
        e = e->a;
    if (k == K_STR)
        return false;
    if (intConst(e, o.imm)) {
        o.kind = Opnd::IMM;
        return true;
    }
    if (e->kind == E_VAR && e->sym && e->sym->kind == SK_VAR &&
        kindOf(e->type) == k) {
        if (!varMem(e, o.mem))
            return false;
        o.kind = Opnd::MEM;
        return true;
    }
    return false;
}

/* op ax, o (or op dx, high word of o) */
void CodeGen::alu(int op, const Opnd &o, bool high)
{
    int r = high ? R_DX : R_AX;
    switch (o.kind) {
    case Opnd::IMM: {
        unsigned w = (unsigned)((high ? o.imm >> 16 : o.imm) & 0xFFFF);
        code_->aluRegImm(op, r, (int)(short)w);
        break;
    }
    case Opnd::MEM: {
        code_->aluRegMem(op, r, high ? memPlus(o.mem, 2) : o.mem);
        break;
    }
    default:
        code_->aluRegReg(op, r, high ? R_BX : o.reg);
        break;
    }
}

/* AX = -1 if the flags satisfy cc, else 0 */
void CodeGen::setBool(int cc)
{
    code_->ensure(8);
    code_->movRegImm(R_AX, 0);              /* MOV keeps the flags */
    unsigned site = code_->jccShort(cc ^ 1);
    code_->byte(0x48);                      /* dec ax */
    code_->land(site);
}

/* Sets the flags for a relational e; returns how they compare. */
int CodeGen::compare(Expr *e)
{
    Expr *a = e->a, *b = e->b;
    if (isStringType(a->type.base)) {
        value(a, K_STR);
        code_->push(R_AX);
        value(b, K_STR);
        code_->push(R_AX);
        callRt("B$SCMP");
        return K_STR;
    }
    int k = kindOf(makeType(addType(a->type.base, b->type.base)));
    long n;
    if (onFpu(k)) {
        /* An integer compared with an integral constant: in the type of
           the integer (the same result). */
        int ka = kindOf(a->type), kb = kindOf(b->type);
        Value v;
        if ((ka == K_INT || ka == K_LONG) && numConst(b, v) &&
            intConst(b, n) && (double)n == v.d)
            k = ka;
        else if ((kb == K_INT || kb == K_LONG) && numConst(a, v) &&
                 intConst(a, n) && (double)n == v.d)
            k = kb;
    }
    if (k == K_BAD) {
        unsupported(e, typeName(addType(a->type.base, b->type.base)));
        return K_INT;
    }
    if (isFloat(k)) {
        /* B$FCMP compares ST0 (a) with ST1 (b), pops both and sets the
           flags as an unsigned comparison */
        if (fdepth_ == 0) {
            hoistCalls(a);
            hoistCalls(b);
        }
        value(b, k);
        value(a, k);
        callRt("B$FCMP");
        fdepth_ -= 2;
        return k;
    }
    if (k == K_CY) {
        if (fdepth_ == 0) {
            hoistCalls(a);
            hoistCalls(b);
        }
        value(a, K_CY);
        value(b, K_CY);
        callRt("B$CPCY");
        return k;
    }
    if (k == K_INT) {
        value(a, K_INT);
        Opnd o;
        if (!simple(b, K_INT, o)) {
            code_->push(R_AX);
            value(b, K_INT);
            code_->movRegReg(R_CX, R_AX);
            code_->pop(R_AX);
            o.kind = Opnd::REG;
            o.reg = R_CX;
        }
        alu(A_CMP, o, false);
        return K_INT;
    }
    value(a, K_LONG);
    code_->push(R_DX);
    code_->push(R_AX);
    value(b, K_LONG);
    code_->push(R_DX);
    code_->push(R_AX);
    callRt("B$CPI4");
    return K_LONG;
}

void CodeGen::binary(Expr *e, int k)
{
    bool rel = e->kw == KW_NONE && e->op >= T_EQ && e->op <= T_GE;
    if (rel) {
        int ck = compare(e);
        setBool(relCond(e->op, unsignedCmp(ck)));
        return;
    }
    if (k == K_STR) {
        value(e->a, K_STR);
        code_->push(R_AX);
        value(e->b, K_STR);
        code_->push(R_AX);
        callRt("B$SCAT");
        return;
    }
    if (isFloat(k)) {
        fpBinary(e, k);
        return;
    }
    if (k == K_CY) {
        cyBinary(e);
        return;
    }
    if (k == K_INT)
        intBinary(e);
    else
        longBinary(e);
}

void CodeGen::intBinary(Expr *e)
{
    value(e->a, K_INT);
    Opnd o;
    if (!simple(e->b, K_INT, o)) {
        code_->push(R_AX);
        value(e->b, K_INT);
        code_->movRegReg(R_CX, R_AX);
        code_->pop(R_AX);
        o.kind = Opnd::REG;
        o.reg = R_CX;
    }
    int op = e->kw != KW_NONE ? (int)e->kw : e->op;
    bool needReg = op == T_STAR || op == T_BACKSLASH || op == KW_MOD;
    if (needReg && o.kind == Opnd::IMM) {
        code_->movRegImm(R_CX, lo16(o.imm));
        o.kind = Opnd::REG;
        o.reg = R_CX;
    }
    switch (op) {
    case T_PLUS:
        alu(A_ADD, o, false);
        into();
        break;
    case T_MINUS:
        alu(A_SUB, o, false);
        into();
        break;
    case KW_AND:
        alu(A_AND, o, false);
        break;
    case KW_OR:
        alu(A_OR, o, false);
        break;
    case KW_XOR:
        alu(A_XOR, o, false);
        break;
    case KW_EQV:
        alu(A_XOR, o, false);
        code_->group3Reg(G3_NOT, R_AX);
        break;
    case KW_IMP:
        code_->group3Reg(G3_NOT, R_AX);
        alu(A_OR, o, false);
        break;
    case T_STAR:
    case T_BACKSLASH:
    case KW_MOD: {
        int g = op == T_STAR ? G3_IMUL : G3_IDIV;
        if (op != T_STAR)
            code_->cwd();
        if (o.kind == Opnd::MEM)
            code_->group3Mem(g, o.mem);
        else
            code_->group3Reg(g, o.reg);
        if (op == KW_MOD)
            code_->movRegReg(R_AX, R_DX);
        else if (op == T_STAR)
            into();
        break;
    }
    default:
        internal(e->line, e->col);
        break;
    }
}

void CodeGen::longBinary(Expr *e)
{
    int op = e->kw != KW_NONE ? (int)e->kw : e->op;
    if (op == T_STAR || op == T_BACKSLASH || op == KW_MOD) {
        /* B$MUI4(a, b); B$DVI4 and B$RMI4 take the divisor first. */
        Expr *first = op == T_STAR ? e->a : e->b;
        value(first, K_LONG);
        code_->push(R_DX);
        code_->push(R_AX);
        value(first == e->a ? e->b : e->a, K_LONG);
        code_->push(R_DX);
        code_->push(R_AX);
        callRt(op == T_STAR ? "B$MUI4" : op == T_BACKSLASH ? "B$DVI4"
                                                           : "B$RMI4");
        return;
    }
    value(e->a, K_LONG);
    Opnd o;
    if (!simple(e->b, K_LONG, o)) {
        code_->push(R_DX);
        code_->push(R_AX);
        value(e->b, K_LONG);
        code_->movRegReg(R_CX, R_AX);
        code_->movRegReg(R_BX, R_DX);
        code_->pop(R_AX);
        code_->pop(R_DX);
        o.kind = Opnd::REG;
        o.reg = R_CX;
    }
    switch (op) {
    case T_PLUS:
        alu(A_ADD, o, false);
        alu(A_ADC, o, true);
        into();
        break;
    case T_MINUS:
        alu(A_SUB, o, false);
        alu(A_SBB, o, true);
        into();
        break;
    case KW_AND:
    case KW_OR:
    case KW_XOR:
    case KW_EQV: {
        int a = op == KW_AND ? A_AND : op == KW_OR ? A_OR : A_XOR;
        alu(a, o, false);
        alu(a, o, true);
        if (op == KW_EQV) {
            code_->group3Reg(G3_NOT, R_AX);
            code_->group3Reg(G3_NOT, R_DX);
        }
        break;
    }
    case KW_IMP:
        code_->group3Reg(G3_NOT, R_AX);
        code_->group3Reg(G3_NOT, R_DX);
        alu(A_OR, o, false);
        alu(A_OR, o, true);
        break;
    default:
        internal(e->line, e->col);
        break;
    }
}

/* Jumps to label if e is true (jumpIf) or false. */
void CodeGen::cond(Expr *e, bool jumpIf, unsigned label)
{
    while (e->kind == E_PAREN)
        e = e->a;
    if (!active())
        return;
    int kv = kindOf(e->type);
    if (!condValue_ && (kv == K_INT || kv == K_LONG) &&
        makesObject(e)) {
        /* the objects are released before the jump */
        condValue_ = true;
        value(e, kv);
        condValue_ = false;
        if (kv == K_LONG)
            code_->aluRegReg(A_OR, R_AX, R_DX);
        code_->push(R_AX);
        dropSlots();
        code_->pop(R_AX);
        code_->aluRegReg(A_OR, R_AX, R_AX);
        code_->jcc(jumpIf ? CC_NE : CC_E, label);
        return;
    }
    if (e->kind == E_BINARY && e->kw == KW_NONE && e->op >= T_EQ &&
        e->op <= T_GE) {
        int ck = compare(e);
        int cc = relCond(e->op, unsignedCmp(ck));
        code_->jcc(jumpIf ? cc : cc ^ 1, label);
        return;
    }
    if (e->kind == E_BINARY && e->kw == KW_IS) {
        objCompare(e);
        code_->jcc(jumpIf ? CC_E : CC_NE, label);
        return;
    }
    long n;
    Value v;
    if (numConst(e, v) && intConst(e, n) && (double)n == v.d) {
        if ((n != 0) == jumpIf)
            code_->jmp(label);
        return;
    }
    int k = kindOf(e->type);
    if (onFpu(k)) {
        /* compared with 0 */
        Value zero;
        memset(&zero, 0, sizeof zero);
        zero.type = TB_INTEGER;
        if (k == K_CY) {
            value(e, K_CY);
            fpConst(zero, K_CY);
            callRt("B$CPCY");
        } else {
            if (fdepth_ == 0)
                hoistCalls(e);
            fpConst(zero, k);
            value(e, k);
            callRt("B$FCMP");
            fdepth_ -= 2;
        }
        code_->jcc(jumpIf ? CC_NE : CC_E, label);
        return;
    }
    if (k != K_INT && k != K_LONG) {
        unsupported(e, typeName(e->type.base));
        return;
    }
    value(e, k);
    if (k == K_INT)
        code_->aluRegReg(A_OR, R_AX, R_AX);
    else
        code_->aluRegReg(A_OR, R_AX, R_DX);
    code_->jcc(jumpIf ? CC_NE : CC_E, label);
}

void CodeGen::builtin(Expr *e, int k)
{
    Expr *a1 = e->args;
    Expr *a2 = a1 ? a1->next : 0;
    Expr *a3 = a2 ? a2->next : 0;
    const char *rt = 0;
    bool done = false;
    fpBuiltin(e, k, done);
    if (done)
        return;
    switch (e->kw) {
    case KW_LBOUND:
    case KW_UBOUND:
        boundFn(e, e->kw == KW_UBOUND);
        return;
    case KW_LEN:
        if (kindOf(a1->type) != K_STR || a1->type.base == TB_FIXSTR) {
            unsigned size = sema_.typeSize(a1->type);
            if (!size) {
                unsupported(a1, typeName(a1->type.base));
                return;
            }
            code_->movRegImm(R_AX, size);
            return;
        }
        if (a1->kind == E_VAR && a1->sym && a1->sym->kind == SK_VAR &&
            !opt_.farStrings) {
            /* the length is the first word of the descriptor */
            Mem m;
            if (varMem(a1, m))
                code_->movRegMem(R_AX, m);
            return;
        }
        value(a1, K_STR);
        code_->push(R_AX);
        callRt("B$FLEN");
        return;
    case KW_LEFT_S:
    case KW_RIGHT_S:
        value(a1, K_STR);
        code_->push(R_AX);
        value(a2, K_INT);
        code_->push(R_AX);
        callRt(e->kw == KW_LEFT_S ? "B$LEFT" : "B$RGHT");
        return;
    case KW_MID_S:
        value(a1, K_STR);
        code_->push(R_AX);
        value(a2, K_INT);
        code_->push(R_AX);
        if (a3)
            value(a3, K_INT);
        else
            code_->movRegImm(R_AX, 0x7FFF);
        code_->push(R_AX);
        callRt("B$FMID");
        return;
    case KW_CHR_S:
        rt = "B$FCHR";
        break;
    case KW_MKI_S:
        rt = "B$FMKI";
        break;
    case KW_MKL_S:
        value(a1, K_LONG);
        code_->push(R_DX);
        code_->push(R_AX);
        callRt("B$FMKL");
        return;
    case KW_MKS_S:
    case KW_MKSMBF_S:
        pushValue(a1, K_SNG);
        callRt(e->kw == KW_MKS_S && !opt_.mbf ? "B$FMKS" : "B$FMSF");
        return;
    case KW_MKD_S:
    case KW_MKDMBF_S:
        pushValue(a1, K_DBL);
        callRt(e->kw == KW_MKD_S && !opt_.mbf ? "B$FMKD" : "B$FMDF");
        return;
    case KW_MKC_S:
        pushValue(a1, K_CY);
        callRt("B$FMKC");
        return;
    case KW_CVI:
    case KW_CVL:
        value(a1, K_STR);
        code_->push(R_AX);
        callRt(e->kw == KW_CVI ? "B$FCVI" : "B$FCVL");
        return;
    case KW_EOF:
        rt = "B$FEOF";
        break;
    case KW_LOF:
        rt = "B$FLOF";                      /* DX:AX */
        break;
    case KW_LOC:
        rt = "B$FLOC";                      /* DX:AX */
        break;
    case KW_SEEK:
        rt = "B$FSEK";                      /* DX:AX */
        break;
    case KW_LPOS:
        rt = "B$LPOS";
        break;
    case KW_IOCTL_S:
        rt = "B$FICT";
        break;
    case KW_FREEFILE:
        callRt("B$FREF");
        return;
    case KW_BOF:
        rt = "B$FBOF";
        break;
    case KW_GETINDEX_S:
        rt = "B$FIND";
        break;
    case KW_SAVEPOINT:
        callRt("B$FSAV");
        return;
    case KW_TEXTCOMP:
        pushStr(a1);
        pushStr(a2);
        callRt("B$TCMP");
        return;
    case KW_COMMAND_S:
        callRt("B$FCMD");
        return;
    case KW_CSRLIN:
        callRt("B$CSRL");
        return;
    case KW_DATE_S:
        callRt("B$FDAT");
        return;
    case KW_TIME_S:
        callRt("B$FTIM");
        return;
    case KW_STACK:
        callRt("B$FSTK");                   /* DX:AX */
        return;
    case KW_POS:
        rt = "B$FPOS";
        break;
    case KW_PLAY:
        rt = "B$FPLY";
        break;
    case KW_STICK:
        rt = "B$STIK";
        break;
    case KW_STRIG:
        rt = "B$FSTG";
        break;
    case KW_PEN:
        rt = "B$FPEN";
        break;
    case KW_SCREEN:
        pushInt(a1);
        pushInt(a2);
        if (a3) {
            pushInt(a3);
        } else {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
        }
        callRt("B$FSCN");
        return;
    case KW_POINT:
        if (a2) {
            /* POINT(x, y): the color in AX */
            Expr p;
            memset(&p, 0, sizeof p);
            p.kind = E_COORD;
            p.a = a1;
            p.b = a2;
            point(&p, 0, "B$PNxx");
            return;
        }
        break;
    case KW_ENVIRON_S:
        if (kindOf(a1->type) == K_STR) {
            value(a1, K_STR);
            code_->push(R_AX);
            callRt("B$FEVS");
        } else {
            value(a1, K_INT);
            code_->push(R_AX);
            callRt("B$FEVI");
        }
        return;
    case KW_FRE:
        /* DX:AX */
        if (kindOf(a1->type) == K_STR) {
            value(a1, K_STR);
            code_->push(R_AX);
            callRt("B$FRSD");
        } else {
            value(a1, K_INT);
            code_->push(R_AX);
            callRt("B$FRI2");
        }
        return;
    case KW_SETMEM:
        value(a1, K_LONG);
        code_->push(R_DX);
        code_->push(R_AX);
        callRt("B$SETM");                   /* DX:AX */
        return;
    case KW_SADD:
    case KW_SSEG:
    case KW_SSEGADD:
        /* B$SADD: offset of the string data in AX, segment in DX */
        value(a1, K_STR);
        code_->push(R_AX);
        callRt(e->kw == KW_SSEG ? "B$SSEG" : "B$SADD");
        return;
    case KW_INP:
        /* mov dx, port / in al, dx / xor ah, ah */
        address(a1);
        code_->movRegReg(R_DX, R_AX);
        code_->ensure(4);
        code_->byte(0xEC);
        code_->byte(0x32);
        code_->byte(0xE4);
        return;
    case KW_PEEK:
        /* mov bx, address / mov es, b$seg / mov bl, es:[bx] / xor bh, bh /
           mov ax, bx */
        address(a1);
        code_->movRegReg(R_BX, R_AX);
        code_->ensure(12);
        loadBSeg();
        code_->byte(0x26);
        code_->byte(0x8A);
        code_->byte(0x1F);
        code_->byte(0x32);
        code_->byte(0xFF);
        code_->movRegReg(R_AX, R_BX);
        return;
    case KW_VARPTR:
    case KW_VARSEG: {
        Mem m;
        if (!lval(a1, m))
            return;
        if (e->kw == KW_VARPTR)
            code_->loadAddr(R_AX, m);
        else if (m.base == Mem::ESBX)
            code_->byte(0x8C), code_->byte(0xC0);   /* mov ax, es */
        else
            code_->byte(0x8C), code_->byte(0xD8);   /* mov ax, ds */
        return;
    }
    case KW_VARPTR_S: {
        /* B$VARP(near address, type code as in the INPUT table) */
        unsigned char code;
        if (!inputType(a1->type, code)) {
            unsupported(a1, typeName(a1->type.base));
            return;
        }
        Mem m;
        if (!lval(a1, m))
            return;
        code_->loadAddr(R_AX, m);
        code_->push(R_AX);
        code_->movRegImm(R_AX, code);
        code_->push(R_AX);
        callRt("B$VARP");
        return;
    }
    case KW_FILEATTR:
        value(a1, K_INT);
        code_->push(R_AX);
        value(a2, K_INT);
        code_->push(R_AX);
        callRt("B$FATR");                   /* DX:AX */
        return;
    case KW_INPUT_S:
        /* B$FINP(count, file number or 7FFFh for the keyboard) */
        value(a1, K_INT);
        code_->push(R_AX);
        if (a2)
            value(a2, K_INT);
        else
            code_->movRegImm(R_AX, 0x7FFF);
        code_->push(R_AX);
        callRt("B$FINP");
        return;
    case KW_DIR_S:
    case KW_CURDIR_S:
        if (a1) {
            value(a1, K_STR);
            code_->push(R_AX);
            callRt(e->kw == KW_DIR_S ? "B$FDR1" : "B$FCD1");
        } else {
            callRt(e->kw == KW_DIR_S ? "B$FDR0" : "B$FCD0");
        }
        return;
    case KW_SPACE_S:
        rt = "B$SPAC";
        break;
    case KW_ASC:
        value(a1, K_STR);
        code_->push(R_AX);
        callRt("B$FASC");
        return;
    case KW_UCASE_S:
    case KW_LCASE_S:
    case KW_LTRIM_S:
    case KW_RTRIM_S:
        value(a1, K_STR);
        code_->push(R_AX);
        callRt(e->kw == KW_UCASE_S ? "B$UCAS" : e->kw == KW_LCASE_S ? "B$LCAS"
               : e->kw == KW_LTRIM_S ? "B$LTRM" : "B$RTRM");
        return;
    case KW_STR_S: {
        int ka = kindOf(a1->type);
        if (onFpu(ka)) {
            pushValue(a1, ka);
            callRt(ka == K_SNG ? "B$STR4" : ka == K_DBL ? "B$STR8" : "B$STCY");
            return;
        }
        if (ka == K_INT) {
            value(a1, K_INT);
            code_->push(R_AX);
            callRt("B$STI2");
        } else if (ka == K_LONG) {
            value(a1, K_LONG);
            code_->push(R_DX);
            code_->push(R_AX);
            callRt("B$STI4");
        } else {
            unsupported(a1, typeName(a1->type.base));
        }
        return;
    }
    case KW_HEX_S:
    case KW_OCT_S:
        if (kindOf(a1->type) == K_LONG) {
            value(a1, K_LONG);
        } else {
            /* an integer is taken as unsigned: HEX$(-1) = "FFFF" */
            value(a1, K_INT);
            code_->aluRegReg(A_XOR, R_DX, R_DX);
        }
        code_->push(R_DX);
        code_->push(R_AX);
        callRt(e->kw == KW_HEX_S ? "B$FHEX" : "B$FOCT");
        return;
    case KW_INSTR:
        if (a3) {
            value(a1, K_INT);
            code_->push(R_AX);
            value(a2, K_STR);
            code_->push(R_AX);
            value(a3, K_STR);
            code_->push(R_AX);
            callRt("B$INS3");
        } else {
            value(a1, K_STR);
            code_->push(R_AX);
            value(a2, K_STR);
            code_->push(R_AX);
            callRt("B$INS2");
        }
        return;
    case KW_STRING_S:
        value(a1, K_INT);
        code_->push(R_AX);
        if (kindOf(a2->type) == K_STR) {
            value(a2, K_STR);
            code_->push(R_AX);
            callRt("B$STRS");
        } else {
            value(a2, K_INT);
            code_->push(R_AX);
            callRt("B$STRI");
        }
        return;
    case KW_INKEY_S:
        callRt("B$INKY");
        return;
    case KW_ERR:
        callRt("B$FERR");
        return;
    case KW_ERL:
        callRt("B$FERL");                   /* DX:AX */
        return;
    case KW_ERDEV:
        callRt("B$ERDV");
        return;
    case KW_ERDEV_S:
        callRt("B$ERDS");
        return;
    case KW_ABS:
        value(a1, k);
        code_->ensure(16);
        if (k == K_INT) {
            code_->cwd();
            code_->aluRegReg(A_XOR, R_AX, R_DX);
            code_->aluRegReg(A_SUB, R_AX, R_DX);
            into();
        } else {
            code_->aluRegReg(A_OR, R_DX, R_DX);
            unsigned site = code_->jccShort(CC_GE);
            code_->group3Reg(G3_NEG, R_AX);
            code_->aluRegImm(A_ADC, R_DX, 0);
            code_->group3Reg(G3_NEG, R_DX);
            into();
            code_->land(site);
        }
        return;
    case KW_SGN: {
        int ka = kindOf(a1->type);
        if (onFpu(ka)) {
            /* the sign, in the type of the argument (as BC) */
            value(a1, ka);
            callRt(ka == K_SNG ? "B$SGN4" : ka == K_DBL ? "B$SGN8" : "B$SGCY");
            return;
        }
        if (ka != K_INT && ka != K_LONG) {
            unsupported(a1, typeName(a1->type.base));
            return;
        }
        value(a1, ka);
        code_->ensure(24);
        if (ka == K_INT) {
            /* or ax,ax; je z; mov ax,1; jge z; neg ax; z: */
            code_->aluRegReg(A_OR, R_AX, R_AX);
            unsigned z1 = code_->jccShort(CC_E);
            code_->movRegImm(R_AX, 1);
            unsigned z2 = code_->jccShort(CC_GE);
            code_->group3Reg(G3_NEG, R_AX);
            code_->land(z1);
            code_->land(z2);
        } else {
            code_->movRegReg(R_CX, R_AX);
            code_->aluRegReg(A_OR, R_CX, R_DX);
            code_->movRegImm(R_AX, 0);
            unsigned z1 = code_->jccShort(CC_E);
            code_->byte(0x40);              /* inc ax */
            code_->aluRegReg(A_OR, R_DX, R_DX);
            unsigned z2 = code_->jccShort(CC_GE);
            code_->group3Reg(G3_NEG, R_AX);
            code_->land(z1);
            code_->land(z2);
            code_->cwd();                   /* a LONG */
        }
        return;
    }
    case KW_CINT:
    case KW_CLNG:
        value(a1, k);
        return;
    case KW_INT:
    case KW_FIX:
        value(a1, k);               /* an integer argument */
        return;
    default:
        unsupported(e, keywordText(e->kw));
        return;
    }
    /* one integer argument */
    value(a1, K_INT);
    code_->push(R_AX);
    callRt(rt);
}

/* The built-in functions of floating-point or currency values */
void CodeGen::fpBuiltin(Expr *e, int k, bool &done)
{
    Expr *a1 = e->args;
    done = true;
    switch (e->kw) {
    case KW_ABS:
        if (!onFpu(k))
            break;
        value(a1, k);
        if (k == K_CY) {
            callRt("__aFcyabs");
        } else {
            fpu();
            code_->fpuReg(1, 0xE1);                 /* fabs */
        }
        return;
    case KW_INT:
    case KW_FIX:
        if (!onFpu(k))
            break;
        value(a1, k);
        callRt(e->kw == KW_INT ? (k == K_SNG ? "B$INT4" : k == K_DBL
                                  ? "B$INT8" : "B$INTC")
                               : (k == K_SNG ? "B$FIX4" : k == K_DBL
                                  ? "B$FIX8" : "B$FIXC"));
        return;
    case KW_SQR:
        value(a1, k);
        fpu();
        code_->fpuReg(1, 0xFA);                     /* fsqrt */
        return;
    case KW_SIN:
    case KW_COS:
    case KW_TAN:
    case KW_ATN:
    case KW_EXP:
    case KW_LOG: {
        char name[8] = "B$xxx4";
        const char *f = e->kw == KW_SIN ? "SIN" : e->kw == KW_COS ? "COS"
                      : e->kw == KW_TAN ? "TAN" : e->kw == KW_ATN ? "ATN"
                      : e->kw == KW_EXP ? "EXP" : "LOG";
        memcpy(name + 2, f, 3);
        name[5] = k == K_SNG ? '4' : '8';
        value(a1, k);
        callRt(name);
        return;
    }
    case KW_CSNG:
    case KW_CDBL:
    case KW_CCUR:
        value(a1, k);       /* CSNG does not round: CDBL(CSNG(x#)) = x# */
        return;
    case KW_CVS:
    case KW_CVD:
    case KW_CVC:
    case KW_CVSMBF:
    case KW_CVDMBF: {
        /* the address of the result (a runtime buffer) in AX */
        value(a1, K_STR);
        code_->push(R_AX);
        callRt(e->kw == KW_CVC ? "B$FCVC" :
               e->kw == KW_CVS && !opt_.mbf ? "B$FCVS" :
               e->kw == KW_CVD && !opt_.mbf ? "B$FCVD" :
               e->kw == KW_CVS || e->kw == KW_CVSMBF ? "B$MCVS" : "B$MCVD");
        code_->movRegReg(R_SI, R_AX);
        Mem m;
        m.base = Mem::SI;
        m.seg = 0;
        m.disp = 0;
        m.off = 0;
        fpLoad(m, e->kw == KW_CVC ? K_CY :
                  (e->kw == KW_CVS || e->kw == KW_CVSMBF) ? K_SNG : K_DBL);
        return;
    }
    case KW_RND:
    case KW_TIMER:
    case KW_POINT:
    case KW_PMAP:
    case KW_VAL: {
        /* the address of the result in AX */
        if (e->kw == KW_POINT) {
            if (a1->next) {
                done = false;               /* POINT(x, y): an INTEGER */
                return;
            }
            pushInt(a1);
            callRt("B$PNT1");
        } else if (e->kw == KW_PMAP) {
            pushValue(a1, K_SNG);
            pushInt(a1->next);
            callRt("B$PMAP");
        } else if (e->kw == KW_VAL) {
            value(a1, K_STR);
            code_->push(R_AX);
            callRt("B$FVAL");
        } else if (e->kw == KW_TIMER) {
            callRt("B$TIMR");
        } else if (a1) {
            pushValue(a1, K_SNG);
            callRt("B$RND1");
        } else {
            callRt("B$RND0");
        }
        code_->movRegReg(R_SI, R_AX);
        Mem m;
        m.base = Mem::SI;
        m.seg = 0;
        m.disp = 0;
        m.off = 0;
        fpLoad(m, e->kw == KW_VAL ? K_DBL : K_SNG);
        return;
    }
    default:
        break;
    }
    done = false;
}

/* ---------------------------------------------------------------- */
/* Procedures                                                         */
/* ---------------------------------------------------------------- */

/* Name of the routine in the object: ALIAS, else CDECL: _name in lower
   case, else the name in upper case. */
void CodeGen::publicName(const Symbol *p, char *out, int size) const
{
    for (Alias *a = aliases_; a; a = a->next)
        if (strcmp(a->name, p->name) == 0) {
            strncpy(out, a->alias, size - 1);
            out[size - 1] = '\0';
            return;
        }
    int n = 0;
    if (p->flags & SYF_CDECL)
        out[n++] = '_';
    for (const char *c = p->name; *c && n < size - 1; ++c)
        out[n++] = (p->flags & SYF_CDECL) && *c >= 'A' && *c <= 'Z'
                       ? (char)(*c - 'A' + 'a') : *c;
    out[n] = '\0';
}

void CodeGen::declare(Stmt *s)
{
    if (!s->alias)
        return;
    char up[48];
    upperName(up, sizeof up, s->name, (int)strlen(s->name));
    unsigned n = (unsigned)strlen(up);
    Alias *a = (Alias *)malloc(sizeof(Alias) + n + strlen(s->alias) + 1);
    if (!a) {
        ok_ = false;
        return;
    }
    strcpy(a->name, up);
    a->alias = a->name + n + 1;
    strcpy(a->alias, s->alias);
    a->next = aliases_;
    aliases_ = a;
}

/*
 * SUB / FUNCTION: the module level jumps over the body.
 *
 *         jmp after
 *   NAME: mov cx, frame          (size of the locals, known at the end)
 *         call far B$ENRA        (B$ENSA if STATIC)
 *         body
 *   exit: free the local strings (B$STDL); FUNCTION: result to AX/DX:AX
 *         call far B$EXSA
 *         retf params
 *   after:
 */
void CodeGen::procStmt(Stmt *s)
{
    char up[96];
    upperName(up, sizeof up, s->name, (int)strlen(s->name));
    Symbol *p = sema_.global(up, s->kind == S_SUB ? SK_SUB : SK_FUNCTION);
    if (!p || proc_ || fn_) {
        internal(s->line, s->col);
        return;
    }
    if (p->count > MAX_PARAMS) {
        unsupported(s->line, s->col, "this many parameters");
        return;
    }
    paramBytes_ = 0;
    for (unsigned i = 0; i < p->count; ++i) {
        const Param &q = p->params[i];
        paramBytes_ += paramSize(q);
    }
    int rk = K_INT;
    if (s->kind == S_FUNCTION) {
        rk = kindOf(p->type);
        if (rk == K_BAD && !memResult(p)) {
            unsupported(s->line, s->col, typeName(p->type.base));
            return;
        }
    }
    if (memResult(p))
        paramBytes_ += 2;               /* the address of the result */
    if (p->flags & SYF_METHOD)
        paramBytes_ += 2;               /* ME */
    proc_ = p;
    procStatic_ = (p->flags & SYF_STATIC) != 0;
    frame_ = 0;
    nfree_ = 0;
    nerase_ = 0;
    nobj_ = 0;
    procSlot_ = nslots_;
    procAfter_ = code_->newLabel();
    procExit_ = code_->newLabel();
    code_->jmp(procAfter_);
    char name[96];
    publicName(p, name, sizeof name);
    code_->flush();
    w_->publicSym(name, 0, SEG_CODE, code_->pc());
    procStart_ = code_->pc();
    code_->movRegImm(R_CX, 0);
    frameSite_ = code_->pc() - 2;
    callRt(procStatic_ ? (opt_.debug ? "B$ENSD" : "B$ENSA")
                       : (opt_.debug ? "B$ENRD" : "B$ENRA"));
    if (memResult(p)) {
        /* the result: where the hidden last argument points */
        result_.base = Mem::PARAM;
        result_.seg = 0;
        result_.disp = p->flags & SYF_METHOD ? 8 : 6;
        result_.off = 0;
        if (p->flags & SYF_AS)
            clearResult(sema_.typeSize(p->type));
    } else if (s->kind == S_FUNCTION) {
        /* the result: the first local, not freed at the exit */
        unsigned size = kindSize(rk);
        if (procStatic_)
            result_ = dataMem(temp(size));
        else
            result_ = frameMem(size, false);
    }
    /* a BYVAL object: the caller gives a reference */
    for (unsigned j = 0; j < p->count; ++j)
        if ((p->params[j].flags & DF_BYVAL) &&
            p->params[j].type.base == TB_OBJECT) {
            if (nobj_ >= MAX_FREE)
                unsupported(s->line, s->col, "this many local objects");
            else
                obj_[nobj_++] = (int)paramOffset(p, j);
        }
    dbgStmt(s);
}

/* AS type: the result is 0 until it is set, as in VB (without AS, BC's
   functions leave the caller's memory as it is) */
void CodeGen::clearResult(unsigned size)
{
    Mem p;
    p.base = Mem::BP;
    p.seg = 0;
    p.disp = result_.disp;
    p.off = 0;
    code_->movRegMem(R_DI, p);
    code_->pushDS();
    code_->byte(0x07);                      /* pop es */
    code_->aluRegReg(A_XOR, R_AX, R_AX);
    code_->movRegImm(R_CX, (size & 1) ? size : size / 2);
    code_->byte(0xF3);                      /* rep stosb / stosw */
    code_->byte((size & 1) ? 0xAA : 0xAB);
}

void CodeGen::endProc(Stmt *s)
{
    if (!proc_) {
        internal(s->line, s->col);
        return;
    }
    code_->bind(procExit_);
    dbgStmt(s);
    unsigned release = code_->pc();
    for (int i = 0; i < nerase_; ++i) {
        Mem m;
        m.base = Mem::BP;
        m.seg = 0;
        m.disp = erase_[i];
        m.off = 0;
        if (eraseObj_[i]) {
            code_->leaRegMem(R_AX, m);
            code_->push(R_AX);
            callRt("B$OBJE");
        }
        code_->leaRegMem(R_AX, m);
        code_->push(R_AX);
        callRt("B$ERAS");
    }
    for (int i = 0; i < nfree_; ++i) {
        Mem m;
        m.base = Mem::BP;
        m.seg = 0;
        m.disp = free_[i];
        m.off = 0;
        code_->leaRegMem(R_AX, m);
        code_->push(R_AX);
        callRt("B$STDL");
    }
    for (int i = 0; i < nobj_; ++i) {
        Mem m;
        m.base = Mem::BP;
        m.seg = 0;
        m.disp = obj_[i];
        m.off = 0;
        code_->leaRegMem(R_AX, m);
        code_->push(R_AX);
        callRt("B$OBJD");
    }
    if (s->kind == S_END_FUNCTION)
        loadResult(memResult(proc_) ? K_DBL : kindOf(proc_->type), result_);
    callRt("B$EXSA");
    code_->retFar(paramBytes_);
    if (s->kind == S_END_FUNCTION && proc_->type.base == TB_OBJECT &&
        !procStatic_) {
        /* after an error, the result is released too */
        release = code_->pc();
        code_->loadAddr(R_AX, result_);
        code_->push(R_AX);
        callRt("B$OBJD");
        code_->jmp(procExit_);
        addRange(&procs_, procStart_, code_->pc(), release);
    } else if (nerase_ || nobj_) {
        addRange(&procs_, procStart_, code_->pc(), release);
    }
    code_->patchWord(frameSite_, frame_);
    dbgProc(proc_, procStart_, proc_->kind == SK_FUNCTION ? &result_ : 0);
    code_->bind(procAfter_);
    endArrays();
    nslots_ = procSlot_;
    procSlot_ = 0;
    proc_ = 0;
    procStatic_ = false;
}

/* The result of a function from its variable (a string: a temporary) */
void CodeGen::loadResult(int k, const Mem &m)
{
    if (onFpu(k)) {
        /* AX = the address of the result, as BC does */
        Mem p;
        p.base = Mem::BP;
        p.seg = 0;
        p.disp = m.disp;
        p.off = 0;
        code_->movRegMem(R_AX, p);
        return;
    }
    if (k == K_STR) {
        code_->loadAddr(R_AX, m);
        code_->push(R_AX);
        callRt("B$SCPF");
        return;
    }
    code_->movRegMem(R_AX, m);
    if (k == K_LONG)
        code_->movRegMem(R_DX, memPlus(m, 2));
    if (k == K_OBJ && procStatic_)
        code_->movMemImm(m, 0);             /* the caller has it now */
}

/*
 * DEF FN: a near routine, called with push cs / call (it ends with a far
 * return in B$EXFA). Its parameters and its result are static variables.
 */
void CodeGen::defFn(Stmt *s)
{
    char up[48];
    upperName(up, sizeof up, s->name, (int)strlen(s->name));
    Symbol *f = sema_.global(up, SK_DEFFN);
    if (!f || proc_ || fn_) {
        internal(s->line, s->col);
        return;
    }
    int rk = kindOf(f->type);
    if (rk == K_BAD) {
        unsupported(s->line, s->col, typeName(f->type.base));
        return;
    }
    unsigned size = 0;
    for (unsigned i = 0; i < f->count; ++i) {
        const Param &q = f->params[i];
        if ((q.flags & DF_ARRAY) || kindOf(q.type) == K_BAD) {
            unsupported(s->line, s->col, (q.flags & DF_ARRAY)
                        ? "arrays" : typeName(q.type.base));
            return;
        }
        size += (sema_.typeSize(q.type) + 1) & ~1u;
    }
    FnInfo *info = (FnInfo *)malloc(sizeof(FnInfo));
    if (!info) {
        ok_ = false;
        return;
    }
    info->fn = f;
    info->params = temp(size ? size : 2);
    info->result = dataMem(temp(kindSize(rk)));
    info->label = code_->newLabel();
    info->next = fns_;
    fns_ = info;

    fnAfter_ = code_->newLabel();
    fnExit_ = code_->newLabel();
    code_->jmp(fnAfter_);
    code_->bind(info->label);
    fnStart_ = code_->pc();
    callRt("B$ENFA");
    fn_ = info;
    dbgStmt(s);
    if (s->a) {
        /* DEF FNx(...) = expression */
        if (rk == K_STR) {
            store(0, K_STR, info->result, s->a);
            loadResult(K_STR, info->result);
        } else if (rk == K_CY) {
            store(0, K_CY, info->result, s->a);     /* read by the caller */
        } else {
            value(s->a, rk);
            if (isFloat(rk))
                --fdepth_;                          /* returned in ST0 */
        }
        callRt("B$EXFA");
        dbgProc(f, fnStart_, 0);        /* never in info->result */
        code_->bind(fnAfter_);
        fn_ = 0;
    }
}

void CodeGen::endDef(Stmt *s)
{
    if (!fn_) {
        internal(s->line, s->col);
        return;
    }
    code_->bind(fnExit_);
    dbgStmt(s);
    int rk = kindOf(fn_->fn->type);
    if (isFloat(rk)) {
        fpLoad(fn_->result, rk);                    /* returned in ST0 */
        --fdepth_;
    } else if (rk != K_CY) {
        loadResult(rk, fn_->result);
    }
    callRt("B$EXFA");
    dbgProc(fn_->fn, fnStart_, &fn_->result);
    code_->bind(fnAfter_);
    endArrays();
    fn_ = 0;
}

void CodeGen::fnCall(Symbol *f, Expr *args, int line, int col)
{
    FnInfo *info = fnInfo(f);
    if (!info) {
        internal(line, col);
        return;
    }
    unsigned off = info->params;
    unsigned i = 0;
    for (Expr *a = args; a && active(); a = a->next, ++i) {
        if (i >= f->count) {
            internal(line, col);
            return;
        }
        int k = kindOf(f->params[i].type);
        store(0, k, dataMem(off), a);
        off += (sema_.typeSize(f->params[i].type) + 1) & ~1u;
    }
    code_->pushCS();
    code_->call(info->label);
}

void CodeGen::callStmt(Stmt *s)
{
    char up[48];
    upperName(up, sizeof up, s->name, (int)strlen(s->name));
    Symbol *p = sema_.global(up, SK_SUB);
    if (!p) {
        internal(s->line, s->col);
        return;
    }
    call(p, s->list, s->line, s->col, (s->flags & SF_CALLS) != 0);
}

/*
 * A call of a SUB or FUNCTION. Each argument is pushed (left to right;
 * right to left for CDECL, and then the caller removes them):
 *   - BYVAL: its value; for a string or a record (as VB), the address of
 *     a copy;
 *   - a variable of the parameter's type: its address (SEG: DS first);
 *   - anything else: its value is copied to a temporary, whose address
 *     is passed; string temporaries are freed after the call.
 * Without a parameter list (a CALL to an undeclared SUB, AS ANY), the
 * argument's own type is used. farAddr (CALLS) and SEG parameters: each
 * address is far (DS first); an element of a dynamic numeric array or
 * of records is then passed as its own far address, without a copy
 * (BC 7.1).
 * self (a method): where the address of its object is, pushed last.
 */
void CodeGen::call(Symbol *p, Expr *args, int line, int col, bool farAddr,
                   const Mem *self, bool overridden)
{
    Expr *argv[MAX_ARGS];
    int n = 0;
    for (Expr *a = args; a; a = a->next) {
        if (n >= MAX_ARGS) {
            unsupported(line, col, "this many arguments");
            return;
        }
        argv[n++] = a;
    }
    bool isCdecl = (p->flags & SYF_CDECL) != 0;
    bool known = (p->flags & SYF_PARAMS) != 0;
    /* Static: call() nests (function calls in arguments) on a small stack */
    enum { MAX_TEMPS = 16, MAX_COPIES = 8 };
    Mem strTemps[MAX_TEMPS];
    int nstr = 0;
    CopyBack copies[MAX_COPIES];
    int ncopies = 0;
    unsigned bytes = 0;
    bool keep = keepBase_;
    for (int j = 0; j < n && active(); ++j) {
        keepBase_ = true;
        int i = isCdecl ? n - 1 - j : j;
        Expr *a = argv[i];
        const Param *q = known && (unsigned)i < p->count ? &p->params[i] : 0;
        if (a->kind == E_INDEX && !a->args && a->sym &&
            a->sym->kind == SK_ARRAY) {
            wholeArray(a);                  /* A(): its descriptor */
            bytes += 2;
            continue;
        }
        TypeRef t = q && q->type.base != TB_ANY ? q->type : a->type;
        int k = kindOf(t);
        const Expr *fn = recordFn(a);
        bool isCall = fn && !(fn->flags & EF_RESULT);
        if (q && (q->flags & DF_BYVAL) && t.base == TB_OBJECT) {
            /* a reference for the procedure, which drops it */
            bool owned;
            objValue(a, owned);
            code_->push(R_AX);
            if (!owned) {
                callRt("B$OBJA");
                code_->push(R_AX);
            }
            bytes += 2;
            continue;
        }
        if (q && (q->flags & DF_BYVAL) && !isNumeric(t.base)) {
            Mem c;
            if (t.base == TB_RECORD) {
                if (!lval(a, c))
                    return;
                if (!isCall) {
                    unsigned size = sema_.typeSize(t);
                    pushFarMem(c);
                    code_->movRegImm(R_AX, size);
                    code_->push(R_AX);
                    c = tempMem(size, false);
                    pushFarMem(c);
                    code_->movRegImm(R_AX, size);
                    code_->push(R_AX);
                    callRt("B$ASSN");
                }
            } else {
                if (k != K_STR || nstr >= MAX_TEMPS) {
                    unsupported(a, k != K_STR ? typeName(t.base)
                                              : "this many string arguments");
                    return;
                }
                c = tempMem(kindSize(K_STR), false);
                store(0, K_STR, c, a);
                strTemps[nstr++] = c;
            }
            code_->loadAddr(R_AX, c);
            code_->push(R_AX);
            bytes += 2;
            continue;
        }
        if (q && (q->flags & DF_BYVAL)) {
            pushValue(a, k);
            bytes += kindSize(k);
            continue;
        }
        bool farArg = farAddr || (q && (q->flags & DF_SEG));
        if (fixVar(a) && !isCall) {
            if (!fixArg(a, copies, ncopies, MAX_COPIES, farArg))
                return;
            bytes += farArg ? 4 : 2;
            continue;
        }
        Mem m;
        Expr *index = 0;
        int off = 0;
        bool exact = sameType(a->type, t) || t.base == TB_RECORD;
        ArrInfo *arr = exact ? elemArray(a, &index, &off) : 0;
        if (exact && ((fn && (!isCall || a->type.base == TB_RECORD)) ||
                      fieldRoot(a) || ((a->flags & EF_RESULT) &&
                                       a->type.base == TB_OBJECT))) {
            if (!lval(a, m))
                return;
        } else if (exact && a->kind == E_VAR && a->sym &&
                   a->sym->kind == SK_VAR) {
            if (!varMem(a, m))
                return;
        } else if (arr && arr->isStatic) {
            /* an element of a static array: its address does not change */
            if (!lval(a, m))
                return;
        } else if (arr && farArg && kindOf(a->type) != K_STR) {
            /* its far address, even in a dynamic array */
            if (!lval(a, m))
                return;
            pushFarMem(m);
            bytes += 4;
            continue;
        } else if (arr) {
            /* an element of a dynamic array, which may move during the
               call: passed through a copy, copied back after the call */
            int ka = kindOf(a->type);
            bool rec = a->type.base == TB_RECORD;
            if (ka == K_BAD && !rec) {
                unsupported(a, typeName(a->type.base));
                return;
            }
            if (ncopies >= MAX_COPIES) {
                unsupported(a, "this many array elements as arguments");
                return;
            }
            CopyBack &c = copies[ncopies++];
            c.fix = 0;
            c.elem = index;
            c.arr = arr;
            c.off = off;
            c.k = ka;
            c.size = rec ? sema_.typeSize(a->type) : 0;
            if (!elemSave(c, m))
                return;
            c.tmp = ka == K_OBJ ? objSlot()
                                : tempMem(rec ? c.size : kindSize(ka), false);
            if (rec) {
                pushFarMem(m);
                code_->movRegImm(R_AX, c.size);
                code_->push(R_AX);
                pushFarMem(c.tmp);
                code_->movRegImm(R_AX, c.size);
                code_->push(R_AX);
                callRt("B$ASSN");
            } else if (ka == K_OBJ) {
                code_->movRegMem(R_AX, m);
                objSet(c.tmp, false);
            } else if (ka == K_STR) {
                code_->loadAddr(R_AX, m);
                code_->push(R_AX);
                code_->loadAddr(R_AX, c.tmp);
                code_->push(R_AX);
                callRt("B$SASS");
            } else {
                copyWords(c.tmp, m, kindSize(ka));
            }
            m = c.tmp;
        } else {
            if (k == K_BAD) {
                unsupported(a, typeName(t.base));
                return;
            }
            if (k == K_STR && nstr >= MAX_TEMPS) {
                unsupported(a, "this many string arguments");
                return;
            }
            m = k == K_OBJ ? objSlot() : tempMem(kindSize(k), false);
            store(0, k, m, a);
            if (k == K_STR)
                strTemps[nstr++] = m;
        }
        code_->loadAddr(R_AX, m);
        if (farArg) {
            code_->pushDS();
            bytes += 2;
        }
        code_->push(R_AX);
        bytes += 2;
    }
    keepBase_ = keep;
    int rk = p->kind == SK_FUNCTION ? kindOf(p->type) : -1;
    if (rk == K_BAD) {
        rk = -1;                            /* a record: nothing in AX */
        if (isCdecl) {
            unsupported(line, col, "records returned by CDECL functions");
            return;
        }
    }
    if (memResult(p))
        callResult_ = tempMem(sema_.typeSize(p->type), false);
    if (memResult(p) && !isCdecl) {
        /* the address of the result: a hidden last argument */
        code_->loadAddr(R_AX, callResult_);
        code_->push(R_AX);
        bytes += 2;
    }
    if (self) {
        code_->pushMem(*self);
        bytes += 2;
    }
    if (self && overridden) {
        /* the method of the object's own class: see classEnd() */
        if (fpDirty_) {
            code_->fwait();
            fpDirty_ = false;
        }
        unsigned at = 0u - 4 * p->number;
        code_->movRegMem(R_BX, *self);
        code_->ensure(8);
        code_->byte(0x8B);                  /* mov bx, [bx] */
        code_->byte(0x1F);
        code_->byte(0xFF);                  /* call far [bx - 4 * number] */
        code_->byte(0x9F);
        code_->word(at & 0xFFFFu);
    } else {
        char name[96];
        publicName(p, name, sizeof name);
        callRt(name);
    }
    if (isCdecl && bytes)
        code_->aluRegImm(A_ADD, R_SP, (int)bytes);
    if (isCdecl && rk >= 0 && onFpu(rk)) {
        /* AX = the near address of the result, in the callee's data (it
           may be overwritten by the next call) */
        Mem r;
        r.base = Mem::BX;
        r.seg = 0;
        r.disp = 0;
        r.off = 0;
        code_->movRegReg(R_BX, R_AX);
        copyWords(callResult_, r, kindSize(rk));
    }
    if (nstr || ncopies) {
        if (rk == K_LONG)
            code_->push(R_DX);
        if (rk >= 0)
            code_->push(R_AX);
        for (int i = 0; i < ncopies; ++i) {
            /* element = copy (the array may have moved: the descriptor is
               read again) */
            CopyBack &c = copies[i];
            if (c.fix) {
                fixBack(c);
                continue;
            }
            if (c.size) {                   /* a record */
                pushFarMem(c.tmp);
                code_->movRegImm(R_AX, c.size);
                code_->push(R_AX);
                pushFarMem(elemAgain(c));
                code_->movRegImm(R_AX, c.size);
                code_->push(R_AX);
                callRt("B$ASSN");
                continue;
            }
            Mem m = elemAgain(c);
            if (c.k == K_OBJ) {
                code_->pushMem(c.tmp);
                pushFarMem(m);
                callRt("B$OBJS");
            } else if (c.k == K_STR) {
                code_->leaRegMem(R_CX, m);
                code_->loadAddr(R_AX, c.tmp);
                code_->push(R_AX);
                code_->push(R_CX);
                callRt("B$SASS");
                code_->loadAddr(R_AX, c.tmp);
                code_->push(R_AX);
                callRt("B$STDL");
            } else {
                /* es:[bx] stays valid: no call in between */
                copyWords(m, c.tmp, kindSize(c.k));
            }
        }
        for (int i = 0; i < nstr; ++i) {
            code_->loadAddr(R_AX, strTemps[i]);
            code_->push(R_AX);
            callRt("B$STDL");
        }
        if (rk >= 0)
            code_->pop(R_AX);
        if (rk == K_LONG)
            code_->pop(R_DX);
    }
}

/*
 * A fixed-length string argument (any parameter type, as BC 7.1): copied
 * to a temporary string with B$ASSN, whose address is passed (pushed
 * here); fixBack() copies it back after the call and frees it. The
 * address of an element is kept for the copy back (relative to the data
 * for a dynamic array, which may move).
 */
bool CodeGen::fixArg(Expr *a, CopyBack *copies, int &ncopies, int max,
                     bool farAddr)
{
    if (ncopies >= max) {
        unsupported(a, "this many array elements as arguments");
        return false;
    }
    CopyBack &c = copies[ncopies++];
    memset(&c, 0, sizeof c);
    c.var = a;
    c.fix = a->type.arg;
    c.k = K_STR;
    c.tmp = tempMem(4, false);
    Expr *index = 0;
    int off = 0;
    ArrInfo *arr = elemArray(a, &index, &off);
    Mem m;
    if (arr && !arr->isStatic) {
        c.arr = arr;
        c.elem = index;
        c.off = off;
        if (!elemSave(c, m))
            return false;
        pushFarMem(m);
    } else if (!stable(a)) {
        if (!lval(a, m))
            return false;
        c.rel = tempMem(2, false);
        code_->loadAddr(R_AX, m);
        code_->movMemReg(c.rel, R_AX);
        c.saved = true;
        code_->pushDS();
        code_->push(R_AX);
    } else {
        if (!lval(a, m))
            return false;
        pushFarMem(m);
    }
    code_->movRegImm(R_AX, c.fix);
    code_->push(R_AX);
    code_->pushDS();
    code_->loadAddr(R_AX, c.tmp);
    code_->push(R_AX);
    code_->aluRegReg(A_XOR, R_AX, R_AX);
    code_->push(R_AX);
    callRt("B$ASSN");
    code_->loadAddr(R_AX, c.tmp);
    if (farAddr)
        code_->pushDS();
    code_->push(R_AX);
    return true;
}

void CodeGen::fixBack(CopyBack &c)
{
    code_->pushDS();
    code_->loadAddr(R_AX, c.tmp);
    code_->push(R_AX);
    code_->aluRegReg(A_XOR, R_AX, R_AX);
    code_->push(R_AX);
    if (c.arr) {
        pushFarMem(elemAgain(c));
    } else if (c.saved) {
        code_->movRegMem(R_AX, c.rel);
        code_->pushDS();
        code_->push(R_AX);
    } else {
        Mem m;
        if (!lval(c.var, m))
            return;
        pushFarMem(m);
    }
    code_->movRegImm(R_AX, c.fix);
    code_->push(R_AX);
    callRt("B$ASSN");
    code_->loadAddr(R_AX, c.tmp);
    code_->push(R_AX);
    callRt("B$STDL");
}

} // namespace b16
