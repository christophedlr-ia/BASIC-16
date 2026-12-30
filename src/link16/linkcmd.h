/*
 * LINK16 - the command: command line, prompts and response files, as MS
 * LINK 5.10.
 *
 *   LINK16 A+B            asks for the run file, the map file...
 *   LINK16 A+B,X,NUL;     ';': default values for the others
 *   LINK16 @LINK.RSP      each line of the file answers a prompt
 *
 * An answer is a piece of command line: it may hold switches, several
 * fields separated by ',' or a final ';', and a final '+' asks for the
 * rest of the field. An empty answer is the default value.
 */
#ifndef B16_LINKCMD_H
#define B16_LINKCMD_H

#include <stdio.h>

#include "../common/cmdline.h"

namespace b16 {

/* A line without its end; false at the end of the file. A longer line is
   cut. */
bool readLine(FILE *f, char *buf, int size);

class LinkCmd {
public:
    /* 'in' (not owned): the answers when no response file gives them */
    explicit LinkCmd(FILE *in);

    /* False after an error, already reported */
    bool run(int argc, const char *const *argv);
    bool run(const char *text);

    const CmdLine &line() const { return line_; }
    /* The map field is empty but opened by a ',': a map file named after
       the run file (LINK16 A,,;) */
    bool mapByComma() const;

private:
    enum { LAST_FIELD = 4, MAX_NESTED = 4, LINE_SIZE = 512 };

    bool text(const char *p, int depth);
    bool responseFile(const char *name, int depth);
    bool answer(const char *p, int depth);
    void endLine();
    bool wanted() const;        /* another answer is needed */
    void prompt();
    bool check(CmdError e);
    int askedField() const;

    CmdLine line_;
    FILE *in_;
    bool advance_;              /* the next answer is for the next field */
    int noObjects_;             /* empty answers to the first prompt */
};

} // namespace b16

#endif
