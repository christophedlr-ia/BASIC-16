/*
 * BASIC-16 - Microsoft-style command line parser.
 *
 * Parses the syntax shared by QBX's BC and LINK:
 *
 *     BC   [switches] source [,[object] [,[listing]]] [;]
 *     LINK [switches] objs [,[exe] [,[map] [,[libs]]]] [;]
 *
 * - ',' separates fields (a field may be empty);
 * - spaces or '+' separate items inside a field (LINK a+b);
 * - a switch starts with '/' or '-' ('-' only on Unix hosts) and runs to the
 *   next separator; "/ST:4096" gives name "ST" and value "4096";
 * - ';' ends the command line: missing fields take their default values.
 *
 * All storage is fixed-size, so the parser needs no heap (DOS-friendly).
 */
#ifndef B16_CMDLINE_H
#define B16_CMDLINE_H

namespace b16 {

enum {
    CMD_MAX_FIELDS = 8,
    CMD_MAX_ITEMS = 32,    /* per field */
    CMD_MAX_SWITCHES = 32,
    CMD_BUF_SIZE = 512
};

enum CmdError {
    CMD_OK = 0,
    CMD_ERR_TOO_LONG,
    CMD_ERR_TOO_MANY_FIELDS,
    CMD_ERR_TOO_MANY_ITEMS,
    CMD_ERR_TOO_MANY_SWITCHES,
    CMD_ERR_EMPTY_SWITCH
};

struct CmdSwitch {
    const char *name;   /* without prefix, never empty */
    const char *value;  /* text after ':' or 0 */
};

struct CmdField {
    int count;
    const char *items[CMD_MAX_ITEMS];
};

class CmdLine {
public:
    CmdLine();

    /* argv without the program name. */
    CmdError parse(int argc, const char *const *argv);
    CmdError parseString(const char *text);

    int fieldCount() const { return fieldCount_; }
    const CmdField &field(int i) const { return fields_[i]; }
    /* First item of field i, or 0 if the field is missing or empty. */
    const char *first(int i) const;

    int switchCount() const { return switchCount_; }
    const CmdSwitch &switchAt(int i) const { return switches_[i]; }
    /* Case-insensitive lookup by name. */
    const CmdSwitch *findSwitch(const char *name) const;

    bool terminated() const { return terminated_; }

    static const char *errorText(CmdError e);

private:
    void reset();
    CmdError run(const char *text);

    char buf_[CMD_BUF_SIZE];
    int used_;
    CmdField fields_[CMD_MAX_FIELDS];
    int fieldCount_;
    CmdSwitch switches_[CMD_MAX_SWITCHES];
    int switchCount_;
    bool terminated_;
};

} // namespace b16

#endif
