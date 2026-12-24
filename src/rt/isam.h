/*
 * BASIC-16 runtime: ISAM. isdb.c: databases as files of pages, their
 * buffers, transactions; isam.c: tables, indexes, the statements;
 * textcomp.c: the order of texts.
 */
#ifndef B16_ISAM_H
#define B16_ISAM_H

#include "file.h"

#define PSIZE 2048                  /* a page */

/* an open database */
typedef struct Db {
    uchar tables;                   /* open ones; the database is open if
                                       h is not 0 */
    ushort h;
    ushort name[2];                 /* full_name */
} Db;
#define MAXDB 4
extern Db dbs[MAXDB];

/* the first page: signature, then words */
#define H_PAGES  8                  /* pages in the file */
#define H_FREE   10                 /* the first free page, each one gives
                                       the next */
#define H_TABLES 12                 /* number of tables, then their pages */
#define H_MAX    1000

/* a page's buffer; it stays there for the next few calls. wr: the page
   will be changed */
uchar __far *page(uchar db, ushort no, int wr);
ushort page_new(uchar db);          /* a page of zeros */
void page_free(uchar db, ushort no);
int db_open(const char *path, int create); /* < 0: - the error */
void db_close(uchar db);            /* if it has no open table */

extern uchar tr_on;                 /* in a transaction */
void tr_begin(void);
void tr_commit(void);               /* (nothing outside a transaction) */
int tr_save(void);
int tr_back(int n);                 /* to savepoint n, 0: to the start */
extern int tr_saves;                /* savepoints */
void db_flush(void);

int text_comp(const uchar __far *a, ushort na, const uchar __far *b,
              ushort nb);

#define W(p, o) (*(ushort __far *)((uchar __far *)(p) + (o)))
#define L(p, o) (*(long __far *)((uchar __far *)(p) + (o)))
void copy(void __far *d, const void __far *s, ushort n);

#endif
