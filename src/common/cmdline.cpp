#include "cmdline.h"
#include "platform.h"

namespace b16 {

static bool isBlank(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static bool endsToken(char c)
{
    return c == '\0' || isBlank(c) || c == ',' || c == ';' || c == '+';
}

CmdLine::CmdLine()
{
    reset();
}

void CmdLine::reset()
{
    used_ = 0;
    itemCount_ = 0;
    lastSep_ = 0;
    fieldCount_ = 0;
    switchCount_ = 0;
    terminated_ = false;
}

CmdError CmdLine::parse(int argc, const char *const *argv)
{
    char joined[CMD_ARGS_SIZE];
    int n = 0;
    for (int i = 0; i < argc; ++i) {
        const char *a = argv[i];
        if (i > 0) {
            if (n + 1 >= CMD_ARGS_SIZE)
                return CMD_ERR_TOO_LONG;
            joined[n++] = ' ';
        }
        while (*a) {
            if (n + 1 >= CMD_ARGS_SIZE)
                return CMD_ERR_TOO_LONG;
            joined[n++] = *a++;
        }
    }
    joined[n] = '\0';
    return parseString(joined);
}

CmdError CmdLine::parseString(const char *text)
{
    reset();
    return append(text);
}

CmdError CmdLine::openField(bool byComma)
{
    if (fieldCount_ == CMD_MAX_FIELDS)
        return CMD_ERR_TOO_MANY_FIELDS;
    CmdField &f = fields_[fieldCount_++];
    f.count = 0;
    f.items = items_ + itemCount_;
    f.byComma = byComma;
    return CMD_OK;
}

CmdError CmdLine::nextField()
{
    if (fieldCount_ == 0)
        openField(false);
    return openField(false);
}

CmdError CmdLine::append(const char *p)
{
    if (fieldCount_ == 0)
        openField(false);

    while (*p) {
        char c = *p;
        if (isBlank(c) || c == '+') {
            if (c == '+')
                lastSep_ = c;
            ++p;
            continue;
        }
        if (c == ',') {
            CmdError e = openField(true);
            if (e != CMD_OK)
                return e;
            lastSep_ = c;
            ++p;
            continue;
        }
        if (c == ';') {
            terminated_ = true;
            break;
        }

        lastSep_ = 0;
        bool isSwitch = isSwitchChar(c);
        if (isSwitch)
            ++p;

        char *start = buf_ + used_;
        char *value = 0;
        while (!endsToken(*p)) {
            /* "/O/E" holds two switches, "PROG/O" a name and a switch (DOS
               only: '/' is a path char on Unix). */
            if (*p == '/' && isSwitchChar('/'))
                break;
            if (used_ + 1 >= CMD_BUF_SIZE)
                return CMD_ERR_TOO_LONG;
            if (isSwitch && *p == ':' && value == 0) {
                buf_[used_++] = '\0';
                value = buf_ + used_;
                ++p;
                continue;
            }
            buf_[used_++] = *p++;
        }
        if (used_ + 1 > CMD_BUF_SIZE)
            return CMD_ERR_TOO_LONG;
        buf_[used_++] = '\0';

        if (isSwitch) {
            if (*start == '\0')
                return CMD_ERR_EMPTY_SWITCH;
            if (switchCount_ == CMD_MAX_SWITCHES)
                return CMD_ERR_TOO_MANY_SWITCHES;
            switches_[switchCount_].name = start;
            switches_[switchCount_].value = value;
            ++switchCount_;
        } else {
            CmdField &f = fields_[fieldCount_ - 1];
            if (itemCount_ == CMD_MAX_ITEMS)
                return CMD_ERR_TOO_MANY_ITEMS;
            items_[itemCount_++] = start;
            ++f.count;
        }
    }

    /* "BC ;" or an empty line: no field at all. */
    if (fieldCount_ == 1 && fields_[0].count == 0)
        fieldCount_ = 0;
    return CMD_OK;
}

const char *CmdLine::first(int i) const
{
    if (i < 0 || i >= fieldCount_ || fields_[i].count == 0)
        return 0;
    return fields_[i].items[0];
}

const CmdSwitch *CmdLine::findSwitch(const char *name) const
{
    for (int i = 0; i < switchCount_; ++i)
        if (stricmp_a(switches_[i].name, name) == 0)
            return &switches_[i];
    return 0;
}

const char *CmdLine::errorText(CmdError e)
{
    switch (e) {
    case CMD_OK:                    return "no error";
    case CMD_ERR_TOO_LONG:          return "command line too long";
    case CMD_ERR_TOO_MANY_FIELDS:   return "too many fields";
    case CMD_ERR_TOO_MANY_ITEMS:    return "too many files";
    case CMD_ERR_TOO_MANY_SWITCHES: return "too many switches";
    case CMD_ERR_EMPTY_SWITCH:      return "empty switch";
    }
    return "unknown error";
}

} // namespace b16
