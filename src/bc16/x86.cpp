/*
 * BASIC-16 - 16-bit x86 code buffer.
 */
#include "x86.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

CodeBuf::CodeBuf(OmfWriter &w, unsigned seg, unsigned group)
    : w_(w), seg_(seg), group_(group), failed_(false), base_(0), len_(0),
      nfix_(0), nlabels_(0), pend_(0), npend_(0), pendCap_(0)
{
    for (int i = 0; i < MAX_BLOCKS; ++i)
        labels_[i] = 0;
}

CodeBuf::~CodeBuf()
{
    for (int i = 0; i < MAX_BLOCKS; ++i)
        free(labels_[i]);
    free(pend_);
}

void CodeBuf::ensure(unsigned n, int fixups)
{
    if (len_ + n > SIZE || nfix_ + fixups > MAX_FIX)
        flush();
}

void CodeBuf::flush()
{
    unsigned p = 0;
    for (int i = 0; i <= nfix_; ++i) {
        unsigned end = i < nfix_ ? fix_[i].pos : len_;
        if (end > p)
            w_.data(seg_, base_ + p, buf_ + p, end - p,
                    i > 0 ? &fix_[i - 1].f : 0);
        else if (i > 0)
            /* fixup on the last bytes: never empty, see fixWord */
            ;
        p = end;
    }
    if ((unsigned long)base_ + len_ > 0xFFF0UL)
        failed_ = true;
    base_ += len_;
    len_ = 0;
    nfix_ = 0;
}

void CodeBuf::byte(unsigned b)
{
    if (len_ >= SIZE)
        flush();
    buf_[len_++] = (unsigned char)b;
}

void CodeBuf::word(unsigned w)
{
    byte(w & 0xFF);
    byte((w >> 8) & 0xFF);
}

void CodeBuf::fixWord(unsigned w, const OmfFixup &f)
{
    if (len_ + 4 > SIZE || nfix_ >= MAX_FIX)
        flush();
    fix_[nfix_].pos = len_;
    fix_[nfix_].f = f;
    ++nfix_;
    word(w);
}

void CodeBuf::dataOffset(unsigned seg, unsigned disp)
{
    OmfFixup f;
    f.loc = OMF_LOC_OFFSET;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = group_;
    f.targetMethod = OMF_M_SEGMENT;
    f.targetIndex = seg;
    f.displacement = (long)(disp & 0xFFFFu);  /* 16-bit, as on DOS */
    fixWord(0, f);
}

void CodeBuf::extOffset(unsigned extIndex)
{
    OmfFixup f;
    f.loc = OMF_LOC_OFFSET;
    f.selfRelative = false;
    f.frameMethod = OMF_M_GROUP;
    f.frameIndex = group_;
    f.targetMethod = OMF_M_EXTERNAL;
    f.targetIndex = extIndex;
    f.displacement = 0;
    fixWord(0, f);
}

/* ---------------------------------------------------------------- */

Mem CodeBuf::resolve(const Mem &m)
{
    if (m.base == Mem::ESBX) {
        byte(0x26);                         /* es: */
        Mem r = m;
        r.base = Mem::BX;
        r.seg = 0;
        return r;
    }
    if (m.base != Mem::PARAM && m.base != Mem::IND)
        return m;
    Mem p;
    p.base = m.base == Mem::IND ? Mem::DATA : Mem::BP;
    p.seg = m.base == Mem::IND ? m.seg : 0;
    p.disp = m.disp;
    p.off = 0;
    movRegMem(R_SI, p);
    Mem r;
    r.base = Mem::SI;
    r.seg = 0;
    r.disp = m.off;
    r.off = 0;
    return r;
}

void CodeBuf::loadAddr(int r, const Mem &m)
{
    switch (m.base) {
    case Mem::DATA:
        movRegOffset(r, m.seg, (unsigned)m.disp);
        break;
    case Mem::IND:
    case Mem::PARAM: {
        Mem p;
        p.base = m.base == Mem::IND ? Mem::DATA : Mem::BP;
        p.seg = m.base == Mem::IND ? m.seg : 0;
        p.disp = m.disp;
        p.off = 0;
        movRegMem(r, p);
        if (m.off)
            aluRegImm(A_ADD, r, m.off);
        break;
    }
    default:
        leaRegMem(r, m);
        break;
    }
}

void CodeBuf::modrm(int reg, const Mem &m)
{
    reg = (reg & 7) << 3;
    switch (m.base) {
    case Mem::DATA:
        byte(0x06 | reg);
        dataOffset(m.seg, (unsigned)m.disp);
        break;
    case Mem::BP:
        if (m.disp >= -128 && m.disp <= 127) {
            byte(0x46 | reg);
            byte((unsigned)m.disp & 0xFF);
        } else {
            byte(0x86 | reg);
            word((unsigned)m.disp);
        }
        break;
    case Mem::BX:
        if (m.seg) {
            byte(0x87 | reg);
            dataOffset(m.seg, (unsigned)m.disp);
        } else if (m.disp == 0) {
            byte(0x07 | reg);
        } else if (m.disp >= -128 && m.disp <= 127) {
            byte(0x47 | reg);
            byte((unsigned)m.disp & 0xFF);
        } else {
            byte(0x87 | reg);
            word((unsigned)m.disp);
        }
        break;
    default: /* SI */
        if (m.disp == 0) {
            byte(0x04 | reg);
        } else if (m.disp >= -128 && m.disp <= 127) {
            byte(0x44 | reg);
            byte((unsigned)m.disp & 0xFF);
        } else {
            byte(0x84 | reg);
            word((unsigned)m.disp);
        }
        break;
    }
}

void CodeBuf::fpuMem(int esc, int r, const Mem &mem)
{
    if (mem.base == Mem::ESBX) {
        Mem m = mem;
        m.base = Mem::BX;
        m.seg = 0;
        ensure(7);
        byte(0xCD);
        byte(0x3C);
        byte(0xD8 + (unsigned)esc);
        modrm(r, m);
        return;
    }
    Mem m = resolve(mem);
    ensure(6);
    byte(0xCD);
    byte(0x34 + (unsigned)esc);
    modrm(r, m);
}

void CodeBuf::fpuReg(int esc, unsigned modrmByte)
{
    ensure(3);
    byte(0xCD);
    byte(0x34 + (unsigned)esc);
    byte(modrmByte);
}

void CodeBuf::fwait()
{
    ensure(2);
    byte(0xCD);
    byte(0x3D);
}

void CodeBuf::movRegImm(int r, unsigned imm)
{
    ensure(3);
    byte(0xB8 + r);
    word(imm);
}

void CodeBuf::movRegReg(int d, int s)
{
    ensure(2);
    byte(0x8B);
    byte(0xC0 | (d << 3) | s);
}

void CodeBuf::movRegMem(int r, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x8B);
    modrm(r, m);
}

void CodeBuf::movMemReg(const Mem &mem, int r)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x89);
    modrm(r, m);
}

void CodeBuf::movMemImm(const Mem &mem, unsigned imm)
{
    Mem m = resolve(mem);
    ensure(6);
    byte(0xC7);
    modrm(0, m);
    word(imm);
}

void CodeBuf::movRegOffset(int r, unsigned seg, unsigned disp)
{
    ensure(3);
    byte(0xB8 + r);
    dataOffset(seg, disp);
}

void CodeBuf::aluRegReg(int op, int d, int s)
{
    ensure(2);
    byte((op << 3) | 3);
    byte(0xC0 | (d << 3) | s);
}

void CodeBuf::aluRegMem(int op, int r, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte((op << 3) | 3);
    modrm(r, m);
}

void CodeBuf::aluRegImm(int op, int r, int imm)
{
    ensure(4);
    if (imm >= -128 && imm <= 127) {
        byte(0x83);
        byte(0xC0 | (op << 3) | r);
        byte((unsigned)imm & 0xFF);
    } else if (r == R_AX) {
        byte((op << 3) | 5);
        word((unsigned)imm);
    } else {
        byte(0x81);
        byte(0xC0 | (op << 3) | r);
        word((unsigned)imm);
    }
}

void CodeBuf::aluMemImm(int op, const Mem &mem, int imm)
{
    Mem m = resolve(mem);
    ensure(6);
    if (imm >= -128 && imm <= 127) {
        byte(0x83);
        modrm(op, m);
        byte((unsigned)imm & 0xFF);
    } else {
        byte(0x81);
        modrm(op, m);
        word((unsigned)imm);
    }
}

void CodeBuf::group3Reg(int op, int r)
{
    ensure(2);
    byte(0xF7);
    byte(0xC0 | (op << 3) | r);
}

void CodeBuf::group3Mem(int op, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0xF7);
    modrm(op, m);
}

void CodeBuf::incDecMem(bool dec, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0xFF);
    modrm(dec ? 1 : 0, m);
}

void CodeBuf::xchgRegMem(int r, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x87);
    modrm(r, m);
}

void CodeBuf::leaRegMem(int r, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x8D);
    modrm(r, m);
}

void CodeBuf::movSegMem(int sreg, const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x8E);
    modrm(sreg, m);
}

void CodeBuf::movMemSeg(const Mem &mem, int sreg)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0x8C);
    modrm(sreg, m);
}

void CodeBuf::shlReg(int r, int n)
{
    for (int i = 0; i < n; ++i) {
        ensure(2);
        byte(0xD1);
        byte(0xE0 | r);
    }
}

void CodeBuf::retFar(unsigned n)
{
    ensure(3);
    if (n == 0) {
        byte(0xCB);
        return;
    }
    byte(0xCA);
    word(n);
}

void CodeBuf::push(int r)
{
    byte(0x50 + r);
}

void CodeBuf::pushMem(const Mem &mem)
{
    Mem m = resolve(mem);
    ensure(4);
    byte(0xFF);
    modrm(6, m);
}

void CodeBuf::pop(int r)
{
    byte(0x58 + r);
}

void CodeBuf::jmpFar(unsigned extIndex)
{
    ensure(5);
    byte(0xEA);
    OmfFixup f;
    f.loc = OMF_LOC_POINTER;
    f.selfRelative = false;
    f.frameMethod = OMF_M_TARGET;
    f.frameIndex = 0;
    f.targetMethod = OMF_M_EXTERNAL;
    f.targetIndex = extIndex;
    f.displacement = 0;
    fixWord(0, f);
    word(0);
}

void CodeBuf::callFar(unsigned extIndex)
{
    ensure(5);
    byte(0x9A);
    OmfFixup f;
    f.loc = OMF_LOC_POINTER;
    f.selfRelative = false;
    f.frameMethod = OMF_M_TARGET;
    f.frameIndex = 0;
    f.targetMethod = OMF_M_EXTERNAL;
    f.targetIndex = extIndex;
    f.displacement = 0;
    fixWord(0, f);
    word(0);
}

/* ---------------------------------------------------------------- */

unsigned CodeBuf::jccShort(int cc)
{
    byte(0x70 + cc);
    byte(0);
    return pc() - 1;
}

unsigned CodeBuf::jmpShort()
{
    byte(0xEB);
    byte(0);
    return pc() - 1;
}

void CodeBuf::land(unsigned site)
{
    /* The caller reserved the room with ensure(): site is in the buffer. */
    unsigned d = pc() - (site + 1);
    if (site < base_ || d > 127) {
        failed_ = true;
        return;
    }
    buf_[site - base_] = (unsigned char)d;
}

unsigned CodeBuf::offset(unsigned label) const
{
    unsigned i = label - 1;
    unsigned short *b = labels_[i / LABEL_BLOCK];
    return b ? b[i % LABEL_BLOCK] : UNBOUND;
}

void CodeBuf::setOffset(unsigned label, unsigned off)
{
    unsigned i = label - 1;
    labels_[i / LABEL_BLOCK][i % LABEL_BLOCK] = (unsigned short)off;
}

unsigned CodeBuf::newLabel()
{
    unsigned i = nlabels_;
    if (i >= 0xFFFFu) {           /* LABEL_BLOCK * MAX_BLOCKS - 1 */
        failed_ = true;
        return 1;
    }
    if (i % LABEL_BLOCK == 0) {
        unsigned short *b = (unsigned short *)
            malloc(LABEL_BLOCK * sizeof(unsigned short));
        if (!b) {
            failed_ = true;
            return 1;
        }
        for (unsigned k = 0; k < LABEL_BLOCK; ++k)
            b[k] = UNBOUND;
        labels_[i / LABEL_BLOCK] = b;
    }
    ++nlabels_;
    return nlabels_;
}

void CodeBuf::addPending(unsigned label, unsigned site, int kind)
{
    if (npend_ == pendCap_) {
        unsigned cap = pendCap_ ? pendCap_ * 2 : 64;
        Pending *p = (Pending *)realloc(pend_, cap * sizeof(Pending));
        if (!p) {
            failed_ = true;
            return;
        }
        pend_ = p;
        pendCap_ = cap;
    }
    pend_[npend_].label = label;
    pend_[npend_].site = site;
    pend_[npend_].kind = (unsigned char)kind;
    ++npend_;
}

void CodeBuf::patchWord(unsigned at, unsigned value)
{
    if (at >= base_) {
        buf_[at - base_] = (unsigned char)(value & 0xFF);
        buf_[at - base_ + 1] = (unsigned char)((value >> 8) & 0xFF);
        return;
    }
    unsigned char b[2];
    b[0] = (unsigned char)(value & 0xFF);
    b[1] = (unsigned char)((value >> 8) & 0xFF);
    /* The two bytes may straddle the buffer start: write them apart. */
    if (at + 1 >= base_ && at + 1 - base_ < len_) {
        w_.patch(seg_, at, b, 1);
        buf_[0] = b[1];
    } else {
        w_.patch(seg_, at, b, 2);
    }
}

void CodeBuf::bind(unsigned label)
{
    unsigned here = pc();
    setOffset(label, here);
    for (unsigned i = 0; i < npend_;) {
        if (pend_[i].label != label) {
            ++i;
            continue;
        }
        unsigned site = pend_[i].site;
        if (pend_[i].kind == P_REL16)
            patchWord(site, here - (site + 2));
        else
            patchWord(site, here);
        pend_[i] = pend_[--npend_];
    }
}

void CodeBuf::jmp(unsigned label)
{
    ensure(3);
    unsigned target = offset(label);
    if (target != UNBOUND) {
        int d = (int)(target - (pc() + 2));
        if (d >= -128) {
            byte(0xEB);
            byte((unsigned)d & 0xFF);
            return;
        }
        byte(0xE9);
        word(target - (pc() + 2));
        return;
    }
    byte(0xE9);
    addPending(label, pc(), P_REL16);
    word(0);
}

void CodeBuf::jcc(int cc, unsigned label)
{
    ensure(5);
    unsigned target = offset(label);
    if (target != UNBOUND) {
        int d = (int)(target - (pc() + 2));
        if (d >= -128) {
            byte(0x70 + cc);
            byte((unsigned)d & 0xFF);
            return;
        }
    }
    /* Jcc has only an 8-bit displacement: the opposite condition jumps
       over a near JMP. */
    byte(0x70 + (cc ^ 1));
    byte(3);
    jmp(label);
}

void CodeBuf::call(unsigned label)
{
    ensure(3);
    byte(0xE8);
    unsigned target = offset(label);
    if (target != UNBOUND) {
        word(target - (pc() + 2));
        return;
    }
    addPending(label, pc(), P_REL16);
    word(0);
}

void CodeBuf::address(unsigned label)
{
    ensure(2);
    unsigned target = offset(label);
    if (target != UNBOUND) {
        word(target);
        return;
    }
    addPending(label, pc(), P_ABS16);
    word(0);
}

} // namespace b16
