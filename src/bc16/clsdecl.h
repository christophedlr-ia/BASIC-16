/*
 * BASIC-16 - the declarations of the classes of a source file (BC16 /ZB):
 * what another module needs, DECLARE CLASS ... END CLASS, for a .BI file.
 */
#ifndef B16_CLSDECL_H
#define B16_CLSDECL_H

#include "source.h"

namespace b16 {

/* The first line of such a file: one without it is not replaced */
extern const char declMark[];

/*
 * Only the text is read, statement by statement: no name is looked up, so
 * that classes may refer to each other, and $INCLUDE files are not opened.
 */
class ClassDecls {
public:
    ClassDecls();
    ~ClassDecls();
    /* False: out of memory */
    bool read(Source &src);
    int classes() const { return classes_; }
    const char *text() const { return out_ ? out_ : ""; }
    int length() const { return used_; }

private:
    enum { LINE = 1024 };
    void statement(char *s);
    void member(char *s);
    void heading(char *s, bool function);
    void list(char *p);
    void defType(const char *s, char type);
    void put(const char *s, int n);
    void put(const char *s);
    char *out_;
    int used_, size_;
    bool failed_;
    int classes_;
    bool inClass_, inProperty_, abstract_;
    const char *end_;                   /* in a body, up to END of this */
    char types_[26];
    char line_[LINE];
};

} // namespace b16

#endif
