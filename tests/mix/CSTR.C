/* a C module called by CSTR.BAS */
#define BASFN far pascal

extern void BASFN StringAssign(char far *src, int slen, char far *dst,
                               int dlen);
extern char far *BASFN StringAddress(char near *s);
extern int BASFN StringLength(char near *s);
typedef void (far *exitfn)(void);
extern exitfn BASFN B_OnExit(exitfn f);

int calls;                      /* communal variables with MS C */
long far numbers[1000];
char desc[4];

char near *BASFN addstr(char near *s1, char near *s2)
{
    static char t[100];
    int n1 = StringLength(s1), n2 = StringLength(s2), i;
    char far *p = StringAddress(s1);
    for (i = 0; i < n1; ++i)
        t[i] = p[i];
    StringAssign((char far *)s2, 0, t + n1, n2);
    StringAssign(t, n1 + n2, desc, 0);
    return desc;
}

void BASFN upstr(char near *s)
{
    char far *p = StringAddress(s);
    int n = StringLength(s);
    while (n--) {
        if (*p >= 'a' && *p <= 'z')
            *p -= 32;
        ++p;
    }
}

void far cdecl sumarr(int far *a, int n, long near *total)
{
    long t = 0;
    while (n--)
        t += *a++;
    *total = t;
}

int far cdecl counter(void)
{
    return ++calls;
}

long far cdecl farsum(int n)
{
    long t = 0;
    int i;
    for (i = 0; i < n; ++i)
        numbers[i] = i;
    for (i = 0; i < n; ++i)
        t += numbers[i];
    return t;
}

void putch2(int c);
#pragma aux putch2 = "mov ah,2" "int 21h" parm [dx] modify [ax]

static void far bye1(void) { putch2('A'); }
static void far bye2(void) { putch2('B'); }

void far cdecl onbye(int n)
{
    B_OnExit(n == 1 ? bye1 : bye2);
}
