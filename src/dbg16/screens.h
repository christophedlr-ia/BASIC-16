/*
 * DBG16 - two screens on one video card: the program's and the debugger's.
 * The program runs while the debugger's stays visible; its own comes back
 * when it is about to use it (a change of mode blanks a real monitor for a
 * moment: not at each step). DOS only; standard VGA modes.
 */
#ifndef B16_SCREENS_H
#define B16_SCREENS_H

#include "srcmap.h"

namespace b16 {

/* What the BIOS knows of the screen: its data (0040h:0049h...), INT 1Fh
   and 43h (the fonts) */
struct VideoBios {
    U8 a[0x1E], b[7], c[4];
    unsigned long font1, font2;
};

/* A whole screen, in any mode: registers, colors, the four planes */
struct VideoState {
    U8 misc, seq[5], crt[25], gc[9], at[21], dac[768];
    VideoBios bios;
    U8 *mem;                            /* 256 KB */
};

class Screens {
public:
    Screens();
    ~Screens();
    /* From now on, the debugger has a screen of its own (80 x 50, or 25
       lines); always: the program gets its screen each time it runs. False:
       no VGA, or no memory */
    bool begin(bool always);
    /* The program's screen stays */
    void end();

    bool on() const { return on_; }
    bool always() const { return always_; }
    bool program() const { return program_; }   /* it is the visible one */
    long shown() const { return shown_; }       /* how many times */
    void toProgram();
    void toDebugger();
    /* The program runs, and has stopped: it sees its own BIOS data */
    void run();
    void stopped();

private:
    static void save(VideoState &s);
    static void restore(const VideoState &s);
    static void getBios(VideoBios &b);
    static void setBios(const VideoBios &b);

    bool on_, always_, program_;
    long shown_;
    VideoState mine_, its_;
};

} // namespace b16

#endif
