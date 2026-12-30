/*
 * LINK16 - command line, prompts and response files.
 */
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "linkcmd.h"
#include "../common/path.h"
#include "../common/platform.h"

namespace b16 {

bool readLine(FILE *f, char *buf, int size)
{
    int n = 0, c;
    fflush(stdout);
    while ((c = getc(f)) != EOF && c != '\n' && c != 0x1A)
        if (c != '\r' && n < size - 1)
            buf[n++] = (char)c;
    buf[n] = 0;
    return n > 0 || c == '\n';
}

static bool blank(char c)
{
    return c == ' ' || c == '\t';
}

LinkCmd::LinkCmd(FILE *in) : in_(in), advance_(false), noObjects_(0)
{
}

bool LinkCmd::check(CmdError e)
{
    if (e == CMD_OK)
        return true;
    printf("LINK16 : fatal error : %s\n", CmdLine::errorText(e));
    return false;
}

/* A piece of command line; "@name" is replaced by the lines of a file */
bool LinkCmd::text(const char *p, int depth)
{
    char *piece = (char *)malloc(LINE_SIZE);
    bool ok = piece != 0;
    while (ok && *p && !line_.terminated()) {
        int n = 0;
        bool start = true, any = false;
        while (*p && !(start && *p == '@') && n < LINE_SIZE - 1) {
            start = blank(*p) || *p == ',' || *p == '+' || *p == ';';
            if (!blank(*p))
                any = true;
            piece[n++] = *p++;
        }
        piece[n] = 0;
        if (any)
            advance_ = false;           /* the same line goes on */
        ok = check(line_.append(piece));
        if (!ok || line_.terminated() || !*p)
            break;
        if (*p != '@') {
            ok = check(CMD_ERR_TOO_LONG);
            break;
        }
        ++p;
        n = 0;
        while (*p && !blank(*p) && *p != ',' && *p != '+' && *p != ';' &&
               n < LINE_SIZE - 1)
            piece[n++] = *p++;
        piece[n] = 0;
        ok = responseFile(piece, depth);
    }
    free(piece);
    return ok;
}

bool LinkCmd::responseFile(const char *name, int depth)
{
    FILE *f = depth < MAX_NESTED ? fopen(name, "r") : 0;
    if (!f) {
        printf("LINK16 : fatal error L1089: %s : cannot open response file\n",
               name);
        return false;
    }
    char *buf = (char *)malloc(LINE_SIZE);
    bool ok = buf != 0;
    while (ok && wanted() && readLine(f, buf, LINE_SIZE)) {
        prompt();
        printf("%s\n", buf);
        ok = answer(buf, depth + 1);
    }
    free(buf);
    fclose(f);
    return ok;
}

bool LinkCmd::answer(const char *p, int depth)
{
    if (advance_ && !check(line_.nextField()))
        return false;
    advance_ = false;
    line_.clearSeparator();
    if (!text(p, depth))
        return false;
    endLine();
    if (!line_.first(0))
        ++noObjects_;
    return true;
}

/* After a final '+' or ',' the current field is asked for; else the next
   one, unless there are no objects yet */
void LinkCmd::endLine()
{
    advance_ = !line_.lastSeparator() &&
               (line_.fieldCount() > 1 || line_.first(0));
}

int LinkCmd::askedField() const
{
    int cur = line_.fieldCount() ? line_.fieldCount() - 1 : 0;
    return advance_ ? cur + 1 : cur;
}

bool LinkCmd::wanted() const
{
    if (line_.terminated() || askedField() > LAST_FIELD)
        return false;
    /* no objects: asked twice, but not after a ',' */
    return line_.first(0) || (line_.fieldCount() <= 1 && noObjects_ < 2);
}

void LinkCmd::prompt()
{
    static const char *names[LAST_FIELD + 1] = {
        "Object Modules [.OBJ]", "Run File", "List File", "Libraries [.LIB]",
        "Definitions File [NUL.DEF]"
    };
    int f = askedField();
    printf("%s", names[f]);
    if (f == 1 || f == 2) {
        char name[LINK_NAME_MAX];
        const char *base = f == 2 && line_.first(1) ? line_.first(1)
                                                    : line_.first(0);
        bool map = f == 2 && !advance_ && line_.field(2).byComma;
        bool quick = false;
        for (int i = 0; i < line_.switchCount(); ++i) {
            const char *s = line_.switchAt(i).name;
            if (*s == 'Q' || *s == 'q')
                quick = true;
            if (f == 2 && (stricmp_a(s, "M") == 0 || stricmp_a(s, "MA") == 0 ||
                           stricmp_a(s, "MAP") == 0))
                map = true;
        }
        if (f == 2 && !map)
            printf(" [NUL.MAP]");
        else if (replaceExt(base, f == 2 ? ".map" : quick ? ".qlb" : ".exe", name,
                            LINK_NAME_MAX))
            printf(" [%s]", name);
    }
    printf(": ");
}

bool LinkCmd::run(const char *p)
{
    if (!text(p, 0))
        return false;
    endLine();
    if (wanted()) {
        char *buf = (char *)malloc(LINE_SIZE);
        bool ok = buf != 0;
        while (ok && wanted()) {
            prompt();
            if (!readLine(in_, buf, LINE_SIZE))
                break;
            ok = answer(buf, 0);
        }
        free(buf);
        if (!ok)
            return false;
    }
    if (!line_.first(0)) {
        printf("LINK16 : fatal error L1020: no object modules specified\n");
        return false;
    }
    return true;
}

bool LinkCmd::run(int argc, const char *const *argv)
{
    static char joined[CMD_ARGS_SIZE];
    unsigned n = 0;
    for (int i = 0; i < argc; ++i) {
        unsigned k = (unsigned)strlen(argv[i]);
        if (n + k + 2 > sizeof joined)
            return check(CMD_ERR_TOO_LONG);
        if (i)
            joined[n++] = ' ';
        memcpy(joined + n, argv[i], k);
        n += k;
    }
    joined[n] = 0;
    return run(joined);
}

bool LinkCmd::mapByComma() const
{
    return line_.fieldCount() > 2 && line_.field(2).byComma && !line_.first(2);
}

} // namespace b16
