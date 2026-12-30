/* EAT KB program arguments: runs the program with KB of conventional memory
   free, and adds its exit code to the file EAT.TXT (tests/dos/lowmem.sh) */
#include <dos.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    unsigned max, seg, want;
    int rc;
    FILE *f;
    if (argc < 3)
        return 1;
    want = (unsigned)atoi(argv[1]) * 64u;
    _dos_allocmem(0xFFFF, &max);
    if (max > want + 1)
        _dos_allocmem(max - want - 1, &seg);
    rc = spawnv(P_WAIT, argv[2], (const char *const *)(argv + 2));
    f = fopen("EAT.TXT", "a");
    fprintf(f, "%s %s %d\n", argv[1], argv[2], rc);
    fclose(f);
    return rc < 0 ? 1 : rc;
}
