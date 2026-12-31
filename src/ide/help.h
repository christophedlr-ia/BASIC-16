/*
 * IDE16 - the help: the pages of IDE16.HLP, and the window that shows them.
 *
 * The file is a text (src/ide/ide16.hlp), at most 72 characters in a line:
 *
 *   = NAME, OTHER NAME   begins a page, after an empty line; the names are
 *                        those of the index. Without small letters: a word
 *                        of the language
 *   # Title              the line after it
 *   ! Heading
 *   | program            lines that follow each other: a whole program
 *   > output             what it prints
 *   {NAME}               anywhere else: a link
 *
 * tests/ide/hlpcheck.sh builds and runs the programs.
 */
#ifndef B16_IDE_HELP_H
#define B16_IDE_HELP_H

#include "window.h"

#include <stdio.h>

namespace b16 {

struct HelpPage {
    const char *title;
    int first, count;                   /* its lines */
};

/* As a list: the index, sorted */
class Help : public Items {
public:
    Help() : text_(0), line_(0), page_(0), name_(0), pages_(0), names_(0) {}
    virtual ~Help();
    /* False: no memory, or not such a file */
    bool load(FILE *f);
    int pages() const { return pages_; }
    const HelpPage &page(int i) const { return page_[i]; }
    const char *line(int i) const { return line_[i]; }
    /* The page of a name of n characters, whatever the capitals; -1. word:
       only a word of the language */
    int find(const char *name, int n, bool word = false) const;
    /* The word at column col of a line of BASIC, with those around it:
       "LINE INPUT #". -1: no page; buf: the word alone */
    int find(const char *s, int n, int col, char *buf, int size) const;
    /* In the index: the first name that is not before this one */
    int nearest(const char *name) const;
    const char *name(int i) const { return name_[i].text; }
    int pageOf(int i) const { return name_[i].page; }
    virtual int count() { return names_; }
    virtual void item(int i, char *buf, int size);
private:
    struct Name {
        const char *text;
        int page;
    };
    static int order(const void *a, const void *b);
    char *text_;
    const char **line_;
    HelpPage *page_;
    Name *name_;
    int pages_, names_;
};

class HelpWindow : public Window {
public:
    /* *owner becomes 0 when the window is deleted */
    HelpWindow(const Help &help, HelpWindow **owner, int rows);
    virtual ~HelpWindow() { *owner_ = 0; }
    /* text: the line that begins with it is shown first */
    void go(int page, const char *text = 0);
    int page() const { return at_.page; }
    /* The programs of the page (malloc); 0: none */
    char *programs(int &n) const;
    virtual void draw(Screen &s, bool active);
    virtual bool key(Key k);
    virtual void mouse(const Event &e);
    virtual const char *hint();
private:
    enum { LINKS = 60, PAST = 20 };
    struct Link {
        int line, col, len, page;       /* col: as it is shown */
    };
    struct Place {
        int page, top, link;            /* link -1: none */
    };
    void open(const Place &p);
    void follow(int link);
    void back();
    void scroll(int to);
    void nextLink(int by);
    const Help &help_;
    HelpWindow **owner_;
    Place at_, past_[PAST];
    int pasts_;
    Link link_[LINKS];
    int links_;
};

/* A line as it is shown, without the marks of its links, whose places are
   given in link (LINE_LINKS of them at most); its length */
enum { LINE_LINKS = 8 };
struct LinkSpan {
    int col, len;
    const char *name;                   /* in s */
};
int plainLine(const char *s, char *out, int size, LinkSpan *link = 0,
              int *links = 0);

} // namespace b16

#endif
