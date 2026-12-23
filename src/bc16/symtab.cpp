/*
 * BASIC-16 - symbol table.
 */
#include "symtab.h"

#include <stdlib.h>
#include <string.h>

namespace b16 {

static char upperc(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

unsigned hashName(const char *name)
{
    unsigned h = 0;
    for (; *name; ++name)
        h = (h << 3) + h + (unsigned char)upperc(*name);
    return h;
}

bool equalNames(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b)
        if (upperc(*a) != upperc(*b))
            return false;
    return *a == *b;
}

void upperName(char *out, int size, const char *text, int len)
{
    int i;
    for (i = 0; i < len && i < size - 1; ++i)
        out[i] = upperc(text[i]);
    out[i] = '\0';
}

SymTable::SymTable()
{
    for (int i = 0; i < BUCKETS; ++i)
        buckets_[i] = 0;
}

SymTable::~SymTable()
{
    clear();
}

void SymTable::clear()
{
    for (int i = 0; i < BUCKETS; ++i) {
        Symbol *s = buckets_[i];
        while (s) {
            Symbol *n = s->next;
            destroy(s);
            s = n;
        }
        buckets_[i] = 0;
    }
}

Symbol *SymTable::create(const char *name, SymKind kind)
{
    unsigned len = (unsigned)strlen(name);
    Symbol *s = (Symbol *)malloc(sizeof(Symbol) + len);
    if (!s)
        return 0;
    memset(s, 0, sizeof(Symbol));
    s->kind = (unsigned char)kind;
    for (unsigned i = 0; i <= len; ++i)
        s->name[i] = upperc(name[i]);
    return s;
}

void SymTable::destroy(Symbol *s)
{
    Symbol *e = s->elems;
    while (e) {
        Symbol *n = e->next;
        destroy(e);
        e = n;
    }
    if (s->value) {
        if (s->value->s)
            free((void *)s->value->s);
        free(s->value);
    }
    free(s->params);
    free(s);
}

Symbol *SymTable::add(const char *name, SymKind kind)
{
    Symbol *s = create(name, kind);
    if (!s)
        return 0;
    unsigned h = hashName(name) % BUCKETS;
    s->next = buckets_[h];
    buckets_[h] = s;
    return s;
}

Symbol *SymTable::find(const char *name, SymKind kind) const
{
    for (Symbol *s = buckets_[hashName(name) % BUCKETS]; s; s = s->next)
        if (s->kind == kind && equalNames(s->name, name))
            return s;
    return 0;
}

Symbol *SymTable::findNext(Symbol *from)
{
    for (Symbol *s = from->next; s; s = s->next)
        if (s->kind == from->kind && equalNames(s->name, from->name))
            return s;
    return 0;
}

} // namespace b16
