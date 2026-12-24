/*
 * BASIC-16 runtime: open files (file.c, rec.c, com.c).
 */
#ifndef B16_FILE_H
#define B16_FILE_H

#include "rt.h"

/* FIELD: a descriptor that points into the record buffer */
typedef struct Fld {
    struct Fld *next;
    SD *sd;
} Fld;

/* An open file: a fixed block of DGROUP, with its buffer */
typedef struct File {
    Dev dev;                        /* first: PRINT # writes to it */
    struct File *next;
    ushort num;
    uchar mode;                     /* M_xxx */
    uchar kind;                     /* K_xxx */
    uchar eof;                      /* the last GET read past the end */
    uchar dirty;
    ushort h;                       /* DOS handle */
    ushort reclen;                  /* RANDOM: record; else buffer size */
    long pos;                       /* sequential: position of buf in the
                                       file; BINARY: of the next byte;
                                       RANDOM: the last record */
    char *buf;
    ushort bn, bi;                  /* bytes in buf, next one */
    Fld *fields;
    ushort name;                    /* hash of the full name */
    ushort name2;
} File;

#define M_INPUT  1
#define M_OUTPUT 2
#define M_RANDOM 4
#define M_APPEND 8
#define M_BINARY 0x20
#define M_ISAM   0x40

#define K_DISK 0
#define K_SCRN 1
#define K_KYBD 2
#define K_LPT  3
#define K_COM  4
#define K_CONS 5

extern File *files;
File *file_get(int num);            /* an open file, else error 52 */
File *file_find(int num);           /* the same, or 0 */
File *file_new(int num, ushort bufsize);
int file_getc(File *f);             /* the next character, -1 at the end */
int file_peek(File *f);
void file_close(File *f);
void file_flush(File *f);
long file_size(File *f);
void seq_write(Dev *d, const char *p, ushort n);
void rec_write(Dev *d, const char *p, ushort n);
ushort raw_read(ushort h, void __far *p, ushort n);
void raw_write(ushort h, const void __far *p, ushort n);
long raw_seek(ushort h, long pos, uchar whence);
void full_name(const char *path, ushort *hash);
void file_free(File *f);
int dos_open(const char *path, uchar how, ushort *h);
int dos_create(const char *path, ushort *h);
void dos_close(ushort h);

/* ISAM tables are files too (isam.c sets these) */
extern int (*isam_info)(File *f, int what); /* 0 EOF, 1 close */
extern long (*isam_count)(File *f);

/* com.c */
void com_open(File *f, const char *spec, int port);
void com_close(File *f);
void com_write(Dev *d, const char *p, ushort n);
int com_getc(File *f);
int com_avail(File *f);

#endif
