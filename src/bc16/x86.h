/*
 * BASIC-16 - 16-bit x86 code buffer.
 *
 * Instructions are assembled into a small buffer that is passed to the
 * OmfWriter (as LEDATA + FIXUPP) when it fills up or at flush(). The code
 * is written in one pass, like BC 7.1 does: a jump to a label that is not
 * placed yet is emitted with a placeholder and recorded as pending; bind()
 * patches every pending use of the label (in the buffer, or with a small
 * LEDATA that overwrites the bytes once they were written).
 *
 * Only 8086 instructions are generated (BC 7.1 code runs on an 8088).
 */
#ifndef B16_X86_H
#define B16_X86_H

#include "../common/omf.h"

namespace b16 {

enum Reg { R_AX, R_CX, R_DX, R_BX, R_SP, R_BP, R_SI, R_DI };

/* Condition codes, numbered as in the Jcc opcodes: cc ^ 1 is the opposite */
enum Cond {
    CC_O, CC_NO, CC_B, CC_AE, CC_E, CC_NE, CC_BE, CC_A,
    CC_S, CC_NS, CC_P, CC_NP, CC_L, CC_GE, CC_LE, CC_G
};

/* ALU operations, numbered as in the opcodes (op << 3) */
enum AluOp { A_ADD, A_OR, A_ADC, A_SBB, A_AND, A_SUB, A_XOR, A_CMP };

/* Group 3 (F7 /n) */
enum { G3_NOT = 2, G3_NEG = 3, G3_MUL = 4, G3_IMUL = 5, G3_DIV = 6,
       G3_IDIV = 7 };

/* Segment registers */
enum SReg { S_ES, S_CS, S_SS, S_DS };

/*
 * A memory operand: DGROUP data at a fixed offset of a segment (with a
 * fixup), [bp + disp], [si + disp], [bx + disp] (with a fixup to segment
 * seg when seg is not 0: an element of a static array), es:[bx + disp]
 * (an element of a far array), or PARAM: a variable passed by reference,
 * whose near address is at [bp + disp] (off: offset in the variable). An
 * instruction on a PARAM operand is preceded by mov si,[bp+disp].
 */
struct Mem {
    /* PARAM: at the address in [bp+disp]; IND: at the address in seg:disp */
    enum { DATA, BP, SI, PARAM, BX, ESBX, IND };
    unsigned char base;
    unsigned seg;       /* DATA, BX: OMF segment index (BX: 0 = none) */
    int disp;           /* offset in the segment, or displacement */
    int off;            /* PARAM, IND: offset from the address */
};

/* The operand n bytes further */
inline Mem memPlus(Mem m, int n)
{
    if (m.base == Mem::PARAM || m.base == Mem::IND)
        m.off += n;
    else
        m.disp += n;
    return m;
}

class CodeBuf {
public:
    enum { SIZE = 1024, MAX_FIX = 64, LABEL_BLOCK = 1024, MAX_BLOCKS = 64 };

    /* seg: the code segment; group: DGROUP, the frame of data fixups */
    CodeBuf(OmfWriter &w, unsigned seg, unsigned group);
    ~CodeBuf();

    unsigned pc() const { return base_ + len_; }
    /* Out of memory, or more than 64 KB of code */
    bool failed() const { return failed_; }

    /* Room for n bytes and a few fixups without a flush in between
       (sequences with short jumps over a few bytes). */
    void ensure(unsigned n, int fixups = 4);
    void flush();

    void byte(unsigned b);
    void word(unsigned w);
    /* A word that the linker computes (the fixup applies to it) */
    void fixWord(unsigned w, const OmfFixup &f);
    /* Offset of seg:disp in DGROUP, as a word */
    void dataOffset(unsigned seg, unsigned disp);
    /* Offset of an external variable in DGROUP, as a word */
    void extOffset(unsigned extIndex);

    /* Instructions */
    void movRegImm(int r, unsigned imm);
    void movRegReg(int d, int s);
    void movRegMem(int r, const Mem &m);
    void movMemReg(const Mem &m, int r);
    void movMemImm(const Mem &m, unsigned imm);
    /* mov r, offset DGROUP:seg:disp */
    void movRegOffset(int r, unsigned seg, unsigned disp);
    void aluRegReg(int op, int d, int s);
    void aluRegMem(int op, int r, const Mem &m);
    void aluRegImm(int op, int r, int imm);
    void aluMemImm(int op, const Mem &m, int imm);
    void group3Reg(int op, int r);
    void group3Mem(int op, const Mem &m);
    void incDecMem(bool dec, const Mem &m);
    void xchgRegMem(int r, const Mem &m);
    void push(int r);
    void pushMem(const Mem &m);
    void pop(int r);
    void leaRegMem(int r, const Mem &m);
    /* r = near address of m */
    void loadAddr(int r, const Mem &m);
    /* push cs / push ds */
    void pushCS() { byte(0x0E); }
    void pushDS() { byte(0x1E); }
    void pushES() { byte(0x06); }
    void popES() { byte(0x07); }
    void nop() { byte(0x90); }
    /* mov sreg, m / mov m, sreg */
    void movSegMem(int sreg, const Mem &m);
    void movMemSeg(const Mem &m, int sreg);
    /* shl r, 1 (n times) */
    void shlReg(int r, int n);
    void cwd() { byte(0x99); }
    void callFar(unsigned extIndex);
    void jmpFar(unsigned extIndex);
    void retNear() { byte(0xC3); }
    void retFar(unsigned n);

    /* 8087 instructions, written as the floating-point emulator
       interrupts of the Microsoft runtime, as BC does: INT 34h-3Bh stand
       for ESC 0-7 (opcodes D8h-DFh) and are followed by the ModR/M byte;
       INT 3Ch is an ESC with an ES: override (the opcode byte follows);
       INT 3Dh is FWAIT. The runtime handles them (and patches them into
       real 8087 instructions when a coprocessor is present).
       fpuMem: ESC esc (0-7), reg field r, memory operand m (es:[bx]
       included); fpuReg: ESC esc with a register ModR/M byte. */
    void fpuMem(int esc, int r, const Mem &m);
    void fpuReg(int esc, unsigned modrmByte);
    void fwait();

    /* Rewrites a word already emitted at offset at (e.g. a frame size) */
    void patchWord(unsigned at, unsigned value);

    /* Short jump over the next bytes: returns the site, see land() */
    unsigned jccShort(int cc);
    unsigned jmpShort();
    /* Makes the short jump at site go to pc() (no flush in between). */
    void land(unsigned site);

    /* Labels: numbers from 1 */
    unsigned newLabel();
    void bind(unsigned label);
    bool bound(unsigned label) const { return offset(label) != UNBOUND; }
    void jmp(unsigned label);
    void jcc(int cc, unsigned label);
    void call(unsigned label);
    /* The offset of a label, as a word (ON GOTO tables) */
    void address(unsigned label);
    /* Uses of labels that are still not placed */
    unsigned pending() const { return npend_; }

private:
    enum { UNBOUND = 0xFFFF, P_REL16 = 0, P_ABS16 = 1 };

    struct Fix {
        unsigned pos;
        OmfFixup f;
    };

    struct Pending {
        unsigned label;
        unsigned site;
        unsigned char kind;
    };

    CodeBuf(const CodeBuf &);
    CodeBuf &operator=(const CodeBuf &);

    void modrm(int reg, const Mem &m);
    /* PARAM: loads SI and returns [si + off]; others unchanged */
    Mem resolve(const Mem &m);
    unsigned offset(unsigned label) const;
    void setOffset(unsigned label, unsigned off);
    void addPending(unsigned label, unsigned site, int kind);

    OmfWriter &w_;
    unsigned seg_;
    unsigned group_;
    bool failed_;
    unsigned base_;
    unsigned len_;
    unsigned char buf_[SIZE];
    int nfix_;
    Fix fix_[MAX_FIX];
    /* Label offsets, in blocks of LABEL_BLOCK */
    unsigned short *labels_[MAX_BLOCKS];
    unsigned nlabels_;
    Pending *pend_;
    unsigned npend_;
    unsigned pendCap_;
};

} // namespace b16

#endif
