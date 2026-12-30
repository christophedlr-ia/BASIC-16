/*
 * BASIC-16 - code generation (see codegen.h): TRY.
 *
 * Entering a TRY only saves SP. The module ends with a table of the ranges
 * of code whose errors are taken, and by what; the runtime looks up the
 * address of the error there, then the return address of each procedure
 * (src/rt/err.c). So nothing has to be undone when a TRY is left.
 *
 *          mov [sp'], sp
 *          ... TRY ...                  errors: go to pad1
 *          jmp end
 *   pad1:  mov sp, [sp']; B$TRYC(state, 1)
 *          test of a CATCH; its code    errors: go to pad2
 *          B$TRYE(state); jmp end
 *          ...
 *          jmp none
 *   pad2:  mov sp, [sp']; B$TRYC(state, 0)
 *   none:  next = rethrow; jmp finally
 *   end:   next = after
 *   finally: ... FINALLY ...
 *          jmp next
 *   rethrow: B$TRYR(state)
 *   after:
 *
 * An EXIT sets next to the code that follows it and jumps to finally.
 */
#include "codegen.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

enum {
    TRY_SIZE = 20,              /* struct Try of the runtime */
    TRY_OBJ = 14                /* the object thrown */
};

void CodeGen::addRange(Range **list, unsigned from, unsigned to, unsigned pad)
{
    if (from == to)
        return;
    while (*list)
        list = &(*list)->next;
    Range *r = (Range *)malloc(sizeof(Range));
    if (!r) {
        diag_.report(0, 0, D_OUT_OF_MEMORY);
        ok_ = false;
        return;
    }
    r->next = 0;
    r->from = (unsigned short)from;
    r->to = (unsigned short)to;
    r->pad = (unsigned short)pad;
    *list = r;
}

/* After the statement table (its 0 at least): the ranges of TRY, the inner
   ones first, then those of the procedures; each list ends with 0. */
void CodeGen::writeRanges()
{
    if (!stmtTable()) {
        code_->patchWord(0x0A, code_->pc());
        code_->word(0);
    }
    code_->patchWord(0x2E, headerFlags_ | 0x8000u);
    for (int k = 0; k < 2; ++k) {
        for (Range *r = k ? procs_ : tries_; r; r = r->next) {
            code_->word(r->from);
            code_->word(r->to);
            code_->word(r->pad);
        }
        code_->word(0);
    }
}

/* routine(address of the state of b) */
void CodeGen::tryCall(const Block *b, const char *routine)
{
    code_->loadAddr(R_AX, b->var);
    code_->push(R_AX);
    callRt(routine);
}

/* FINALLY will go on at label */
void CodeGen::setNext(const Block *b, unsigned label)
{
    movAxLabel(label);
    code_->movMemReg(b->stepMem, R_AX);
}

void CodeGen::runNext(const Block *b)
{
    code_->pushMem(b->stepMem);
    code_->retNear();
}

void CodeGen::tryStmt(Stmt *s)
{
    if (opt_.farStrings) {
        unsupported(s->line, s->col, "TRY with /FS");
        return;
    }
    Block *b = push(B_TRY, s->line, s->col);
    if (!b)
        return;
    if (proc_ && !procStatic_) {
        b->var = frameMem(TRY_SIZE, false);
        if (nobj_ >= MAX_FREE) {
            unsupported(s->line, s->col, "this many local objects");
            return;
        }
        obj_[nobj_++] = b->var.disp + TRY_OBJ;
    } else {
        b->var = dataMem(temp(TRY_SIZE));
    }
    /* (in the frame of a STATIC procedure too: it may be recursive) */
    b->limMem = proc_ ? frameMem(2, false) : dataMem(temp(2));
    b->stepMem = proc_ ? frameMem(2, false) : dataMem(temp(2));
    b->test = code_->newLabel();
    b->exit = code_->newLabel();
    b->after = code_->newLabel();
    b->rethrow = code_->newLabel();
    b->open = true;
    code_->movMemReg(b->limMem, R_SP);
    b->top = code_->pc();
}

/* The end of TRY or of a CATCH; then the code for the errors not caught
   yet */
void CodeGen::endPart(Block *b)
{
    if (b->part == 0) {
        unsigned end = code_->pc();
        code_->jmp(b->exit);
        addRange(&tries_, b->top, end, code_->pc());
        code_->movRegMem(R_SP, b->limMem);
        code_->loadAddr(R_AX, b->var);
        code_->push(R_AX);
        code_->movRegImm(R_AX, 1);
        code_->push(R_AX);
        callRt("B$TRYC");
        b->catches = code_->pc();
        return;
    }
    tryCall(b, "B$TRYE");
    code_->jmp(b->exit);
    if (b->next)
        code_->bind(b->next);
    b->next = 0;
}

void CodeGen::catchStmt(Stmt *s)
{
    Block *b = top(B_TRY, s->line, s->col);
    if (!b)
        return;
    endPart(b);
    b->part = 1;
    if (!s->a && !s->b) {
        b->open = false;
        return;
    }
    b->next = code_->newLabel();
    if (s->a) {
        Symbol *c = sema_.classType(s->a->type);
        if (!c) {
            internal(s->line, s->col);
            return;
        }
        char name[96];
        strcpy(name, c->name);
        strcat(name, "@");
        code_->loadAddr(R_AX, b->var);
        code_->push(R_AX);
        code_->ensure(8);
        code_->byte(0xB8);                  /* mov ax, offset CLASS@ */
        code_->extOffset(ext(name));
        code_->push(R_AX);
        callRt("B$TRYK");
        code_->aluRegReg(A_OR, R_AX, R_AX);
        code_->jcc(CC_E, b->next);
        Mem m;
        if (!lval(s->a, m))
            return;
        code_->movRegMem(R_AX, memPlus(b->var, TRY_OBJ));
        objSet(m, false);
    }
    if (s->b)
        cond(s->b, false, b->next);
}

void CodeGen::finallyStmt(Stmt *s)
{
    Block *b = top(B_TRY, s->line, s->col);
    if (!b)
        return;
    bool caught = b->part == 1;
    endPart(b);
    if (caught) {
        unsigned end = code_->pc();
        unsigned none = code_->newLabel();
        if (b->open)
            code_->jmp(none);
        addRange(&tries_, b->catches, end, code_->pc());
        code_->movRegMem(R_SP, b->limMem);
        code_->loadAddr(R_AX, b->var);
        code_->push(R_AX);
        code_->aluRegReg(A_XOR, R_AX, R_AX);
        code_->push(R_AX);
        callRt("B$TRYC");
        code_->bind(none);
    }
    setNext(b, b->rethrow);
    code_->jmp(b->test);
    code_->bind(b->exit);
    setNext(b, b->after);
    code_->bind(b->test);
    b->part = 2;
}

void CodeGen::endTry(Stmt *s)
{
    Block *b = top(B_TRY, s->line, s->col);
    if (!b)
        return;
    if (b->part == 2) {
        runNext(b);
        code_->bind(b->rethrow);
        tryCall(b, "B$TRYR");
        code_->bind(b->after);
    } else {
        endPart(b);
        if (b->open)
            tryCall(b, "B$TRYR");
        if (b->left) {
            code_->bind(b->test);
            runNext(b);
        }
        code_->bind(b->exit);
    }
    --nblocks_;
}

/* An EXIT leaves b: through its FINALLY, if there is one */
void CodeGen::leaveTry(Block *b)
{
    if (b->part == 1)
        tryCall(b, "B$TRYE");
    unsigned here = code_->newLabel();
    setNext(b, here);
    code_->jmp(b->test);
    code_->bind(here);
    b->left = true;
}

void CodeGen::throwStmt(Stmt *s)
{
    if (!s->a) {
        for (int i = nblocks_ - 1; i >= 0; --i)
            if (blocks_[i].kind == B_TRY && blocks_[i].part == 1) {
                tryCall(&blocks_[i], "B$TRYR");
                return;
            }
        internal(s->line, s->col);
        return;
    }
    if (kindOf(s->a->type) != K_OBJ) {
        value(s->a, K_INT);
        code_->push(R_AX);
        callRt("B$SERR");
        return;
    }
    bool owned;
    objValue(s->a, owned);
    code_->push(R_AX);
    if (!owned) {
        callRt("B$OBJA");
        code_->push(R_AX);
    }
    callRt("B$THRO");
}

} // namespace b16
