/*
 * BASIC-16 runtime: event trapping: ON event GOSUB, event ON / OFF / STOP
 * (KEY, TIMER, COM, PEN, PLAY, STRIG, UEVENT).
 *
 * An event that happens sets b$EVTFLG, which the BASIC code checks between
 * statements (/V) or lines (/W): B$EVK1 (evrun.asm) then runs the
 * handlers ev_next gives. A handler that runs is stopped until it
 * returns; an event that happens while it is stopped is remembered.
 */
#include "rt.h"

extern volatile ushort b_evtflg;
#pragma aux b_evtflg "b$EVTFLG"

enum { EV_KEY = 0, EV_TIMER = 32, EV_COM = 33, EV_PEN = 35, EV_PLAY = 36,
       EV_STRIG = 37, EV_USER = 41, NEV };

typedef struct Ev {
    uchar state;                    /* 0 OFF, 1 ON, 2 STOP */
    uchar busy;                     /* its handler runs */
    uchar pending;
    uchar used;
    ushort cs, ip;
} Ev;
static Ev ev[NEV];

/* timer.asm */
extern volatile unsigned long tm_period, tm_left;
extern volatile ushort tm_hit, tm_poll, mus_limit, mus_hit;
extern volatile uchar key_armed[32], key_hit[32], key_flags[32], key_scan[32];
#pragma aux tm_period "*"
#pragma aux tm_left "*"
#pragma aux tm_hit "*"
#pragma aux tm_poll "*"
#pragma aux mus_limit "*"
#pragma aux mus_hit "*"
#pragma aux key_armed "*"
#pragma aux key_hit "*"
#pragma aux key_flags "*"
#pragma aux key_scan "*"
void __far tm_hook(int on);
void __far key_hook(int on);
#pragma aux tm_hook "*" parm [ax] modify [ax]
#pragma aux key_hook "*" parm [ax] modify [ax]

/* evrun.asm, comint.asm */
extern ushort ev_cs, ev_ip;
#pragma aux ev_cs "*"
#pragma aux ev_ip "*"
typedef struct Port {
    ushort base;
    char *ring;
    ushort head, tail, event, count;
} Port;
extern volatile Port com_port[2];
#pragma aux com_port "*"

static uchar hooked, joy_was;
static unsigned long timer_ticks;

ushort joy_buttons(void);           /* joy.c */
int pen_hit(void);

static int active(int i)
{
    return ev[i].state && ev[i].ip;
}

/* what the interrupts must watch */
static void arm(void)
{
    int i, keys = 0, poll, timer = active(EV_TIMER);
    for (i = 1; i < 32; ++i) {
        key_armed[i] = (uchar)active(i);
        keys |= key_armed[i];
    }
    key_hook(keys ? 1 : 0);
    poll = active(EV_PEN);
    for (i = 0; i < 4; ++i)
        poll |= active(EV_STRIG + i);
    tm_poll = poll;
    if (!timer)
        tm_period = 0;
    else if (!tm_period) {
        tm_left = timer_ticks;
        tm_period = timer_ticks;
    }
    if ((timer || poll) != hooked) {
        hooked = (uchar)(timer || poll);
        tm_hook(hooked);
    }
    com_port[0].event = active(EV_COM);
    com_port[1].event = active(EV_COM + 1);
    mus_limit = active(EV_PLAY) ? ev[EV_PLAY].used : 0;
}

static void all_off(void)
{
    int i;
    for (i = 0; i < NEV; ++i)
        ev[i].state = ev[i].busy = ev[i].pending = ev[i].ip = 0;
    arm();
    b_evtflg = 0;
}

static void pause(int on)
{
    static uchar keys, timer;
    if (on) {
        keys = 0;
        timer = hooked;
        key_hook(0);
        if (timer)
            tm_hook(0);
    } else {
        hooked = timer;
        if (timer)
            tm_hook(1);
        arm();
    }
}

static int key_def(int n, SD *s)
{
    if (s->len != 2 || n > 25)
        return 0;
    key_flags[n] = s->p[0];
    if (key_flags[n] & 3)
        key_flags[n] |= 3;
    key_scan[n] = s->p[1];
    return 1;
}

extern void (*ev_reset)(void);
extern void (*ev_pause)(int on);
extern int (*key_define)(int n, SD *s);

static void install(void)
{
    if (!ev_reset) {
        ev_reset = all_off;
        ev_pause = pause;
        rt_on_exit(all_off);
    }
    key_define = key_def;
}

static void raise(int i)
{
    if (ev[i].state)
        ev[i].pending = 1;
}

/* the next event to handle (ev_cs:ev_ip is its handler) + 1, or 0 */
#pragma aux (bcproc) ev_next "*"
int __far ev_next(void)
{
    int i, found = -1, more = 0;
    b_evtflg = 0;
    if (tm_hit) {
        tm_hit = 0;
        raise(EV_TIMER);
    }
    if (mus_hit) {
        mus_hit = 0;
        raise(EV_PLAY);
    }
    for (i = 0; i < 2; ++i)
        if (com_port[i].count) {
            com_port[i].count = 0;
            raise(EV_COM + i);
        }
    for (i = 1; i < 32; ++i)
        if (key_hit[i]) {
            key_hit[i] = 0;
            raise(i);
        }
    if (tm_poll) {
        uchar now = (uchar)joy_buttons();
        for (i = 0; i < 4; ++i)
            if ((now & ~joy_was) & (1 << i))
                raise(EV_STRIG + i);
        joy_was = now;
        if (ev[EV_PEN].state && pen_hit())
            raise(EV_PEN);
    }
    for (i = 0; i < NEV; ++i)
        if (ev[i].pending && ev[i].state == 1 && !ev[i].busy) {
            if (!ev[i].ip) {
                ev[i].pending = 0;
            } else if (found < 0) {
                found = i;
            } else {
                more = 1;
            }
        }
    if (more)
        b_evtflg = 1;
    if (found < 0)
        return 0;
    ev[found].pending = 0;
    ev[found].busy = 1;
    ev_cs = ev[found].cs;
    ev_ip = ev[found].ip;
    return found + 1;
}

#pragma aux (bcproc) ev_done "*"
void __far ev_done(int i)
{
    --i;
    ev[i].busy = 0;
    if (ev[i].pending)
        b_evtflg = 1;
}

/* CALL SetUEvent */
#pragma aux (bcproc) ev_user "*"
void __far ev_user(void)
{
    if (ev[EV_USER].state) {
        ev[EV_USER].pending = 1;
        b_evtflg = 1;
    }
}

/* ------------------------------------------------------------------ */
/* ON event GOSUB label: a far address, offset FFFFh for GOSUB 0 */

static void on_event(int i, ushort cs, ushort ip)
{
    install();
    ev[i].cs = cs;
    ev[i].ip = ip == 0xFFFF ? 0 : ip;
    arm();
}

static void set_state(int i, uchar state)
{
    install();
    ev[i].state = state;
    if (!state)
        ev[i].pending = 0;
    if (state == 1 && ev[i].pending)
        b_evtflg = 1;
    arm();
}

static int key_no(int n)
{
    if (n < 1 || n > 31)
        rt_error(E_FUNC);
    return n;
}

static int com_no(int n)
{
    if (n < 1 || n > 2)
        rt_error(E_FUNC);
    return EV_COM - 1 + n;
}

static int strig_no(int n)
{
    if (n < 0 || n > 6 || (n & 1))
        rt_error(E_FUNC);
    return EV_STRIG + n / 2;
}

#pragma aux (bcproc) B_ONKA "B$ONKA"
void __far B_ONKA(int n, ushort cs, ushort ip) { on_event(key_no(n), cs, ip); }
#pragma aux (bcproc) B_ONCA "B$ONCA"
void __far B_ONCA(int n, ushort cs, ushort ip) { on_event(com_no(n), cs, ip); }
#pragma aux (bcproc) B_ONSA "B$ONSA"
void __far B_ONSA(int n, ushort cs, ushort ip) { on_event(strig_no(n), cs, ip); }
#pragma aux (bcproc) B_ONPA "B$ONPA"
void __far B_ONPA(ushort cs, ushort ip) { on_event(EV_PEN, cs, ip); }
#pragma aux (bcproc) B_ONUE "B$ONUE"
void __far B_ONUE(ushort cs, ushort ip) { on_event(EV_USER, cs, ip); }

#pragma aux (bcproc) B_ONTA "B$ONTA"
void __far B_ONTA(long n, ushort cs, ushort ip)
{
    if (n < 1 || n > 86400L)
        rt_error(E_FUNC);
    timer_ticks = ((unsigned long)n * 182065UL + 5000) / 10000;
    if (n > 23000)                  /* (the product above would not fit) */
        timer_ticks = (unsigned long)n * 18 + (unsigned long)n * 13 / 63;
    tm_period = 0;
    on_event(EV_TIMER, cs, ip);
}

#pragma aux (bcproc) B_ONLA "B$ONLA"
void __far B_ONLA(int n, ushort cs, ushort ip)
{
    if (n < 1 || n > 32)
        rt_error(E_FUNC);
    ev[EV_PLAY].used = (uchar)n;
    on_event(EV_PLAY, cs, ip);
}

/* B$xxx0: ON, B$xxx1: OFF, B$xxx2: STOP */
#pragma aux (bcproc) B_ETK0 "B$ETK0"
void __far B_ETK0(int n) { set_state(key_no(n), 1); }
#pragma aux (bcproc) B_ETK1 "B$ETK1"
void __far B_ETK1(int n) { set_state(key_no(n), 0); }
#pragma aux (bcproc) B_ETK2 "B$ETK2"
void __far B_ETK2(int n) { set_state(key_no(n), 2); }
#pragma aux (bcproc) B_ETC0 "B$ETC0"
void __far B_ETC0(int n) { set_state(com_no(n), 1); }
#pragma aux (bcproc) B_ETC1 "B$ETC1"
void __far B_ETC1(int n) { set_state(com_no(n), 0); }
#pragma aux (bcproc) B_ETC2 "B$ETC2"
void __far B_ETC2(int n) { set_state(com_no(n), 2); }
#pragma aux (bcproc) B_ETS0 "B$ETS0"
void __far B_ETS0(int n) { set_state(strig_no(n), 1); }
#pragma aux (bcproc) B_ETS1 "B$ETS1"
void __far B_ETS1(int n) { set_state(strig_no(n), 0); }
#pragma aux (bcproc) B_ETS2 "B$ETS2"
void __far B_ETS2(int n) { set_state(strig_no(n), 2); }
#pragma aux (bcproc) B_ETT0 "B$ETT0"
void __far B_ETT0(void) { set_state(EV_TIMER, 1); }
#pragma aux (bcproc) B_ETT1 "B$ETT1"
void __far B_ETT1(void) { set_state(EV_TIMER, 0); }
#pragma aux (bcproc) B_ETT2 "B$ETT2"
void __far B_ETT2(void) { set_state(EV_TIMER, 2); }
#pragma aux (bcproc) B_EPE0 "B$EPE0"
void __far B_EPE0(void) { set_state(EV_PEN, 1); }
#pragma aux (bcproc) B_EPE1 "B$EPE1"
void __far B_EPE1(void) { set_state(EV_PEN, 0); }
#pragma aux (bcproc) B_EPE2 "B$EPE2"
void __far B_EPE2(void) { set_state(EV_PEN, 2); }
#pragma aux (bcproc) B_ETL0 "B$ETL0"
void __far B_ETL0(void) { set_state(EV_PLAY, 1); }
#pragma aux (bcproc) B_ETL1 "B$ETL1"
void __far B_ETL1(void) { set_state(EV_PLAY, 0); }
#pragma aux (bcproc) B_ETL2 "B$ETL2"
void __far B_ETL2(void) { set_state(EV_PLAY, 2); }
#pragma aux (bcproc) B_EUE0 "B$EUE0"
void __far B_EUE0(void) { set_state(EV_USER, 1); }
#pragma aux (bcproc) B_EUE1 "B$EUE1"
void __far B_EUE1(void) { set_state(EV_USER, 0); }
#pragma aux (bcproc) B_EUE2 "B$EUE2"
void __far B_EUE2(void) { set_state(EV_USER, 2); }
