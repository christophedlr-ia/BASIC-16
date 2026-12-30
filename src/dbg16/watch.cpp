/*
 * DBG16 - conditions and watched expressions (see watch.h).
 */
#include "watch.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

/* The start of a text */
struct Short : public Sink {
    char *buf;
    unsigned n, size;
    Short(char *b, unsigned s) : buf(b), n(0), size(s) { b[0] = '\0'; }
    virtual void put(const char *text)
    {
        while (*text && n < size - 1)
            buf[n++] = *text++;
        buf[n] = '\0';
        if (*text)
            strcpy(buf + size - 4, "...");
    }
};

Watcher::Watcher(Engine &e, Vars &v, Eval &x)
    : e_(e), vars_(v), eval_(x), noting_(0), trouble_(0)
{
    watches_ = (Watch *)calloc(WATCHES, sizeof(Watch));
    conditions_ = (Condition *)calloc(CONDITIONS, sizeof(Condition));
    if (watches_ && conditions_)
        e.judge = this;
}

Watcher::~Watcher()
{
    e_.judge = 0;
    free(watches_);
    free(conditions_);
}

/* ------------------------------------------------------------------ */
/* Conditions */

const char *Watcher::condition(int number) const
{
    for (int i = 0; conditions_ && i < CONDITIONS; ++i)
        if (conditions_[i].number == number)
            return conditions_[i].text;
    return 0;
}

const char *Watcher::setCondition(Breakpoint &b, const char *text)
{
    int i;
    Condition *c = 0;
    if (strlen(text) >= EXPR_TEXT)
        return "The condition is too long";
    if (!conditions_)
        return "Out of memory";
    for (i = 0; i < CONDITIONS; ++i)
        if (conditions_[i].number == b.number)
            c = &conditions_[i];
    if (!*text) {
        if (c)
            c->number = 0;
        b.conditional = false;
        return 0;
    }
    /* a free place, or that of a breakpoint which is no more */
    for (i = 0; !c && i < CONDITIONS; ++i)
        if (!conditions_[i].number || !e_.findBreak(conditions_[i].number))
            c = &conditions_[i];
    if (!c)
        return "Too many conditions";
    c->number = b.number;
    strcpy(c->text, text);
    b.conditional = true;
    return 0;
}

bool Watcher::isTrue(const char *text, const Frame &f, const char *&err)
{
    static Val v;
    err = eval_.run(text, f, v);
    if (!err && (v.array || !isNumeric(v.base)))
        err = "Type mismatch";
    bool yes = !err && v.n.m != 0;
    eval_.release();
    return yes;
}

bool Watcher::holds(int number)
{
    const char *text = condition(number), *err = 0;
    Frame f;
    trouble_ = 0;
    if (!text)
        return true;
    if (!e_.frame(f))
        return true;
    if (isTrue(text, f, err))
        return true;
    if (!err)
        return false;
    /* the person must know */
    strncpy(troubleText_, err, sizeof troubleText_ - 1);
    troubleText_[sizeof troubleText_ - 1] = '\0';
    trouble_ = troubleText_;
    return true;
}

/* ------------------------------------------------------------------ */
/* Watched expressions */

unsigned long Watcher::bytes(U16 seg, U16 off, U16 len)
{
    const U8 __far *p = (const U8 __far *)((unsigned long)seg << 16 | off);
    unsigned long v = 0;
    if (len <= 4) {
        while (len--)
            v = v << 8 | *p++;
    } else {
        while (len--)
            v = v * 65599UL + *p++;
    }
    return v;
}

void Watcher::note(U16 seg, U16 off, U16 len)
{
    Watch &w = *noting_;
    /* two exact halves rather than a sum */
    if (len > 4 && len <= 8) {
        note(seg, off, 4);
        note(seg, (U16)(off + 4), (U16)(len - 4));
        return;
    }
    for (int i = 0; i < w.ncells; ++i)
        if (w.cells[i].seg == seg && w.cells[i].off == off &&
            w.cells[i].len == len)
            return;
    if (w.ncells == Watch::CELLS) {
        w.always = true;
        return;
    }
    Watch::Cell &c = w.cells[w.ncells++];
    c.seg = seg;
    c.off = off;
    c.len = len;
    c.value = bytes(seg, off, len);
}

/* Its procedure has not returned */
bool Watcher::alive(const Watch &w) const
{
    if (!w.framed)
        return true;
    if (t_regs.sp > w.f.bp)
        return false;
    for (int i = 0; i < 3; ++i)
        if (Target::wordAt(t_regs.ss, (U16)(w.f.bp + 2 * i)) != w.back[i])
            return false;
    return true;
}

bool Watcher::moved(const Watch &w) const
{
    if (w.fresh || w.always || !alive(w))
        return true;
    for (int i = 0; i < w.ncells; ++i) {
        const Watch::Cell &c = w.cells[i];
        if (bytes(c.seg, c.off, c.len) != c.value)
            return true;
    }
    return false;
}

bool Watcher::look()
{
    for (int i = 0; i < WATCHES; ++i)
        if (watches_[i].number && watches_[i].enabled && moved(watches_[i]))
            return true;
    return false;
}

/* The value and what it was read from. An error is a value too: an array
   may be dimensioned later. */
const char *Watcher::evaluate(Watch &w)
{
    static Val v;
    Short to(w.shown, sizeof w.shown);
    w.ncells = 0;
    w.always = false;
    noting_ = &w;
    vars_.tracker = this;
    vars_.framed = false;
    eval_.pure = true;
    const char *err = eval_.run(w.text, w.f, v);
    vars_.tracker = 0;
    if (!err && (v.array || !(isNumeric(v.base) || isStringType(v.base) ||
                              v.base == TB_OBJECT)))
        err = "Only a number, a string or an object can be watched";
    w.kind = (U8)TB_NONE;
    w.len = w.object = 0;
    w.sum = 0;
    memset(&w.n, 0, sizeof w.n);
    if (err) {
        const U8 *t = (const U8 *)err;
        w.sum = bytes((U16)((unsigned long)t >> 16), (U16)(unsigned long)t,
                      (U16)strlen(err));
        to.put("(");
        to.put(err);
        to.put(")");
    } else {
        w.kind = isStringType(v.base) ? (U8)TB_STRING : v.base;
        if (isNumeric(v.base)) {
            w.n = v.n;
        } else if (v.base == TB_OBJECT) {
            w.object = v.object;
        } else {
            w.len = v.len;
            w.sum = bytes((U16)((unsigned long)v.s >> 16),
                          (U16)(unsigned long)v.s, v.len);
        }
        vars_.show(v, to);
    }
    eval_.release();
    eval_.pure = false;
    w.fresh = false;
    return err;
}

static bool sameValue(const Watch &a, const Watch &b)
{
    return a.kind == b.kind && a.len == b.len && a.object == b.object &&
           a.sum == b.sum && a.n.neg == b.n.neg && a.n.m == b.n.m &&
           a.n.e == b.n.e && a.n.special == b.n.special;
}

bool Watcher::changed()
{
    static Watch was;
    bool any = false;
    for (int i = 0; i < WATCHES; ++i) {
        Watch &w = watches_[i];
        if (!w.number || !w.enabled || !moved(w))
            continue;
        if (!alive(w)) {
            w.enabled = false;
            w.gone = w.hit = any = true;
            continue;
        }
        was = w;
        evaluate(w);
        if (was.fresh || sameValue(was, w))
            continue;
        if (w.condition[0]) {
            const char *err;
            if (!isTrue(w.condition, w.f, err) && !err)
                continue;
        }
        if (!w.hit)
            strcpy(w.old, was.shown);
        w.hit = any = true;
    }
    if (any)
        update();
    return any;
}

const char *Watcher::add(const char *text, const char *condition,
                         const Frame &f, Watch *&w)
{
    w = 0;
    if (!*text)
        return "watch EXPRESSION [if CONDITION]";
    if (strlen(text) >= EXPR_TEXT || strlen(condition) >= EXPR_TEXT)
        return "The expression is too long";
    if (!watches_)
        return "Out of memory";
    for (int i = 0; i < WATCHES && !w; ++i)
        if (!watches_[i].number)
            w = &watches_[i];
    if (!w)
        return "Too many watched expressions";
    memset(w, 0, sizeof *w);
    strcpy(w->text, text);
    strcpy(w->condition, condition);
    w->f = f;
    const char *err = evaluate(*w);
    w->framed = vars_.framed;
    if (err)
        return err;
    if (w->framed)
        for (int k = 0; k < 3; ++k)
            w->back[k] = Target::wordAt(t_regs.ss, (U16)(f.bp + 2 * k));
    w->number = e_.newNumber();
    w->enabled = true;
    update();
    return 0;
}

Watch *Watcher::find(int number)
{
    for (int i = 0; watches_ && number && i < WATCHES; ++i)
        if (watches_[i].number == number)
            return &watches_[i];
    return 0;
}

void Watcher::update()
{
    watching = false;
    for (int i = 0; watches_ && i < WATCHES; ++i)
        if (watches_[i].number && watches_[i].enabled)
            watching = true;
}

void Watcher::restart()
{
    for (int i = 0; watches_ && i < WATCHES; ++i) {
        Watch &w = watches_[i];
        w.fresh = true;
        w.hit = false;
        if (w.framed)
            w.number = 0;
    }
    update();
}

} // namespace b16
