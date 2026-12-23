/*
 * BASIC-16 - code generation (see codegen.h).
 *
 * The instruction sequences and runtime entry points are those of BC 7.1
 * (/O), as observed in the objects it writes (wiki: "Code Generation").
 */
#include "codegen.h"

#include <stdlib.h>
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
      nexterns_(0), nblocks_(0)
{
    code_ = new CodeBuf(*w_, SEG_CODE, GRP_DGROUP);
    for (int i = 0; i < LABEL_BUCKETS; ++i)
        labels_[i] = 0;
}

CodeGen::~CodeGen()
{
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

    /* BC_DS: the DATA statements (none yet) */
    static const unsigned char ds[3] = { 0xFF, 0xFF, 0x01 };
    w_->data(SEG_DS, 0, ds, 3);

    moduleHeader(module);
}

/*
 * The 30h bytes at the start of the code segment, which the runtime reads:
 * "bl", the module name (8 characters), then the DGROUP offsets of BC_DS+2,
 * BC_DATA, BC_FT, COMMON and BC_CN, the size of the temporaries of the
 * module level (0: none), and FFFFh, 1084h.
 */
void CodeGen::moduleHeader(const char *name)
{
    code_->byte('b');
    code_->byte('l');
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
    code_->word(0x1084);                    /* 2Eh */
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

/*
 * Memory of a scalar variable (or of an element of a record variable),
 * allocated in BC_DATA when first used.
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
    if (!(s->flags & SYF_ALLOC)) {
        unsigned size = sema_.typeSize(s->type);
        if (size == 0) {
            unsupported(e, typeName(s->type.base));
            return false;
        }
        s->addr = temp(size);
        s->flags |= SYF_ALLOC;
    }
    m = dataMem(s->addr);
    if (e->flags & EF_ELEMENT)
        m.disp += (int)e->ival;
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
        code_->flush();
        if (code_->pending() != 0)
            internal(0, 0);
        if (code_->failed()) {
            diag_.report(0, 0, D_CG_TOO_LARGE);
            ok_ = false;
        }
        w_->space(SEG_DATA, dataSize_);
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
    switch (s->kind) {
    case S_LABEL:
        code_->bind(basicLabel(s->name));
        break;
    case S_LET:
        let(s);
        break;
    case S_PRINT:
        print(s);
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
        code_->jmp(basicLabel(s->name));
        break;
    case S_GOSUB:
        code_->call(basicLabel(s->name));
        break;
    case S_RETURN:
        if (s->name) {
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
        for (Expr *d = s->list; d; d = d->next)
            if (d->args || (d->sym && d->sym->kind == SK_ARRAY)) {
                unsupported(d, "arrays");
                return;
            }
        if (s->kw == KW_REDIM)
            unsupported(s->line, s->col, "REDIM");
        break;
    case S_CONST:
    case S_DEFTYPE:
    case S_TYPE:
    case S_TYPE_ELEM:
    case S_END_TYPE:
    case S_DECLARE:
        break;
    case S_META:
        /* $INCLUDE, $STATIC; $DYNAMIC only matters for arrays */
        break;
    case S_GENERIC:
        generic(s);
        break;
    case S_CALL:
    case S_SUB:
    case S_FUNCTION:
    case S_END_SUB:
    case S_END_FUNCTION:
    case S_SHARED:
    case S_STATIC:
        unsupported(s->line, s->col, "procedures");
        break;
    case S_DEF_FN:
    case S_END_DEF:
        unsupported(s->line, s->col, "DEF FN");
        break;
    case S_INPUT:
        unsupported(s->line, s->col, "INPUT");
        break;
    case S_DATA:
    case S_READ:
    case S_RESTORE:
        unsupported(s->line, s->col, "DATA / READ");
        break;
    case S_COMMON:
        unsupported(s->line, s->col, "COMMON");
        break;
    default:
        unsupported(s->line, s->col, "this statement");
        break;
    }
}

/* target = value */
void CodeGen::let(Stmt *s)
{
    int k = kindOf(s->a->type);
    if (k == K_BAD) {
        unsupported(s->a, typeName(s->a->type.base));
        return;
    }
    Mem m;
    if (!varMem(s->a, m))
        return;
    store(s->a, k, m, s->b);
}

void CodeGen::store(const Expr *target, int k, const Mem &m, Expr *v)
{
    (void)target;
    long n;
    Mem hi = m;
    hi.disp += 2;
    switch (k) {
    case K_INT:
        if (intConst(v, n)) {
            code_->movMemImm(m, lo16(n));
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
        /* B$SASS(source, destination) */
        value(v, K_STR);
        code_->push(R_AX);
        code_->movRegOffset(R_AX, m.seg, (unsigned)m.disp);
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
        unsupported(s->line, s->col, "files");
        return;
    }
    if (s->b) {
        unsupported(s->line, s->col, "PRINT USING");
        return;
    }
    if (s->kw == KW_LPRINT)
        callRt("B$LPRT");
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
    if (item || !sep)
        printItem(item, 0);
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
        if (k == K_BAD && sema_.constant(e, v) &&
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
    statements(s->body);
    if (s->elseBody) {
        unsigned end = code_->newLabel();
        code_->jmp(end);
        code_->bind(other);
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
    if (k != K_INT && k != K_LONG) {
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
    unsigned size = k == K_INT ? 2 : 4;
    if (intConst(s->c, b->lim)) {
        b->limImm = true;
    } else {
        b->limMem = dataMem(temp(size));
        value(s->c, k);
        code_->movMemReg(b->limMem, R_AX);
        if (k == K_LONG) {
            Mem hi = b->limMem;
            hi.disp += 2;
            code_->movMemReg(hi, R_DX);
        }
    }
    if (!s->d) {
        b->stepImm = true;
        b->step = 1;
    } else if (intConst(s->d, b->step)) {
        b->stepImm = true;
    } else {
        b->stepMem = dataMem(temp(size));
        value(s->d, k);
        code_->movMemReg(b->stepMem, R_AX);
        if (k == K_LONG) {
            Mem hi = b->stepMem;
            hi.disp += 2;
            code_->movMemReg(hi, R_DX);
        }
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
    Mem vhi = b.var;
    vhi.disp += 2;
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
                Mem shi = b.stepMem;
                shi.disp += 2;
                code_->aluMemImm(A_CMP, shi, 0);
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
                Mem lhi = lim.mem;
                lhi.disp += 2;
                code_->pushMem(lhi);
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
    b->var = dataMem(temp(k == K_INT ? 2 : 4));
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
        code_->jcc(relCond(T_LT, k == K_STR), skip);
        compareSel(b, item->b, k);
        code_->jcc(relCond(T_LE, k == K_STR), body);
        code_->bind(skip);
    } else if (item->kind == E_CASE_IS) {
        compareSel(b, item->a, k);
        code_->jcc(relCond(item->op, k == K_STR), body);
    } else {
        compareSel(b, item, k);
        code_->jcc(CC_E, body);
    }
}

/* Flags of (selected value) compared with x; kind: how they compare. */
void CodeGen::compareSel(const Block &b, Expr *x, int &kind)
{
    Mem hi = b.var;
    hi.disp += 2;
    int kx = kindOf(x->type);
    if (b.vk == K_STR) {
        kind = K_STR;
        code_->movRegOffset(R_AX, b.var.seg, (unsigned)b.var.disp);
        code_->push(R_AX);
        value(x, K_STR);
        code_->push(R_AX);
        callRt("B$SCMP");
        return;
    }
    long n;
    bool isConst = intConst(x, n);
    if (kx == K_BAD && !isConst) {
        unsupported(x, typeName(x->type.base));
        kind = K_INT;
        return;
    }
    kind = b.vk == K_LONG || kx == K_LONG ? K_LONG : K_INT;
    if (kind == K_LONG && isConst)
        kind = b.vk;            /* a constant compares in the type of v */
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
    if (b.vk == K_LONG) {
        code_->pushMem(hi);
        code_->pushMem(b.var);
    } else {
        code_->movRegMem(R_AX, b.var);
        code_->cwd();
        code_->push(R_DX);
        code_->push(R_AX);
    }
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
    int kind = s->kw == KW_FOR ? B_FOR : s->kw == KW_DO ? B_DO : -1;
    if (kind < 0) {
        unsupported(s->line, s->col, "procedures");
        return;
    }
    for (int i = nblocks_ - 1; i >= 0; --i)
        if (blocks_[i].kind == kind) {
            code_->jmp(blocks_[i].exit);
            return;
        }
    internal(s->line, s->col);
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
    default:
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
    if (k == K_BAD) {
        unsupported(a, typeName(a->type.base));
        return;
    }
    Mem ma, mb;
    if (!varMem(a, ma) || !varMem(b, mb))
        return;
    if (k == K_STR) {
        code_->movRegOffset(R_DI, ma.seg, (unsigned)ma.disp);
        code_->movRegOffset(R_SI, mb.seg, (unsigned)mb.disp);
        callRt("B$SWSD");
        return;
    }
    for (int half = 0; half < (k == K_LONG ? 2 : 1); ++half) {
        code_->movRegMem(R_AX, ma);
        code_->xchgRegMem(R_AX, mb);
        code_->movMemReg(ma, R_AX);
        ma.disp += 2;
        mb.disp += 2;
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
        return K_STR;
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
    if (want != K_STR && intConst(e, n)) {
        loadImm(n, want);
        return;
    }
    Value v;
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
    gen(e, k);
    if (k == K_INT && want == K_LONG)
        code_->cwd();
}

void CodeGen::gen(Expr *e, int k)
{
    Mem m;
    switch (e->kind) {
    case E_VAR:
        if (!varMem(e, m))
            return;
        if (k == K_STR) {
            code_->movRegOffset(R_AX, m.seg, (unsigned)m.disp);
            return;
        }
        code_->movRegMem(R_AX, m);
        if (k == K_LONG) {
            m.disp += 2;
            code_->movRegMem(R_DX, m);
        }
        return;
    case E_PAREN:
        value(e->a, k);
        return;
    case E_UNARY:
        value(e->a, k);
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
    case E_INDEX:
    case E_FIELD:
        if (e->sym && e->sym->kind != SK_ARRAY)
            unsupported(e, "functions");
        else
            unsupported(e, "arrays");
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
        Mem m = o.mem;
        if (high)
            m.disp += 2;
        code_->aluRegMem(op, r, m);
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
    int k = kindOf(makeType(arithType(a->type.base, b->type.base)));
    long n;
    if (k == K_BAD) {
        /* An integer compared with a floating-point constant: in the
           type of the integer if the constant is integral. */
        int ka = kindOf(a->type), kb = kindOf(b->type);
        Value v;
        if (ka != K_BAD && sema_.constant(b, v) && intConst(b, n) &&
            (double)n == v.d)
            k = ka;
        else if (kb != K_BAD && sema_.constant(a, v) && intConst(a, n) &&
                 (double)n == v.d)
            k = kb;
        else {
            unsupported(e, typeName(arithType(a->type.base, b->type.base)));
            return K_INT;
        }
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
        setBool(relCond(e->op, ck == K_STR));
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
    if (e->kw == KW_NONE && (e->op == T_SLASH || e->op == T_CARET)) {
        unsupported(e, typeName(e->type.base));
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
        int cc = relCond(e->op, ck == K_STR);
        code_->jcc(jumpIf ? cc : cc ^ 1, label);
        return;
    }
    long n;
    if (intConst(e, n)) {
        if ((n != 0) == jumpIf)
            code_->jmp(label);
        return;
    }
    int k = kindOf(e->type);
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
    switch (e->kw) {
    case KW_LEN:
        if (kindOf(a1->type) != K_STR) {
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
        long n;
        int ka = kindOf(a1->type);
        if (ka == K_BAD && intConst(a1, n))
            ka = n >= -32768L && n <= 32767L ? K_INT : K_LONG;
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
        }
        return;
    }
    case KW_CINT:
    case KW_CLNG: {
        int ka = kindOf(a1->type);
        if (ka != K_INT && ka != K_LONG) {
            unsupported(a1, typeName(a1->type.base));
            return;
        }
        value(a1, k);
        return;
    }
    default:
        unsupported(e, keywordText(e->kw));
        return;
    }
    /* one integer argument, string result */
    value(a1, K_INT);
    code_->push(R_AX);
    callRt(rt);
}

} // namespace b16
