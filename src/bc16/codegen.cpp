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

static const char LIBRARY[] = "bcl71enr";

/* Words of a 32-bit value */
static unsigned lo16(long n)
{
    return (unsigned)(n & 0xFFFFL);
}

static unsigned hi16(long n)
{
    return (unsigned)((n >> 16) & 0xFFFFL);
}

CodeGen::CodeGen(Diag &diag, Sema &sema, OmfOut &out)
    : diag_(diag), sema_(sema), w_(new OmfWriter(out)), code_(0), ok_(true),
      dataSize_(DATA_RESERVED), cnSize_(0), empty_(-1), externs_(0),
      nexterns_(0), nblocks_(0), fns_(0), aliases_(0), proc_(0),
      procStatic_(false), frame_(0), frameSite_(0), procExit_(0),
      procAfter_(0), paramBytes_(0), nfree_(0), nerase_(0), fn_(0),
      fnExit_(0), fnAfter_(0), arrays_(0), optionBase_(0), dsSize_(0),
      commonSize_(0), blocks2_(0), lnVars_(0), lnDgroup_(0), fdepth_(0),
      fpDirty_(false), fidrqq_(false), nhoist_(0), errMode_(ERR_NONE),
      evMode_(EV_NONE), evCheck_(0), codeStart_(0), evPending_(false),
      evOff_(false),
      curLine_(0), entries_(0), lastEntries_(0)
{
    memset(&result_, 0, sizeof result_);
    memset(&callResult_, 0, sizeof callResult_);
    code_ = new CodeBuf(*w_, SEG_CODE, GRP_DGROUP);
    for (int i = 0; i < LABEL_BUCKETS; ++i)
        labels_[i] = 0;
}

CodeGen::~CodeGen()
{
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
    w_->defaultLibrary(LIBRARY);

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
}

/*
 * The 30h bytes at the start of the code segment, which the runtime reads:
 * "bl", the module name (8 characters), then the DGROUP offsets of BC_DS+2,
 * BC_DATA, BC_FT, COMMON and BC_CN, the size of the temporaries of the
 * module level (0: none), and FFFFh, 1084h.
 */
void CodeGen::moduleHeader(const char *name)
{
    bool plain = errMode_ == ERR_NONE && evMode_ == EV_NONE;
    code_->byte('b');
    code_->byte(plain ? 'l' : 'm');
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
    for (int i = 0x24; i < 0x2C; i += 2)
        code_->word(0);
    code_->word(0xFFFF);                    /* 2Ch */
    /* 2Eh: flags: 1000h without /E, /X, /V, /W; 800h: /V or /W, 400h: /V,
       40h: /E, 20h: /X. The second byte of the header is then 'm'. */
    unsigned flags = 0x84;
    if (errMode_ != ERR_NONE)
        flags |= 0x40;
    if (errMode_ == ERR_X)
        flags |= 0x20;
    if (evMode_ != EV_NONE)
        flags |= 0x800;
    if (evMode_ == EV_V)
        flags |= 0x400;
    if (plain)
        flags |= 0x1000;
    code_->word(flags);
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

/* A string constant in BC_CN: its descriptor, then its text. */
void CodeGen::callRt(const char *name)
{
    if (fpDirty_) {
        code_->fwait();
        fpDirty_ = false;
    }
    code_->callFar(ext(name));
}

unsigned CodeGen::strConst(const char *text, unsigned len)
{
    unsigned off = cnSize_;
    unsigned char d[2];
    d[0] = (unsigned char)(len & 0xFF);
    d[1] = (unsigned char)(len >> 8);
    w_->data(SEG_CN, off, d, 2);
    OmfFixup f;
    f.loc = OMF_LOC_OFFSET;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = GRP_DGROUP;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = SEG_CN;
    f.displacement = (long)(off + 4);
    d[0] = d[1] = 0;
    w_->data(SEG_CN, off + 2, d, 2, &f);
    if (len)
        w_->data(SEG_CN, off + 4, text, len);
    unsigned size = 4 + len;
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

/* BP offset of parameter i of p: the last one is at [bp+6]. */
unsigned CodeGen::paramOffset(const Symbol *p, unsigned i) const
{
    /* a SINGLE... FUNCTION: the address of its result is at [bp+6] */
    unsigned off = p->kind == SK_FUNCTION && onFpu(kindOf(p->type)) ? 8 : 6;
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
            m.base = (p.flags & DF_BYVAL) ? Mem::BP : Mem::PARAM;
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
            if ((s->flags & SYF_LOCAL) && proc_ && !procStatic_)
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
        if (errMode_ != ERR_NONE) {
            /* The statement table, which the runtime reads to find the
               statement of an error (RESUME, RESUME NEXT) and its line
               (ERL): pairs (code offset, line number), then 0. With /X,
               one entry per statement and the last line number seen;
               with /E, the line numbers only. Its offset is at 0Ah. */
            code_->patchWord(0x0A, code_->pc());
            for (EntryBlock *b = entries_; b; b = b->next)
                for (unsigned i = 0; i < b->n; ++i) {
                    code_->word(b->e[i].pc);
                    code_->word(b->e[i].line);
                }
            code_->word(0);
        }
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
    if (errMode_ == ERR_X && s->kind != S_LABEL)
        stmtEntry(curLine_);
    switch (s->kind) {
    case S_LABEL: {
        /* /W: a check at each label (not at the start of the program),
           after it: a jump to the label checks too */
        bool check = evMode_ == EV_W && !evOff_ && code_->pc() != codeStart_;
        code_->bind(basicLabel(s->name));
        if (errMode_ != ERR_NONE && s->name[0] >= '0' && s->name[0] <= '9') {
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
    /* a DIM that allocates (dynamic arrays) is a statement too */
    if (s->kind == S_DIM && evMode_ == EV_V && code_->pc() != pc0)
        evAfter = true;
    if (evAfter && active())
        evMark();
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
    int k = kindOf(s->a->type);
    if (k == K_BAD) {
        unsupported(s->a, typeName(s->a->type.base));
        return;
    }
    Symbol *t = s->a->sym;
    if (t && proc_ && t == proc_ && t->kind == SK_FUNCTION) {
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
    if (!varMem(s->a, var))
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
    bool isCall = (e->kind == E_VAR || e->kind == E_INDEX) && e->sym &&
                  (e->sym->kind == SK_FUNCTION || e->sym->kind == SK_DEFFN);
    if (!isCall) {
        switch (e->kind) {
        case E_BINARY:
            hoistCalls(e->a);
            hoistCalls(e->b);
            break;
        case E_UNARY:
        case E_PAREN:
        case E_FIELD:
            hoistCalls(e->a);
            break;
        case E_BUILTIN:
        case E_INDEX:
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
    if (k == K_BAD) {
        unsupported(e, typeName(e->type.base));
        return;
    }
    Mem t;
    if (e->sym->kind == SK_FUNCTION) {
        call(e->sym, e->args, e->line, e->col);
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
    if (e->hoist) {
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
    if ((e->kind == E_VAR || e->kind == E_INDEX) && e->sym &&
        (e->sym->kind == SK_FUNCTION || e->sym->kind == SK_DEFFN)) {
        if (e->sym->kind == SK_FUNCTION) {
            call(e->sym, e->args, e->line, e->col);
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
        }
        return;
    case E_BINARY:
        binary(e, k);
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
        break;
    case T_MINUS:
        alu(A_SUB, o, false);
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
        break;
    case T_MINUS:
        alu(A_SUB, o, false);
        alu(A_SBB, o, true);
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
    if (e->kind == E_BINARY && e->kw == KW_NONE && e->op >= T_EQ &&
        e->op <= T_GE) {
        int ck = compare(e);
        int cc = relCond(e->op, unsignedCmp(ck));
        code_->jcc(jumpIf ? cc : cc ^ 1, label);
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
        if (a1->kind == E_VAR && a1->sym && a1->sym->kind == SK_VAR) {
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
        callRt(e->kw == KW_MKS_S ? "B$FMKS" : "B$FMSF");
        return;
    case KW_MKD_S:
    case KW_MKDMBF_S:
        pushValue(a1, K_DBL);
        callRt(e->kw == KW_MKD_S ? "B$FMKD" : "B$FMDF");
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
        value(a1, K_INT);
        code_->movRegReg(R_DX, R_AX);
        code_->ensure(4);
        code_->byte(0xEC);
        code_->byte(0x32);
        code_->byte(0xE4);
        return;
    case KW_PEEK:
        /* mov bx, address / mov es, b$seg / mov bl, es:[bx] / xor bh, bh /
           mov ax, bx */
        value(a1, K_INT);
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
        } else {
            code_->aluRegReg(A_OR, R_DX, R_DX);
            unsigned site = code_->jccShort(CC_GE);
            code_->group3Reg(G3_NEG, R_AX);
            code_->aluRegImm(A_ADC, R_DX, 0);
            code_->group3Reg(G3_NEG, R_DX);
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
        callRt(e->kw == KW_CVS ? "B$FCVS" : e->kw == KW_CVD ? "B$FCVD" :
               e->kw == KW_CVC ? "B$FCVC" : e->kw == KW_CVSMBF ? "B$MCVS"
                                                             : "B$MCVD");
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
    char up[48];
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
        if (rk == K_BAD) {
            unsupported(s->line, s->col, typeName(p->type.base));
            return;
        }
    }
    if (onFpu(rk))
        paramBytes_ += 2;               /* the address of the result */
    proc_ = p;
    procStatic_ = (p->flags & SYF_STATIC) != 0;
    frame_ = 0;
    nfree_ = 0;
    nerase_ = 0;
    procAfter_ = code_->newLabel();
    procExit_ = code_->newLabel();
    code_->jmp(procAfter_);
    char name[64];
    publicName(p, name, sizeof name);
    code_->flush();
    w_->publicSym(name, 0, SEG_CODE, code_->pc());
    code_->movRegImm(R_CX, 0);
    frameSite_ = code_->pc() - 2;
    callRt(procStatic_ ? "B$ENSA" : "B$ENRA");
    if (s->kind == S_FUNCTION && onFpu(rk)) {
        /* the result: where the hidden last argument points */
        result_.base = Mem::PARAM;
        result_.seg = 0;
        result_.disp = 6;
        result_.off = 0;
    } else if (s->kind == S_FUNCTION) {
        /* the result: the first local, not freed at the exit */
        unsigned size = kindSize(rk);
        if (procStatic_)
            result_ = dataMem(temp(size));
        else
            result_ = frameMem(size, false);
    }
}

void CodeGen::endProc(Stmt *s)
{
    if (!proc_) {
        internal(s->line, s->col);
        return;
    }
    code_->bind(procExit_);
    for (int i = 0; i < nerase_; ++i) {
        Mem m;
        m.base = Mem::BP;
        m.seg = 0;
        m.disp = erase_[i];
        m.off = 0;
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
    if (s->kind == S_END_FUNCTION)
        loadResult(kindOf(proc_->type), result_);
    callRt("B$EXSA");
    code_->retFar(paramBytes_);
    code_->patchWord(frameSite_, frame_);
    code_->bind(procAfter_);
    endArrays();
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
    callRt("B$ENFA");
    fn_ = info;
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
    int rk = kindOf(fn_->fn->type);
    if (isFloat(rk)) {
        fpLoad(fn_->result, rk);                    /* returned in ST0 */
        --fdepth_;
    } else if (rk != K_CY) {
        loadResult(rk, fn_->result);
    }
    callRt("B$EXFA");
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
 *   - BYVAL: its value;
 *   - a variable of the parameter's type: its address (SEG: DS first);
 *   - anything else: its value is copied to a temporary, whose address
 *     is passed; string temporaries are freed after the call.
 * Without a parameter list (a CALL to an undeclared SUB, AS ANY), the
 * argument's own type is used. farAddr (CALLS) and SEG parameters: each
 * address is far (DS first); an element of a dynamic numeric array or
 * of records is then passed as its own far address, without a copy
 * (BC 7.1).
 */
void CodeGen::call(Symbol *p, Expr *args, int line, int col, bool farAddr)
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
    for (int j = 0; j < n && active(); ++j) {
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
        if (q && (q->flags & DF_BYVAL)) {
            if (k != K_INT && k != K_LONG && !onFpu(k)) {
                unsupported(a, typeName(t.base));
                return;
            }
            pushValue(a, k);
            bytes += kindSize(k);
            continue;
        }
        bool farArg = farAddr || (q && (q->flags & DF_SEG));
        if (fixVar(a)) {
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
        if (exact && a->kind == E_VAR && a->sym && a->sym->kind == SK_VAR) {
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
            if (ka == K_BAD) {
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
            c.rel = tempMem(2, false);
            c.tmp = tempMem(kindSize(ka), false);
            bool dyn;
            if (!elemRel(index, arr, m, dyn))
                return;
            code_->movMemReg(c.rel, R_BX);
            m = elemFinish(arr, off);
            if (ka == K_STR) {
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
            m = tempMem(kindSize(k), false);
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
    int rk = p->kind == SK_FUNCTION ? kindOf(p->type) : -1;
    if (rk >= 0 && onFpu(rk))
        callResult_ = tempMem(kindSize(rk), false);
    if (rk >= 0 && onFpu(rk) && !isCdecl) {
        /* the address of the result: a hidden last argument */
        code_->loadAddr(R_AX, callResult_);
        code_->push(R_AX);
        bytes += 2;
    }
    char name[64];
    publicName(p, name, sizeof name);
    callRt(name);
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
            code_->movRegMem(R_BX, c.rel);
            Mem m = elemFinish(c.arr, c.off);
            if (c.k == K_STR) {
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
        bool dyn;
        if (!elemRel(index, arr, m, dyn))
            return false;
        c.rel = tempMem(2, false);
        code_->movMemReg(c.rel, R_BX);
        c.arr = arr;
        c.elem = index;
        c.off = off;
        pushFarMem(elemFinish(arr, off));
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
        code_->movRegMem(R_BX, c.rel);
        pushFarMem(elemFinish(c.arr, c.off));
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

/* ---------------------------------------------------------------- */
/* Arrays                                                             */
/* ---------------------------------------------------------------- */

CodeGen::ArrInfo *CodeGen::newArr(Symbol *s, int dims)
{
    if (dims > MAX_DIMS) {
        unsupported(0, 0, "arrays of more than 8 dimensions");
        return 0;
    }
    unsigned elem = sema_.typeSize(s->type);
    if (!elem) {
        unsupported(0, 0, typeName(s->type.base));
        return 0;
    }
    ArrInfo *a = (ArrInfo *)malloc(sizeof(ArrInfo));
    if (!a) {
        diag_.report(0, 0, D_OUT_OF_MEMORY);
        ok_ = false;
        return 0;
    }
    memset(a, 0, sizeof *a);
    a->sym = s;
    a->dims = (unsigned char)dims;
    a->elem = elem;
    a->isString = s->type.base == TB_STRING;
    a->seg = SEG_DATA;
    a->cnDesc = -1;
    a->local = (proc_ || fn_) &&
               (s->flags & (SYF_LOCAL | SYF_PARAM | SYF_STATIC)) != 0;
    a->next = arrays_;
    arrays_ = a;
    return a;
}

/* Forgets the arrays of the procedure that ends (their symbols go). */
void CodeGen::endArrays()
{
    ArrInfo **pp = &arrays_;
    while (*pp) {
        ArrInfo *a = *pp;
        if (a->local) {
            *pp = a->next;
            free(a);
        } else {
            pp = &a->next;
        }
    }
}

/*
 * The array of symbol s: as DIM made it, or an array parameter, or an
 * array used without DIM (static, bounds OPTION BASE TO 10).
 */
CodeGen::ArrInfo *CodeGen::arrInfo(Symbol *s, const Expr *at)
{
    for (ArrInfo *a = arrays_; a; a = a->next)
        if (a->sym == s)
            return a;
    if (s->flags & SYF_PARAM) {
        if (!proc_ || s->number >= proc_->count) {
            internal(at->line, at->col);
            return 0;
        }
        ArrInfo *a = newArr(s, s->dims);
        if (!a)
            return 0;
        a->desc.base = Mem::PARAM;
        a->desc.seg = 0;
        a->desc.disp = (int)paramOffset(proc_, s->number);
        a->desc.off = 0;
        return a;
    }
    if (s->flags & SYF_IMPLICIT) {
        ArrInfo *a = newArr(s, s->dims);
        if (!a)
            return 0;
        a->isStatic = true;
        for (int i = 0; i < a->dims; ++i) {
            a->lb[i] = optionBase_;
            a->cnt[i] = (unsigned)(11 - optionBase_);
        }
        return a;
    }
    unsupported(at, "arrays used before their DIM");
    return 0;
}

/* Allocates the data of a static array at size (in segment seg). */
bool CodeGen::placeStatic(ArrInfo *a, unsigned seg, unsigned &size)
{
    if (a->placed)
        return true;
    unsigned long total = a->elem;
    for (int i = 0; i < a->dims; ++i)
        total *= a->cnt[i];
    size = (size + 1) & ~1u;
    if (total > 0xFFF0UL || (unsigned long)size + total > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
        return false;
    }
    a->seg = seg;
    a->data = size;
    a->placed = true;
    size = (unsigned)(size + total);
    return true;
}

/* Element (0, 0, ...) of a static array, as an offset (16 bits) */
static unsigned adjusted(unsigned data, const long *lb, const unsigned *cnt,
                         int dims, unsigned elem)
{
    long idx = 0, stride = 1;
    for (int i = 0; i < dims; ++i) {
        idx += lb[i] * stride;
        stride *= (long)cnt[i];
    }
    return (unsigned)(((long)data - idx * (long)elem) & 0xFFFFL);
}

static void putWord(unsigned char *p, long v)
{
    p[0] = (unsigned char)(v & 0xFF);
    p[1] = (unsigned char)((v >> 8) & 0xFF);
}

/* The descriptor of a static array, in BC_CN (written once) */
long CodeGen::staticDesc(ArrInfo *a)
{
    if (a->cnDesc >= 0)
        return a->cnDesc;
    if (!placeStatic(a, SEG_DATA, dataSize_))
        return -1;
    unsigned char d[BIG_DESC];
    unsigned size = 14 + 4 * a->dims;
    memset(d, 0, sizeof d);
    d[8] = a->dims;
    d[9] = (unsigned char)(0x40 | (a->isString ? 0x80 : 0));
    putWord(d + 0x0C, (long)a->elem);
    for (int i = 0; i < a->dims; ++i) {
        int j = a->dims - 1 - i;            /* from the last dimension */
        putWord(d + 0x0E + 4 * i, (long)a->cnt[j]);
        putWord(d + 0x10 + 4 * i, a->lb[j]);
    }
    unsigned off = cnSize_;
    OmfFixup f;
    f.loc = OMF_LOC_POINTER;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = GRP_DGROUP;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = a->seg;
    f.displacement = (long)a->data;
    w_->data(SEG_CN, off, d, 4, &f);
    w_->data(SEG_CN, off + 4, d + 4, 6);
    f.loc = OMF_LOC_OFFSET;
    f.displacement = (long)adjusted(a->data, a->lb, a->cnt, a->dims, a->elem);
    w_->data(SEG_CN, off + 0x0A, d + 0x0A, 2, &f);
    w_->data(SEG_CN, off + 0x0C, d + 0x0C, size - 0x0C);
    if ((unsigned long)off + size > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = off + size;
    a->cnDesc = (long)off;
    return a->cnDesc;
}

/* reg = near address of the descriptor (BX is used for a static one) */
void CodeGen::descAddr(ArrInfo *a, int reg)
{
    if (!a->isStatic) {
        code_->loadAddr(reg, a->desc);
        return;
    }
    long d = staticDesc(a);
    if (d < 0)
        return;
    /* As BC: the segment of the far pointer is set at run time too. */
    code_->movRegOffset(R_BX, SEG_CN, (unsigned)d);
    Mem m;
    m.base = Mem::BX;
    m.seg = 0;
    m.disp = 2;
    m.off = 0;
    code_->movMemSeg(m, S_DS);
    if (reg != R_BX)
        code_->movRegReg(reg, R_BX);
}

/* BX = AX * size */
void CodeGen::scale(unsigned size)
{
    int k = 0;
    while (k < 15 && (1u << k) < size)
        ++k;
    if ((1u << k) == size) {
        code_->movRegReg(R_BX, R_AX);
        code_->shlReg(R_BX, k);
        return;
    }
    code_->movRegImm(R_CX, size);
    code_->group3Reg(G3_IMUL, R_CX);
    code_->movRegReg(R_BX, R_AX);
}

/*
 * The element e (E_INDEX) of array a. Static array: m is the element
 * (no code when the subscripts are constants, else [bx + fixup]).
 * Dynamic array: BX = offset of the element from element (0, 0, ...),
 * dyn = true; elemFinish() adds the address of the data. Column-major
 * order, as BC: the first subscript varies fastest. No bounds check (BC
 * without /D).
 */
bool CodeGen::elemRel(Expr *e, ArrInfo *a, Mem &m, bool &dyn)
{
    Expr *sub[MAX_DIMS];
    int n = 0;
    for (Expr *x = e->args; x; x = x->next) {
        if (n >= MAX_DIMS) {
            unsupported(e, "arrays of more than 8 dimensions");
            return false;
        }
        sub[n++] = x;
    }
    if (!a->dims && !a->isStatic)
        a->dims = (unsigned char)n;         /* array parameter */
    if (n != a->dims || n == 0) {
        internal(e->line, e->col);
        return false;
    }
    dyn = !a->isStatic;
    if (a->isStatic) {
        if (!placeStatic(a, SEG_DATA, dataSize_))
            return false;
        long idx = 0, stride = 1;
        bool constant = true;
        for (int i = 0; i < n && constant; ++i) {
            long c;
            if (!intConst(sub[i], c))
                constant = false;
            else
                idx += (c - a->lb[i]) * stride;
            stride *= (long)a->cnt[i];
        }
        if (constant) {
            m.base = Mem::DATA;
            m.seg = a->seg;
            m.disp = (int)(unsigned)(((long)a->data + idx * (long)a->elem)
                                     & 0xFFFFL);
            m.off = 0;
            return true;
        }
    } else if (n == 1) {
        long c;
        if (intConst(sub[0], c)) {
            code_->movRegImm(R_BX, lo16(c * (long)a->elem));
            return true;
        }
    }
    /* AX = s1 + c1 * (s2 + c2 * (s3 ...)) */
    for (int i = 0; i < n - 1; ++i) {
        value(sub[i], K_INT);
        code_->push(R_AX);
    }
    value(sub[n - 1], K_INT);
    if (dyn && n > 1)
        code_->loadAddr(R_SI, a->desc);
    for (int i = n - 2; i >= 0; --i) {
        if (dyn) {
            Mem c;
            c.base = Mem::SI;
            c.seg = 0;
            c.disp = 0x0E + 4 * (n - 1 - i);
            c.off = 0;
            code_->group3Mem(G3_IMUL, c);
        } else {
            code_->movRegImm(R_CX, a->cnt[i]);
            code_->group3Reg(G3_IMUL, R_CX);
        }
        code_->pop(R_CX);
        code_->aluRegReg(A_ADD, R_AX, R_CX);
    }
    scale(a->elem);
    if (a->isStatic) {
        m.base = Mem::BX;
        m.seg = a->seg;
        m.disp = (int)adjusted(a->data, a->lb, a->cnt, a->dims, a->elem);
        m.off = 0;
    }
    return true;
}

/* BX += offset of element (0, 0, ...); far arrays: ES = their segment */
Mem CodeGen::elemFinish(ArrInfo *a, int off)
{
    code_->loadAddr(R_SI, a->desc);
    Mem d;
    d.base = Mem::SI;
    d.seg = 0;
    d.disp = 0x0A;
    d.off = 0;
    code_->aluRegMem(A_ADD, R_BX, d);
    Mem m;
    m.base = a->isString ? Mem::BX : Mem::ESBX;
    m.seg = 0;
    m.disp = off;
    m.off = 0;
    if (!a->isString) {
        d.disp = 2;
        code_->movSegMem(S_ES, d);
    }
    return m;
}

/* e is an element of an array (or a record element of one): the array,
   the E_INDEX and the record element offset. */
CodeGen::ArrInfo *CodeGen::elemArray(Expr *e, Expr **index, int *off)
{
    int o = 0;
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT)) {
        o += (int)e->ival;
        e = e->a;
    }
    if (e->kind != E_INDEX || !e->args || !e->sym ||
        e->sym->kind != SK_ARRAY)
        return 0;
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return 0;
    *index = e;
    *off = o;
    return a;
}

/* A string operand that is only an address: a constant, a variable, a
   constant element of a static array (no temporary, no call) */
bool CodeGen::simpleStr(Expr *e)
{
    Value v;
    while (e->kind == E_PAREN)
        e = e->a;
    if (sema_.constant(e, v))
        return v.type == TB_STRING;
    if (e->type.base != TB_STRING || e->hoist || !e->sym ||
        (e->kind != E_VAR && e->kind != E_INDEX))
        return false;
    if (e->sym->kind != SK_VAR && e->sym->kind != SK_ARRAY)
        return false;
    return stable(e);
}

/* No code is needed to address e (a variable, a constant element). */
bool CodeGen::stable(const Expr *e)
{
    while (e->kind == E_FIELD && (e->flags & EF_ELEMENT))
        e = e->a;
    if (e->kind != E_INDEX)
        return true;
    if (!e->args || !e->sym || e->sym->kind != SK_ARRAY)
        return true;                        /* reported by lval() */
    ArrInfo *a = 0;
    for (ArrInfo *x = arrays_; x; x = x->next)
        if (x->sym == e->sym)
            a = x;
    if (!a || !a->isStatic)
        return false;
    for (Expr *s = e->args; s; s = s->next) {
        long c;
        if (!intConst(s, c))
            return false;
    }
    return true;
}

bool CodeGen::lval(Expr *e, Mem &m)
{
    Expr *index;
    int off;
    if (e->kind == E_FIELD && (e->flags & EF_ELEMENT)) {
        ArrInfo *a = elemArray(e, &index, &off);
        if (a) {
            bool dyn;
            if (!elemRel(index, a, m, dyn))
                return false;
            m = dyn ? elemFinish(a, off) : memPlus(m, off);
            return true;
        }
        if (!active())
            return false;
        /* a record element of a scalar record variable */
        Expr *b = e;
        off = 0;
        while (b->kind == E_FIELD && (b->flags & EF_ELEMENT)) {
            off += (int)b->ival;
            b = b->a;
        }
        if (!varMem(b, m))
            return false;
        m = memPlus(m, off);
        return true;
    }
    if (e->kind == E_INDEX && e->args && e->sym && e->sym->kind == SK_ARRAY) {
        ArrInfo *a = arrInfo(e->sym, e);
        if (!a)
            return false;
        bool dyn;
        if (!elemRel(e, a, m, dyn))
            return false;
        if (dyn)
            m = elemFinish(a, 0);
        return true;
    }
    return varMem(e, m);
}

/* target = v, target being an element that needs code to address */
void CodeGen::storeVolatile(Expr *target, int k, Expr *v)
{
    Mem m;
    long n;
    Value c;
    if (onFpu(k) && numConst(v, c)) {
        unsigned short w[4];
        constWords(c, k, w);
        if (!lval(target, m))
            return;
        for (unsigned i = 0; i < kindSize(k) / 2; ++i)
            code_->movMemImm(memPlus(m, 2 * (int)i), w[i]);
        return;
    }
    int kv = kindOf(v->type);
    if (onFpu(k) || ((k == K_INT || k == K_LONG) && isFloat(kv) &&
                     !intConst(v, n))) {
        /* the value first (ST0 or the CPU stack), then the element */
        value(v, onFpu(k) ? k : kv);
        if (!lval(target, m))
            return;
        fpStore(m, k);
        return;
    }
    if (k != K_STR && intConst(v, n)) {
        if (!lval(target, m))
            return;
        n = fistp16(n, k);
        code_->movMemImm(m, lo16(n));
        if (k == K_LONG)
            code_->movMemImm(memPlus(m, 2), hi16(n));
        return;
    }
    value(v, k);
    if (k == K_STR) {
        /* B$SASS(source, element) */
        code_->push(R_AX);
        if (!lval(target, m))
            return;
        code_->loadAddr(R_AX, m);
        code_->push(R_AX);
        callRt("B$SASS");
        return;
    }
    if (k == K_LONG)
        code_->push(R_DX);
    code_->push(R_AX);
    if (!lval(target, m))
        return;
    code_->pop(R_AX);
    code_->movMemReg(m, R_AX);
    if (k == K_LONG) {
        code_->pop(R_DX);
        code_->movMemReg(memPlus(m, 2), R_DX);
    }
}

/*
 * DIM / REDIM. A static array only records its bounds (its data is
 * allocated when first used, or by COMMON). A dynamic one is allocated
 * now: B$DDIM (B$RDIM for REDIM, B$RDMP for REDIM PRESERVE) with, for
 * each dimension, its lower and upper bounds, then the element size, the
 * number of dimensions + flags << 8 (01h far, 80h string) and the
 * address of the descriptor.
 */
void CodeGen::dimStmt(Stmt *s)
{
    bool redim = s->kw == KW_REDIM;
    for (Expr *d = s->list; d && active(); d = d->next) {
        Symbol *sym = d->sym;
        if (!sym) {
            internal(d->line, d->col);
            return;
        }
        if (!d->args)
            continue;                       /* allocated when first used */
        int n = 0;
        for (Expr *b = d->args; b; b = b->next)
            ++n;
        ArrInfo *a = 0;
        for (ArrInfo *x = arrays_; x; x = x->next)
            if (x->sym == sym)
                a = x;
        if (!a && (sym->flags & SYF_PARAM)) {
            a = arrInfo(sym, d);            /* the caller's descriptor */
            if (!a)
                return;
        }
        if (!a) {
            a = newArr(sym, n);
            if (!a)
                return;
            a->isStatic = !redim && !(sym->flags & SYF_DYNAMIC);
            if (a->isStatic) {
                int i = 0;
                unsigned long total = a->elem;
                for (Expr *b = d->args; b; b = b->next, ++i) {
                    Expr *lo = b->kind == E_RANGE ? b->a : 0;
                    Expr *hi = b->kind == E_RANGE ? b->b : b;
                    long l = optionBase_, h;
                    if ((lo && !intConst(lo, l)) || !intConst(hi, h)) {
                        internal(d->line, d->col);
                        return;
                    }
                    if (h < l || h - l + 1 > 0x7FFFL) {
                        unsupported(d, "this array size");
                        return;
                    }
                    a->lb[i] = l;
                    a->cnt[i] = (unsigned)(h - l + 1);
                    total *= a->cnt[i];
                    if (total > 0xFFF0UL) {
                        unsupported(d, "arrays over 64 KB");
                        return;
                    }
                }
                continue;
            }
            unsigned size = 14 + 4 * (unsigned)n;
            if (proc_ && !procStatic_ && (sym->flags & SYF_LOCAL)) {
                if (nerase_ >= MAX_FREE) {
                    unsupported(d, "this many local arrays");
                    return;
                }
                a->desc = frameMem(size, false);
                erase_[nerase_++] = a->desc.disp;
            } else {
                a->desc = dataMem(temp(size));
            }
        } else if (a->isStatic) {
            internal(d->line, d->col);
            return;
        } else if (!a->dims) {
            a->dims = (unsigned char)n;     /* COMMON A() */
        }
        for (Expr *b = d->args; b && active(); b = b->next) {
            Expr *lo = b->kind == E_RANGE ? b->a : 0;
            Expr *hi = b->kind == E_RANGE ? b->b : b;
            if (lo)
                value(lo, K_INT);
            else
                loadImm(optionBase_, K_INT);
            code_->push(R_AX);
            value(hi, K_INT);
            code_->push(R_AX);
        }
        code_->movRegImm(R_AX, a->elem);
        code_->push(R_AX);
        code_->movRegImm(R_AX, (a->isString ? 0x8000u : 0x0100u) |
                                   (unsigned)n);
        code_->push(R_AX);
        code_->loadAddr(R_AX, a->desc);
        code_->push(R_AX);
        callRt(!redim ? "B$DDIM" : (s->flags & SF_PRESERVE) ? "B$RDMP"
                                                            : "B$RDIM");
    }
}

/* ERASE: B$ERAS(descriptor) clears a static array, frees a dynamic one */
void CodeGen::eraseStmt(Stmt *s)
{
    for (Expr *e = s->list; e && active(); e = e->next) {
        if (!e->sym || e->sym->kind != SK_ARRAY) {
            internal(e->line, e->col);
            return;
        }
        ArrInfo *a = arrInfo(e->sym, e);
        if (!a)
            return;
        descAddr(a, R_BX);
        code_->push(R_BX);
        callRt("B$ERAS");
    }
}

/* A(): the address of the descriptor */
void CodeGen::wholeArray(Expr *e)
{
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return;
    descAddr(a, R_BX);
    code_->push(R_BX);
}

/* LBOUND / UBOUND(A [, dimension]): constant for a static array, else
   B$LBND / B$UBND(descriptor, dimension). */
void CodeGen::boundFn(Expr *e, bool upper)
{
    Expr *arr = e->args;
    Expr *dim = arr ? arr->next : 0;
    if (!arr || !arr->sym || arr->sym->kind != SK_ARRAY) {
        internal(e->line, e->col);
        return;
    }
    ArrInfo *a = arrInfo(arr->sym, arr);
    if (!a)
        return;
    long d = 1;
    if (a->isStatic && (!dim || intConst(dim, d)) && d >= 1 && d <= a->dims) {
        long lb = a->lb[d - 1];
        code_->movRegImm(R_AX, lo16(upper ? lb + (long)a->cnt[d - 1] - 1
                                          : lb));
        return;
    }
    descAddr(a, R_BX);
    code_->push(R_BX);
    if (dim)
        value(dim, K_INT);
    else
        code_->movRegImm(R_AX, 1);
    code_->push(R_AX);
    callRt(upper ? "B$UBND" : "B$LBND");
}

/* ---------------------------------------------------------------- */
/* DATA, READ, RESTORE, INPUT                                         */
/* ---------------------------------------------------------------- */

/*
 * DATA: a NOP marks its place in the code; BC_DS gets the offset of that
 * NOP, the text of the statement and a 0. RESTORE label finds the first
 * DATA at or after the label's offset.
 */
void CodeGen::dataStmt(Stmt *s)
{
    unsigned at = code_->pc();
    code_->nop();
    const char *text = s->name ? s->name : "";
    unsigned len = (unsigned)strlen(text);
    unsigned char w[2];
    w[0] = (unsigned char)(at & 0xFF);
    w[1] = (unsigned char)(at >> 8);
    w_->data(SEG_DS, dsSize_, w, 2);
    if (len)
        w_->data(SEG_DS, dsSize_ + 2, text, len);
    w[0] = 0;
    w_->data(SEG_DS, dsSize_ + 2 + len, w, 1);
    if ((unsigned long)dsSize_ + len + 6 > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    dsSize_ += len + 3;
}

/* Pushes the far address of variable e (for B$RDxx, B$LNIN) */
bool CodeGen::pushFar(Expr *e)
{
    Mem m;
    if (!lval(e, m))
        return false;
    pushFarMem(m);
    return true;
}

/* A fixed-length string variable or element (not an expression) */
bool CodeGen::fixVar(const Expr *e) const
{
    return e && e->type.base == TB_FIXSTR && !e->hoist &&
           (e->kind == E_VAR || e->kind == E_INDEX || e->kind == E_FIELD);
}

/* The source of B$ASSN: far address and length of a fixed-length string,
   or DS, the descriptor of the string value and 0 */
void CodeGen::pushStrRef(Expr *e)
{
    if (fixVar(e)) {
        if (!pushFar(e))
            return;
        code_->movRegImm(R_AX, e->type.arg);
    } else {
        value(e, K_STR);
        code_->pushDS();
        code_->push(R_AX);
        code_->aluRegReg(A_XOR, R_AX, R_AX);
    }
    code_->push(R_AX);
}

void CodeGen::pushFarMem(Mem m)
{
    if (m.base == Mem::ESBX) {
        if (m.disp) {
            Mem b = m;
            b.base = Mem::BX;
            code_->leaRegMem(R_BX, b);
        }
        code_->pushES();
    } else {
        code_->loadAddr(R_BX, m);
        code_->pushDS();
    }
    code_->push(R_BX);
}

/* Reads one item (READ, or after B$INPP) into variable e */
bool CodeGen::readItem(Expr *e)
{
    const char *rt;
    switch (e->type.base) {
    case TB_INTEGER:  rt = "B$RDI2"; break;
    case TB_LONG:     rt = "B$RDI4"; break;
    case TB_SINGLE:   rt = "B$RDR4"; break;
    case TB_DOUBLE:   rt = "B$RDR8"; break;
    case TB_CURRENCY: rt = "B$RDCY"; break;
    case TB_STRING:
    case TB_FIXSTR:   rt = "B$RDSD"; break;
    default:
        unsupported(e, typeName(e->type.base));
        return false;
    }
    if (!pushFar(e))
        return false;
    if (e->type.base == TB_STRING || e->type.base == TB_FIXSTR) {
        /* the length: 0 for a variable-length string */
        code_->movRegImm(R_AX, e->type.base == TB_FIXSTR ? e->type.arg : 0);
        code_->push(R_AX);
    }
    callRt(rt);
    return true;
}

void CodeGen::readStmt(Stmt *s)
{
    for (Expr *e = s->list; e && active(); e = e->next)
        if (!readItem(e))
            return;
}

void CodeGen::restoreStmt(Stmt *s)
{
    if (!s->name) {
        callRt("B$RSTA");
        return;
    }
    code_->ensure(3);
    code_->byte(0xB8);                      /* mov ax, offset label */
    code_->address(basicLabel(s->name));
    code_->push(R_AX);
    callRt("B$RSTB");
}

/* Type code of an INPUT variable in the B$INPP table */
bool CodeGen::inputType(TypeRef t, unsigned char &code)
{
    switch (t.base) {
    case TB_INTEGER:  code = 0x02; return true;
    case TB_LONG:     code = 0x14; return true;
    case TB_STRING:
    case TB_FIXSTR:   code = 0x03; return true;
    case TB_SINGLE:   code = 0x04; return true;
    case TB_DOUBLE:   code = 0x08; return true;
    case TB_CURRENCY: code = 0x18; return true;
    default:          return false;
    }
}

/*
 * INPUT [;] ["prompt" {; | ,}] vars: B$INPP(prompt, far table) reads and
 * checks the whole line, then each variable is assigned with B$RDxx, and
 * B$PEOS ends it. The table is in the code, after a jump: count + 1, 0,
 * flags (1: no "? " after the prompt, 2: no new line), one type code per
 * variable. Its address is taken as BC does: call $+3 / pop ax.
 */
void CodeGen::inputStmt(Stmt *s)
{
    if (s->a) {
        /* INPUT #n: B$DSKI(n), each variable read with B$RDxx, B$PEOS */
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$DSKI");
        for (Expr *e = s->list; e && active(); e = e->next)
            if (!readItem(e))
                return;
        callRt("B$PEOS");
        return;
    }
    unsigned char table[128];
    int n = 0;
    for (Expr *e = s->list; e; e = e->next) {
        if (n + 3 >= (int)sizeof table) {
            unsupported(e, "this many INPUT variables");
            return;
        }
        if (!inputType(e->type, table[3 + n])) {
            unsupported(e, typeName(e->type.base));
            return;
        }
        ++n;
    }
    table[0] = (unsigned char)(n + 1);
    table[1] = 0;
    table[2] = (unsigned char)((s->b && s->op == T_COMMA ? 1 : 0) |
                               ((s->flags & SF_SEMI) ? 2 : 0));
    if (s->b)
        value(s->b, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
    code_->ensure(16 + (unsigned)n);
    code_->byte(0xE8);                      /* call $+3 */
    code_->word(0);
    code_->pop(R_AX);
    code_->aluRegImm(A_ADD, R_AX, 13);      /* to the table */
    code_->pushCS();
    code_->push(R_AX);
    callRt("B$INPP");
    unsigned over = code_->jmpShort();
    for (int i = 0; i < n + 3; ++i)
        code_->byte(table[i]);
    code_->land(over);
    for (Expr *e = s->list; e && active(); e = e->next)
        if (!readItem(e))
            return;
    callRt("B$PEOS");
}

/* LINE INPUT [;] ["prompt" {; | ,}] var$: B$LNIN(prompt, far var, 0,
   flags: 1, + 2 for no new line); LINE INPUT #n: B$DSKI(n) first */
void CodeGen::lineInput(Stmt *s)
{
    Expr *v = s->list;
    if (!v || (v->type.base != TB_STRING && v->type.base != TB_FIXSTR)) {
        internal(s->line, s->col);
        return;
    }
    if (s->a) {
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$DSKI");
    }
    if (s->b)
        value(s->b, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
    if (!pushFar(v))
        return;
    code_->movRegImm(R_AX, v->type.base == TB_FIXSTR ? v->type.arg : 0);
    code_->push(R_AX);
    code_->movRegImm(R_AX, (s->flags & SF_SEMI) ? 3 : 1);
    code_->push(R_AX);
    callRt("B$LNIN");
}

/* ---------------------------------------------------------------- */
/* Files                                                              */
/* ---------------------------------------------------------------- */

/* Pushes an integer argument (AX) */
void CodeGen::pushInt(Expr *e)
{
    value(e, K_INT);
    code_->push(R_AX);
}

/* Pushes a LONG argument (DX:AX, high word first) */
void CodeGen::pushLong(Expr *e)
{
    value(e, K_LONG);
    code_->push(R_DX);
    code_->push(R_AX);
}

/* Pushes a string argument (the descriptor's offset), "" if e is 0 */
void CodeGen::pushStr(Expr *e)
{
    if (e && e->kind != E_NONE)
        value(e, K_STR);
    else
        code_->movRegOffset(R_AX, SEG_CN, emptyStr());
    code_->push(R_AX);
}

/*
 * As BC: a name that may be a device (a literal that starts with one, or
 * any expression) declares an external that makes LINK take the device
 * drivers of the QBX runtime.
 */
void CodeGen::deviceName(Expr *e)
{
    static const char devs[] = "SCRN:CONS:KYBD:PIPE:LPT?:COM?:";
    const char *d;
    int i;
    while (e->kind == E_PAREN)
        e = e->a;
    if (e->kind == E_STRING) {
        if (e->ival < 5)
            return;
        for (d = devs; *d; d += 5) {
            for (i = 0; i < 5; ++i) {
                char c = e->name[i];
                if (c >= 'a' && c <= 'z')
                    c = (char)(c - 32);
                if (c != d[i] && !(d[i] == '?' && c >= '1' && c <= '9'))
                    break;
            }
            if (i == 5)
                break;
        }
        if (!*d)
            return;
    }
    ext("B$DEVUSED");
}

/*
 * OPEN f$ FOR ... AS n: B$OPEN(f$, n, LEN or FFFFh, mode word);
 * OPEN m$, n, f$[, len]: B$OOPN(m$, n, f$, len or FFFFh).
 */
void CodeGen::openStmt(Stmt *s)
{
    if (s->kw == KW_ISAM) {
        openIsam(s);
        return;
    }
    deviceName(s->a);
    pushStr(s->d ? s->d : s->a);
    pushInt(s->b);
    if (s->d)
        pushStr(s->a);
    if (s->c)
        value(s->c, K_INT);
    else
        code_->movRegImm(R_AX, 0xFFFF);
    code_->push(R_AX);
    if (s->d) {
        callRt("B$OOPN");
        return;
    }
    code_->movRegImm(R_AX, (unsigned)s->op);
    code_->push(R_AX);
    callRt("B$OPEN");
}

/*
 * The description of a TYPE that B$IOPN takes (BC 7.1 writes one in BC_CN
 * for each OPEN FOR ISAM): the number of elements (a word), then for each
 * one its code, a word for STRING * n (n) and a nested TYPE (its size),
 * and its name in upper case with a NUL; padded to an even size. Codes:
 * INTEGER 3, LONG 4, DOUBLE 5, CURRENCY 7, STRING * n 0Ch, TYPE 0Dh, and
 * 8 and 9 for the last two when they are longer than 255
 * (Sema rejects SINGLE, as BC).
 */
unsigned CodeGen::isamDesc(const Symbol *r)
{
    unsigned off = cnSize_, at = off;
    unsigned char b[48];
    b[0] = (unsigned char)(r->count & 0xFF);
    b[1] = (unsigned char)(r->count >> 8);
    w_->data(SEG_CN, at, b, 2);
    at += 2;
    for (const Symbol *e = r->elems; e; e = e->next) {
        unsigned n = 0, extra = 0;
        switch (e->type.base) {
        case TB_INTEGER:  b[0] = 3; break;
        case TB_LONG:     b[0] = 4; break;
        case TB_DOUBLE:   b[0] = 5; break;
        case TB_CURRENCY: b[0] = 7; break;
        case TB_FIXSTR:
            extra = e->type.arg;
            b[0] = extra > 255 ? 8 : 0x0C;
            n = 2;
            break;
        case TB_RECORD:
            extra = sema_.typeSize(e->type);
            b[0] = extra > 255 ? 9 : 0x0D;
            n = 2;
            break;
        default:
            internal(0, 0);
            return 0;
        }
        b[1] = (unsigned char)(extra & 0xFF);
        b[2] = (unsigned char)(extra >> 8);
        ++n;
        unsigned len = (unsigned)strlen(e->name);
        if (len > 40)
            len = 40;
        memcpy(b + n, e->name, len);
        n += len;
        b[n++] = 0;
        w_->data(SEG_CN, at, b, n);
        at += n;
    }
    if ((at - off) & 1) {
        b[0] = 0;
        w_->data(SEG_CN, at++, b, 1);
    }
    if ((unsigned long)at > 0xFFF0UL) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
    cnSize_ = at;
    return off;
}

/*
 * OPEN db$ FOR ISAM type table$ AS n: B$IOPN(db$, table$, n, 0, far
 * address of the TYPE description); the runtime does not read the 0.
 */
void CodeGen::openIsam(Stmt *s)
{
    const Symbol *r = s->d->sym;
    if (!r) {
        internal(s->line, s->col);
        return;
    }
    unsigned desc = isamDesc(r);
    pushStr(s->a);
    pushStr(s->c);
    pushInt(s->b);
    code_->aluRegReg(A_XOR, R_AX, R_AX);
    code_->push(R_AX);
    code_->movRegOffset(R_BX, SEG_CN, desc);
    code_->pushDS();
    code_->push(R_BX);
    callRt("B$IOPN");
}

/*
 * The ISAM statements, as BC 7.1 compiles them:
 *   INSERT|UPDATE|RETRIEVE n, r: B$SINS|B$SUPD|B$SRET(n, far r, size)
 *   DELETE n: B$SDEL(n); MOVEFIRST|LAST|NEXT|PREVIOUS n: B$SMOV(n, 0|4|8|0Ch)
 *   SEEKEQ|GE|GT n, keys: B$ISEK(n, keys, bytes of the keys, 0|4|8), a key
 *     being its code and its value: FFFFh and a string descriptor (a
 *     STRING * n through B$LDFS), 3 INTEGER, 4 LONG, 5 DOUBLE (a SINGLE
 *     too), 7 CURRENCY
 *   CREATEINDEX n, i$, u, columns: B$SIND(n, i$, u, columns, count)
 *   DELETEINDEX n, i$: B$SDIN; SETINDEX n [, i$]: B$SSIN(n, i$ or 0)
 *   DELETETABLE db$, t$: B$SDTB; BEGINTRANS B$SBTR, COMMITTRANS B$SCTR,
 *   CHECKPOINT B$SCHK, ROLLBACK [n] B$SROL(n or 0), ROLLBACK ALL B$SRLA
 */
void CodeGen::isamStmt(Stmt *s)
{
    switch (s->kw) {
    case KW_BEGINTRANS:
        callRt("B$SBTR");
        return;
    case KW_COMMITTRANS:
        callRt("B$SCTR");
        return;
    case KW_CHECKPOINT:
        callRt("B$SCHK");
        return;
    case KW_ROLLBACK:
        if (s->op) {
            callRt("B$SRLA");
            return;
        }
        if (s->a) {
            pushInt(s->a);
        } else {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
        }
        callRt("B$SROL");
        return;
    case KW_DELETETABLE:
        pushStr(s->a);
        pushStr(s->b);
        callRt("B$SDTB");
        return;
    default:
        break;
    }
    pushInt(s->a);
    switch (s->kw) {
    case KW_INSERT:
    case KW_UPDATE:
    case KW_RETRIEVE: {
        unsigned size = sema_.typeSize(s->b->type);
        if (!pushFar(s->b))
            return;
        code_->movRegImm(R_AX, size);
        code_->push(R_AX);
        callRt(s->kw == KW_INSERT ? "B$SINS" :
               s->kw == KW_UPDATE ? "B$SUPD" : "B$SRET");
        return;
    }
    case KW_DELETE:
        callRt("B$SDEL");
        return;
    case KW_MOVEFIRST:
    case KW_MOVELAST:
    case KW_MOVENEXT:
    case KW_MOVEPREVIOUS:
        code_->movRegImm(R_AX, s->kw == KW_MOVEFIRST ? 0 :
                               s->kw == KW_MOVELAST ? 4 :
                               s->kw == KW_MOVENEXT ? 8 : 12);
        code_->push(R_AX);
        callRt("B$SMOV");
        return;
    case KW_SEEKEQ:
    case KW_SEEKGE:
    case KW_SEEKGT: {
        unsigned bytes = 0;
        for (Expr *e = s->list; e; e = e->next) {
            int k = kindOf(e->type);
            unsigned code;
            switch (k) {
            case K_STR:  code = 0xFFFF; break;
            case K_INT:  code = 3; break;
            case K_LONG: code = 4; break;
            case K_CY:   code = 7; break;
            default:     code = 5; k = K_DBL; break;
            }
            code_->movRegImm(R_AX, code);
            code_->push(R_AX);
            switch (k) {
            case K_STR:  pushStr(e); bytes += 4; break;
            case K_INT:  pushInt(e); bytes += 4; break;
            case K_LONG: pushLong(e); bytes += 6; break;
            default:     pushValue(e, k); bytes += 10; break;
            }
        }
        code_->movRegImm(R_AX, bytes);
        code_->push(R_AX);
        code_->movRegImm(R_AX, s->kw == KW_SEEKEQ ? 0 :
                               s->kw == KW_SEEKGE ? 4 : 8);
        code_->push(R_AX);
        callRt("B$ISEK");
        return;
    }
    case KW_CREATEINDEX: {
        pushStr(s->b);
        pushInt(s->c);
        unsigned n = 0;
        for (Expr *e = s->list; e; e = e->next, ++n)
            pushStr(e);
        code_->movRegImm(R_AX, n);
        code_->push(R_AX);
        callRt("B$SIND");
        return;
    }
    case KW_DELETEINDEX:
        pushStr(s->b);
        callRt("B$SDIN");
        return;
    case KW_SETINDEX:
        if (s->b) {
            pushStr(s->b);
        } else {
            code_->aluRegReg(A_XOR, R_AX, R_AX);
            code_->push(R_AX);
        }
        callRt("B$SSIN");
        return;
    default:
        unsupported(s->line, s->col, keywordText(s->kw));
        return;
    }
}

/*
 * GET|PUT [#]n [, [record] [, variable]]: B$GETx / B$PUTx with x =
 * 1 (n), 2 (n, record), 3 (n, far variable, length), 4 (n, record, far
 * variable, length); the record number is a LONG, the length is the
 * variable's size, 0 for a variable-length string (BC 7.1).
 */
void CodeGen::getPut(Stmt *s)
{
    Expr *v = s->c;
    unsigned len = 0;
    if (v) {
        if (v->type.base != TB_STRING) {
            len = sema_.typeSize(v->type);
            if (!len) {
                unsupported(v, typeName(v->type.base));
                return;
            }
        }
    }
    pushInt(s->a);
    if (s->b)
        pushLong(s->b);
    if (v) {
        if (!pushFar(v))
            return;
        code_->movRegImm(R_AX, len);
        code_->push(R_AX);
    }
    char name[8] = "B$GET1";
    if (s->kw == KW_PUT)
        memcpy(name, "B$PUT", 5);
    name[5] = (char)('1' + (s->b ? 1 : 0) + (v ? 2 : 0));
    callRt(name);
}

/*
 * LOCK|UNLOCK n [, [a] [TO b]]: B$LOCK(n, first, last, flags), first and
 * last LONGs; flags: 1 = UNLOCK, 2 = records given (LOCK n, r locks r..r,
 * LOCK n, TO b locks 1..b); LOCK n alone locks the whole file (0, 0).
 */
void CodeGen::lockStmt(Stmt *s)
{
    pushInt(s->a);
    if (s->b)
        pushLong(s->b);
    else
        pushLongConst(s->c ? 1 : 0);
    if (s->c || s->b)
        pushLong(s->c ? s->c : s->b);
    else
        pushLongConst(0);
    code_->movRegImm(R_AX, (unsigned)((s->kw == KW_UNLOCK ? 1 : 0) |
                                      (s->b || s->c ? 2 : 0)));
    code_->push(R_AX);
    callRt("B$LOCK");
}

void CodeGen::pushLongConst(long v)
{
    code_->movRegImm(R_AX, (unsigned)(v & 0xFFFF));
    code_->movRegImm(R_DX, (unsigned)((v >> 16) & 0xFFFF));
    code_->push(R_DX);
    code_->push(R_AX);
}

/*
 * A graphics point: B$N1I2 / B$S1I2 (first point, absolute or STEP),
 * B$N2I2 / B$S2I2 (second point) with two INTEGERs, or ...R4 with two
 * SINGLEs when either coordinate is not an INTEGER. routine: a name with
 * "xx" to replace by I2 / R4 (POINT(x, y): B$PNxx).
 */
void CodeGen::point(Expr *p, int which, const char *routine)
{
    bool ints = kindOf(p->a->type) == K_INT && kindOf(p->b->type) == K_INT;
    if (ints) {
        pushInt(p->a);
        pushInt(p->b);
    } else {
        pushValue(p->a, K_SNG);
        pushValue(p->b, K_SNG);
    }
    char name[8];
    if (routine) {
        strcpy(name, routine);
    } else {
        strcpy(name, "B$xxxx");
        name[2] = (p->flags & 1) ? 'S' : 'N';
        name[3] = (char)('0' + which);
    }
    name[4] = ints ? 'I' : 'R';
    name[5] = ints ? '2' : '4';
    callRt(name);
}

/* A color, style or border: FFFFh when omitted; the low word of a LONG
   (as BC) */
void CodeGen::pushAttr(Expr *e)
{
    if (!e || e->kind == E_NONE) {
        code_->movRegImm(R_AX, 0xFFFF);
    } else if (kindOf(e->type) == K_LONG) {
        value(e, K_LONG);
    } else {
        value(e, K_INT);
    }
    code_->push(R_AX);
}

/* The array of GET, PUT, PALETTE USING: far address of the data (whole
   array) or of the element, then the near address of the descriptor */
void CodeGen::graphArray(Expr *e)
{
    ArrInfo *a = arrInfo(e->sym, e);
    if (!a)
        return;
    if (e->kind == E_VAR) {
        descAddr(a, R_BX);
        Mem m;
        m.base = Mem::BX;
        m.seg = 0;
        m.disp = 2;
        m.off = 0;
        code_->pushMem(m);
        m.disp = 0;
        code_->pushMem(m);
    } else {
        if (!pushFar(e))
            return;
        descAddr(a, R_BX);
    }
    code_->push(R_BX);
}

void CodeGen::graph(Stmt *s)
{
    Expr *a1 = s->list;
    Expr *a2 = a1 ? a1->next : 0;
    Expr *a3 = a2 ? a2->next : 0;
    switch (s->kw) {
    case KW_PSET:
    case KW_PRESET:
        point(s->a, 1);
        if (a1) {
            pushAttr(a1);
            callRt("B$PSTC");
        } else {
            callRt(s->kw == KW_PSET ? "B$PSET" : "B$PRST");
        }
        return;
    case KW_LINE:
        /* B$LINE(color, style, 0 / 1 = B / 2 = BF) */
        if (s->a)
            point(s->a, 1);
        point(s->b, 2);
        pushAttr(a1);
        pushAttr(a3);
        code_->movRegImm(R_AX, (unsigned)s->op);
        code_->push(R_AX);
        callRt("B$LINE");
        return;
    case KW_CIRCLE: {
        /* start, end and aspect are set first; B$CIRC(radius, color) */
        Expr *start = a2 ? a2->next : 0;
        Expr *end = start ? start->next : 0;
        Expr *aspect = end ? end->next : 0;
        point(s->a, 1);
        if (start && start->kind != E_NONE) {
            pushValue(start, K_SNG);
            callRt("B$CSTT");
        }
        if (end && end->kind != E_NONE) {
            pushValue(end, K_SNG);
            callRt("B$CSTO");
        }
        if (aspect) {
            pushValue(aspect, K_SNG);
            callRt("B$CASP");
        }
        pushValue(a1, K_SNG);
        pushAttr(a2);
        callRt("B$CIRC");
        return;
    }
    case KW_PAINT:
        point(s->a, 1);
        if (a1 && a1->kind != E_NONE && kindOf(a1->type) == K_STR) {
            /* a tile: B$PNTC(tile$, border, background$ or FFFFh) */
            pushStr(a1);
            pushAttr(a2);
            if (a3)
                pushStr(a3);
            else
                pushAttr(0);
            callRt("B$PNTC");
        } else {
            pushAttr(a1);
            pushAttr(a2);
            callRt("B$PAIN");
        }
        return;
    case KW_VIEW:
        if (s->op == KW_PRINT) {
            pushAttr(a1);
            pushAttr(a2);
            callRt("B$VWPT");
        } else if (!s->a) {
            callRt("B$VEW0");
        } else {
            pushInt(s->a->a);
            pushInt(s->a->b);
            pushInt(s->b->a);
            pushInt(s->b->b);
            pushAttr(a1);
            pushAttr(a2);
            code_->movRegImm(R_AX, s->op ? 0xFFFF : 0);
            code_->push(R_AX);
            callRt("B$VIEW");
        }
        return;
    case KW_WINDOW:
        if (!s->a) {
            callRt("B$WIN0");
            return;
        }
        pushValue(s->a->a, K_SNG);
        pushValue(s->a->b, K_SNG);
        pushValue(s->b->a, K_SNG);
        pushValue(s->b->b, K_SNG);
        code_->movRegImm(R_AX, s->op ? 0xFFFF : 0);
        code_->push(R_AX);
        callRt("B$WIND");
        return;
    case KW_PALETTE:
        if (s->op == KW_USING) {
            graphArray(s->c);
            callRt("B$PALU");
        } else if (!a1) {
            callRt("B$PAL0");
        } else {
            pushInt(a1);
            pushLong(a2);
            callRt("B$PAL2");
        }
        return;
    case KW_GET:
        point(s->a, 1);
        point(s->b, 2);
        graphArray(s->c);
        callRt("B$GGET");
        return;
    case KW_PUT:
        point(s->a, 1);
        graphArray(s->c);
        code_->movRegImm(R_AX, (unsigned)s->op);
        code_->push(R_AX);
        callRt("B$GPUT");
        return;
    default:
        unsupported(s->line, s->col, keywordText(s->kw));
        return;
    }
}

/*
 * Event trapping. ON event GOSUB label: B$ONxA([n,] far label, FFFFh for
 * GOSUB 0), n a LONG for TIMER; event ON / OFF / STOP: B$xxx0 / 1 / 2
 * ([n]); KEY ON / OFF / LIST: B$KFUN(1 / 0 / 2). EVENT ON / OFF only
 * switch the checks on and off (at compile time).
 */
void CodeGen::eventStmt(Stmt *s)
{
    if (s->kw == KW_EVENT) {
        evOff_ = s->op == KW_OFF;
        return;
    }
    if (s->kw == KW_KEY && !s->a) {
        code_->movRegImm(R_AX, s->op == KW_ON ? 1 : s->op == KW_OFF ? 0 : 2);
        code_->push(R_AX);
        callRt("B$KFUN");
        evMark();
        return;
    }
    if (s->kw == KW_STRIG && !s->a) {
        /* STRIG ON / OFF: the old form, nothing to do */
        evMark();
        return;
    }
    if (s->a) {
        if (s->kw == KW_TIMER && s->op == KW_GOSUB)
            pushLong(s->a);
        else
            pushInt(s->a);
    }
    if (s->op == KW_GOSUB) {
        if (strcmp(s->name, "0") == 0)
            code_->movRegImm(R_AX, 0xFFFF);
        else
            movAxLabel(basicLabel(s->name));
        code_->pushCS();
        code_->push(R_AX);
        callRt(s->kw == KW_KEY ? "B$ONKA" : s->kw == KW_TIMER ? "B$ONTA"
             : s->kw == KW_COM ? "B$ONCA" : s->kw == KW_PEN ? "B$ONPA"
             : s->kw == KW_PLAY ? "B$ONLA" : s->kw == KW_STRIG ? "B$ONSA"
             : "B$ONUE");
    } else {
        char name[8];
        strcpy(name, s->kw == KW_KEY ? "B$ETK" : s->kw == KW_TIMER ? "B$ETT"
                   : s->kw == KW_COM ? "B$ETC" : s->kw == KW_PEN ? "B$EPE"
                   : s->kw == KW_PLAY ? "B$ETL" : s->kw == KW_STRIG ? "B$ETS"
                   : "B$EUE");
        name[5] = s->op == KW_ON ? '0' : s->op == KW_OFF ? '1' : '2';
        name[6] = '\0';
        callRt(name);
    }
    evMark();
}

/* mov es, b$seg (DEF SEG's segment, for PEEK and POKE) */
void CodeGen::loadBSeg()
{
    code_->ensure(4);
    code_->byte(0x8E);
    code_->byte(0x06);
    code_->extOffset(ext("b$seg"));
}

/* MID$(v, start [, n]) = s$: B$SMID(far v, length or 0, s$, n or 7FFFh,
   start) */
void CodeGen::midStmt(Stmt *s)
{
    if (!pushFar(s->a))
        return;
    code_->movRegImm(R_AX, s->a->type.base == TB_FIXSTR ? s->a->type.arg : 0);
    code_->push(R_AX);
    pushStr(s->d);
    if (s->c)
        value(s->c, K_INT);
    else
        code_->movRegImm(R_AX, 0x7FFF);
    code_->push(R_AX);
    pushInt(s->b);
    callRt("B$SMID");
}

/* LSET|RSET v = s$: B$LSET|B$RSET(s$, far v, length or 0); a record:
   B$ASSN(far source, size, far target, size) */
void CodeGen::lsetStmt(Stmt *s)
{
    Expr *v = s->a;
    if (v->type.base == TB_RECORD) {
        for (int i = 0; i < 2 && active(); ++i) {
            Expr *x = i == 0 ? s->b : v;
            unsigned size = sema_.typeSize(x->type);
            if (!size || !pushFar(x))
                return;
            code_->movRegImm(R_AX, size);
            code_->push(R_AX);
        }
        callRt("B$ASSN");
        return;
    }
    pushStr(s->b);
    if (!pushFar(v))
        return;
    code_->movRegImm(R_AX, v->type.base == TB_FIXSTR ? v->type.arg : 0);
    code_->push(R_AX);
    callRt(s->kw == KW_LSET ? "B$LSET" : "B$RSET");
}

/* The file statements of the generic form (CLOSE, KILL, SEEK...) */
bool CodeGen::fileStmt(Stmt *s)
{
    Expr *a1 = s->list;
    Expr *a2 = a1 ? a1->next : 0;
    switch (s->kw) {
    case KW_CLOSE: {
        /* B$CLOS(n1, ..., count); CLOSE alone: B$CLOS(0) */
        unsigned n = 0;
        for (Expr *a = a1; a && active(); a = a->next, ++n)
            pushInt(a);
        code_->movRegImm(R_AX, n);
        code_->push(R_AX);
        callRt("B$CLOS");
        return true;
    }
    case KW_KILL:
        pushStr(a1);
        callRt("B$KILL");
        return true;
    case KW_MKDIR:
        pushStr(a1);
        callRt("B$MDIR");
        return true;
    case KW_RMDIR:
        pushStr(a1);
        callRt("B$RDIR");
        return true;
    case KW_CHDIR:
        pushStr(a1);
        callRt("B$CDIR");
        return true;
    case KW_CHDRIVE:
        pushStr(a1);
        callRt("B$CHDR");
        return true;
    case KW_FILES:
        pushStr(a1);
        callRt("B$FILS");
        return true;
    case KW_RESET:
        callRt("B$REST");
        return true;
    case KW_CHAIN:
        pushStr(a1);
        callRt("B$SCHN");
        return true;
    case KW_SCREEN:
        /* As BC: an external that makes LINK take the screen drivers the
           mode needs (a literal mode), or all of them */
        if (a1 && a1->kind != E_NONE) {
            const char *used = "B$GRPUSED";
            if (a1->kind == E_INT && a1->ntype == NT_INTEGER) {
                long m = a1->ival;
                used = m == 0 ? 0 : (m == 1 || m == 2) ? "B$CGAUSED"
                     : m == 3 ? "B$HRCUSED" : (m >= 7 && m <= 10) ? "B$EGAUSED"
                     : (m == 11 || m == 12) ? "B$VGAUSED" : "B$GRPUSED";
            }
            if (used)
                ext(used);
        }
        argsCall(s, "B$CSCN");
        return true;
    case KW_DRAW:
        pushStr(a1);
        callRt("B$DRAW");
        return true;
    case KW_KEY:
        pushInt(a1);
        pushStr(a2);
        callRt("B$KMAP");
        return true;
    case KW_PLAY:
        pushStr(a1);
        callRt("B$SPLY");
        return true;
    case KW_SOUND:
        pushInt(a1);
        pushValue(a2, K_SNG);
        callRt("B$SOND");
        return true;
    case KW_PCOPY:
        pushInt(a1);
        pushInt(a2);
        callRt("B$PCPY");
        return true;
    case KW_ENVIRON:
        pushStr(a1);
        callRt("B$SENV");
        return true;
    case KW_SHELL:
        pushStr(a1);
        callRt("B$SSHL");
        return true;
    case KW_SLEEP:
        if (a1)
            pushLong(a1);
        else
            pushLongConst(0);
        callRt("B$SLEP");
        return true;
    case KW_STACK:
        pushLong(a1);
        code_->movRegImm(R_AX, 1);
        code_->push(R_AX);
        callRt("B$SSTK");
        return true;
    case KW_CLEAR: {
        /* B$SCLR(stack size, 1 if given): the first two arguments are
           only checked */
        Expr *st = a2 ? a2->next : 0;
        bool given = st && st->kind != E_NONE;
        if (given)
            value(st, K_INT);
        else
            code_->aluRegReg(A_XOR, R_AX, R_AX);
        code_->push(R_AX);
        code_->movRegImm(R_AX, given ? 1 : 0);
        code_->push(R_AX);
        callRt("B$SCLR");
        return true;
    }
    case KW_RUN:
        if (s->name) {
            /* RUN line: B$RUNL resets the program, then a jump */
            callRt("B$RUNL");
            code_->jmp(basicLabel(s->name));
        } else if (a1) {
            pushStr(a1);
            callRt("B$SRUN");
        } else {
            callRt("B$RUN1");
        }
        return true;
    case KW_TRON:
    case KW_TROFF:
        return true;                        /* ignored, as BC */
    case KW_SEG:
        /* DEF SEG [= n] */
        if (a1) {
            pushInt(a1);
            callRt("B$DSEG");
        } else {
            callRt("B$DSG0");
        }
        return true;
    case KW_OUT:
        /* inline: mov dx, port / mov ax, value / out dx, al */
        pushInt(a1);
        value(a2, K_INT);
        code_->pop(R_DX);
        code_->byte(0xEE);
        return true;
    case KW_POKE:
        /* mov bx, address / mov es, b$seg / mov es:[bx], al */
        pushInt(a1);
        value(a2, K_INT);
        code_->pop(R_BX);
        code_->ensure(8);
        loadBSeg();
        code_->byte(0x26);
        code_->byte(0x88);
        code_->byte(0x07);
        return true;
    case KW_WAIT: {
        /* dx = port, cx = AND mask, bx = XOR mask (third argument):
           loop: in al, dx / [xor al, bl] / and al, cl / jz loop */
        Expr *a3 = a2->next;
        pushInt(a1);
        pushInt(a2);
        if (a3) {
            value(a3, K_INT);
            code_->movRegReg(R_BX, R_AX);
        }
        code_->pop(R_CX);
        code_->pop(R_DX);
        code_->ensure(8);
        unsigned top = code_->pc();
        code_->byte(0xEC);
        if (a3) {
            code_->byte(0x32);
            code_->byte(0xC3);
        }
        code_->byte(0x22);
        code_->byte(0xC1);
        code_->byte(0x74);
        code_->byte((top - (code_->pc() + 1)) & 0xFF);
        return true;
    }
    case KW_SEEK:
        pushInt(a1);
        pushLong(a2);
        callRt("B$SSEK");
        return true;
    case KW_IOCTL:
        pushInt(a1);
        pushStr(a2);
        callRt("B$SICT");
        return true;
    case KW_BSAVE:
        pushStr(a1);
        pushInt(a2);
        pushInt(a2->next);
        callRt("B$BSAV");
        return true;
    case KW_BLOAD:
        /* B$BLOD(f$, offset, 1 if the offset is given) */
        pushStr(a1);
        if (a2)
            value(a2, K_INT);
        else
            code_->aluRegReg(A_XOR, R_AX, R_AX);
        code_->push(R_AX);
        code_->movRegImm(R_AX, a2 ? 1 : 0);
        code_->push(R_AX);
        callRt("B$BLOD");
        return true;
    case KW_WIDTH:
        if (s->op == KW_LPRINT) {
            pushInt(a1);
            callRt("B$LWID");
            return true;
        }
        if (a1 && a1->hash) {
            pushInt(a1);
            pushInt(a2);
            callRt("B$FWID");
            return true;
        }
        if (a1 && a1->kind != E_NONE && kindOf(a1->type) == K_STR) {
            deviceName(a1);
            pushStr(a1);
            pushInt(a2);
            callRt("B$DWID");
            return true;
        }
        /* WIDTH [cols] [, rows]: B$WIDT(cols, rows), FFFFh if omitted */
        for (int i = 0; i < 2; ++i) {
            Expr *a = i == 0 ? a1 : a2;
            if (a && a->kind != E_NONE)
                value(a, K_INT);
            else
                code_->movRegImm(R_AX, 0xFFFF);
            code_->push(R_AX);
        }
        callRt("B$WIDT");
        return true;
    default:
        return false;
    }
}

/* ---------------------------------------------------------------- */
/* COMMON                                                             */
/* ---------------------------------------------------------------- */

/*
 * COMMON [SHARED] [/name/] vars: blank COMMON is the COMMON segment (its
 * size goes to the module header), a named block is a segment of that
 * name (class BC_VARS, combine COMMON) added to DGROUP. Variables follow
 * each other, word-aligned. An array is placed there if DIM made it
 * static already; else it is dynamic and its descriptor is there (46
 * bytes when its dimensions are not known, as BC).
 */
void CodeGen::commonStmt(Stmt *s)
{
    unsigned seg = SEG_COMMON;
    unsigned *size = &commonSize_;
    if (s->name && s->name[0]) {
        char up[48];
        upperName(up, sizeof up, s->name, (int)strlen(s->name));
        CommonBlock *b = blocks2_;
        while (b && strcmp(b->name, up) != 0)
            b = b->next;
        if (!b) {
            b = (CommonBlock *)malloc(sizeof(CommonBlock) + strlen(up));
            if (!b) {
                diag_.report(0, 0, D_OUT_OF_MEMORY);
                ok_ = false;
                return;
            }
            strcpy(b->name, up);
            b->size = 0;
            code_->flush();
            unsigned nm = w_->name(up);
            b->seg = w_->segment(nm, lnVars_, OMF_ALIGN_WORD, OMF_COMB_COMMON);
            w_->group(lnDgroup_, &b->seg, 1);
            b->next = blocks2_;
            blocks2_ = b;
        }
        seg = b->seg;
        size = &b->size;
    }
    for (Expr *d = s->list; d && active(); d = d->next) {
        Symbol *sym = d->sym;
        if (!sym) {
            internal(d->line, d->col);
            return;
        }
        *size = (*size + 1) & ~1u;
        if (sym->kind == SK_ARRAY) {
            ArrInfo *a = 0;
            for (ArrInfo *x = arrays_; x; x = x->next)
                if (x->sym == sym)
                    a = x;
            if (a && (!a->isStatic || a->placed)) {
                unsupported(d, "COMMON after the array is used");
                return;
            }
            if (a) {
                if (!placeStatic(a, seg, *size))
                    return;
                continue;
            }
            a = newArr(sym, sym->dims);
            if (!a)
                return;
            unsigned dsize = sym->dims ? 14 + 4 * sym->dims : BIG_DESC;
            a->desc = dataMem(*size);
            a->desc.seg = seg;
            *size += dsize;
            continue;
        }
        if (sym->flags & SYF_ALLOC) {
            unsupported(d, "COMMON after the variable is used");
            return;
        }
        unsigned n = sema_.typeSize(sym->type);
        if (!n) {
            unsupported(d, typeName(sym->type.base));
            return;
        }
        sym->addr = *size;
        sym->seg = (unsigned short)seg;
        sym->flags |= SYF_ALLOC;
        *size += n;
    }
    if (*size > 0xFFF0u) {
        diag_.report(0, 0, D_CG_TOO_LARGE);
        ok_ = false;
    }
}

} // namespace b16
