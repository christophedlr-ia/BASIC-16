/*
 * BASIC-16 runtime: shared declarations.
 *
 * The runtime is compiled with Open Watcom C for 16-bit DOS in the medium
 * model: far code, near data in DGROUP (shared with the BASIC modules,
 * DS = SS = DGROUP). Its entry points follow BC 7.1's convention: far
 * calls, arguments pushed left to right, removed by the callee, results in
 * AX or DX:AX; AX, BX, CX, DX and ES may be changed, SI, DI, BP and DS are
 * kept. See the wiki page "Runtime".
 */
#ifndef B16_RT_H
#define B16_RT_H

/* BC's convention, for every entry point: #pragma aux (bcproc) f "B$XXXX" */
#pragma aux bcproc "*" parm reverse routine [] modify [ax bx cx dx es]

typedef unsigned char uchar;
typedef unsigned short ushort;
typedef unsigned long ulong;

/* A string descriptor: length, then the near address of the characters */
typedef struct SD {
    ushort len;
    char *p;
} SD;

/* Array descriptor (QBX layout) */
typedef struct AD {
    ushort off;         /* 00 far pointer to the data */
    ushort seg;         /* 02 */
    ushort size;        /* 04 data size in bytes (0 in a static descriptor) */
    ushort res;         /* 06 */
    uchar ndims;        /* 08 */
    uchar flags;        /* 09 AF_xxx */
    ushort base;        /* 0A data offset - lower bounds x element size */
    ushort esize;       /* 0C element size */
    ushort dims[1];     /* 0E per dimension, last first: count, lower */
} AD;
#define AF_FAR    0x01
#define AF_HUGE   0x02      /* BC /AH: may exceed 64 KB (res: size's high word) */
#define AF_STATIC 0x40
#define AF_STRING 0x80

/* Module header (first 30h bytes of a module's code segment) */
#define MH_DATA   0x0C  /* offset of BC_DS + 2 */
#define MH_TEMPS  0x22  /* size of the module level's frame temporaries */

/* Error codes (BASIC's ERR values) */
#define E_RETURN    3
#define E_DATA      4
#define E_FUNC      5
#define E_OVERFLOW  6
#define E_MEMORY    7
#define E_SUBSCRIPT 9
#define E_DUPDEF    10
#define E_DIVZERO   11
#define E_TYPE      13
#define E_STRSPACE  14
#define E_COMPLEX   16
#define E_SYNTAX    2
#define E_REDO      0xFF    /* not an error: INPUT asks again */

/* err.c (also called from crt0.asm) */
void __far rt_error(int code);
#pragma aux (bcproc) rt_error
void __far rt_exit(int code);
#pragma aux (bcproc) rt_exit
/* (not "aborts": Open Watcom then reads stack parameters at [bp+2]) */

/* crt0.asm: the code segment and offset of the BASIC code that called
   the runtime (or of a fault) */
ushort __far rt_caller(void);
#pragma aux rt_caller "*" value [ax] modify [bx cx dx]
ushort __far rt_caller_ip(void);
#pragma aux rt_caller_ip "*" value [ax] modify [bx cx dx]
extern char stack_begin;
#pragma aux stack_begin "*"
extern ushort rt_psp;               /* PSP segment */
extern ushort rt_first;             /* code segment of the main module */
#pragma aux rt_psp "*"
#pragma aux rt_first "*"

/* str.c */
void str_init(char *lo, char *hi);
SD *str_temp(ushort len);           /* a temporary of len characters */
void str_free(SD *s);               /* frees s's characters, s = "" */
void str_done(SD *s);               /* frees s if it is a temporary */
void str_leave(ushort f, ushort lim);
int str_is_temp(const SD *s);
void str_set(SD *d, const char *p, ushort len);
SD *str_make(const char *p, ushort len);
void *near_alloc(ushort size);      /* a fixed block in DGROUP, or 0 */
void near_free(void *p);
void str_owner(SD *s);              /* s's block now belongs to s */

void str_append(SD *s, const char *p, ushort len); /* p: not a string */

/* print.c: an output device; out_dev is the one PRINT writes to */
typedef struct Dev {
    void (*write)(struct Dev *d, const char *p, ushort n);
    ushort col;                     /* 0-based column */
    ushort width;                   /* 255: no limit (files) */
} Dev;
extern Dev scr_dev;
extern Dev *out_dev;
void out_screen(void);              /* the next PRINT goes to the screen */
void out_spaces(ushort n);
/* WRITE and PRINT USING take the items: kind 2 (long), 3 (SD *), 4, 8,
   0x18; sep ';', ',' or 'E' */
extern void (*out_hook)(int kind, void *v, char sep);
extern void (*out_end)(void);       /* end of the statement (USING) */
void num_item(int kind, void *v, char sep);

void out_bytes(const char *p, ushort n);
void out_char(char c);
void out_newline(void);
int con_out(void);                  /* standard output is the console */

/* number formatting (print.c): into buf, returns the length */
int fmt_long(char *buf, long v);
void print_num(char *buf, int n, char sep);

/* fp.c: SINGLE (kind 4), DOUBLE (8) and CURRENCY (8 bytes) */
int fmt_float(char *buf, int kind, const void *v);
int fmt_cy(char *buf, const ushort *cy);
int num_parse(const char *p, ushort n, int type, void *out);

int num_loose(const char *p, ushort n, int type, void *out); /* INPUT # */
int num_digits(int kind, const void *v, char *d, int *nd, int *ie, int *neg);

/* data.c */
void input_end(void);
/* INPUT #: the items of a file instead of DATA (file.c) */
extern void (*in_num)(int type, void *v);
extern void (*in_str)(char __far *p, ushort len);
extern void (*in_line)(char __far *p, ushort len);
int input_long(long *v);            /* reads a line: 0 or an error */

/* screen.c: the console through the BIOS */
void con_write(const char *p, ushort n);
int con_in(void);                   /* standard input is the console */
int con_key(int wait);
ushort con_line(char *buf, ushort max);

/* file.c */
extern void (*scr_wait)(void);      /* a key after a fatal error, or 0 */
extern void (*obj_release)(ushort o);   /* drops a reference (obj.c) */
extern void (*files_close)(void);   /* closes the files, 0 without files */

/* dosint.asm */
typedef struct Regs {
    ushort ax, bx, cx, dx, si, di, ds, es, bp;
} Regs;
int __far rt_intr(int n, Regs *r);  /* the carry flag (0 or 1) */
#pragma aux rt_intr "*" parm [ax] [bx] value [ax] modify [ax bx cx dx es]
extern ushort rt_ds;                /* DGROUP */
#pragma aux rt_ds "*"
void __far rt_vec_on(void);         /* INT 23h, 24h */
void __far rt_vec_off(void);
#pragma aux rt_vec_on "*" modify [ax dx]
#pragma aux rt_vec_off "*" modify [ax dx]
void rt_on_exit(void (*f)(void));   /* events, sound: undone at exit */
void rt_run_exits(void);
/* dos_call: INT 21h with r's registers, DS and ES = DGROUP unless set;
   returns 0 or the DOS error */
int dos_call(Regs *r);
int dos_err(int doserr);            /* DOS error -> BASIC error */
char *path_z(SD *s);                /* a name as a C string (consumed) */

/* DOS */
void dos_write(ushort h, const char *p, ushort n);
#pragma aux dos_write = "mov ah,40h" "int 21h" \
    parm [bx] [dx] [cx] modify [ax]
int dos_read(ushort h, char *p, ushort n);
#pragma aux dos_read = "mov ah,3Fh" "int 21h" "sbb bx,bx" "not bx" \
    "and ax,bx" parm [bx] [dx] [cx] value [ax]
ushort dos_alloc(ushort paras);     /* segment, 0 if not enough memory */
#pragma aux dos_alloc = "mov ah,48h" "int 21h" "sbb bx,bx" "not bx" \
    "and ax,bx" parm [bx] value [ax] modify [bx]
void dos_free(ushort seg);
#pragma aux dos_free = "mov ah,49h" "int 21h" parm [es] modify [ax]

/* far memory helpers */
void far_set(ushort seg, ushort off, uchar v, ushort n);
#pragma aux far_set = "rep stosb" parm [es] [di] [al] [cx] modify [di cx]
void far_copy(ushort dseg, ushort doff, ushort sseg, ushort soff, ushort n);
#pragma aux far_copy = "push ds" "mov ds,dx" "rep movsb" "pop ds" \
    parm [es] [di] [dx] [si] [cx] modify [si di cx]

#define MK_FP(s, o) ((void __far *)(((unsigned long)(s) << 16) | (ushort)(o)))

#endif
