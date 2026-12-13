/* ISSUE-0029 diagnosis: prints this program's C runtime bases through
 * dos.library (not stdio) and the umask found in its posixc base, marks
 * the base with umask 0123, then optionally queries a GGUF through
 * inference.library and closes it without expunge.
 * Usage: pbase TAG [MODEL] */
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <libraries/posixc.h>
#include <sys/stat.h>
extern struct PosixCBase *PosixCBase;
extern struct StdCBase *StdCBase;
struct Library *InferenceBase;
int main(int argc, char **argv)
{
    IPTR a[5] = {(IPTR)argv[1], (IPTR)PosixCBase, (IPTR)StdCBase, (IPTR)PosixCBase->StdCBase, (IPTR)umask(0123)};
    VPrintf((CONST_STRPTR)"%s posixc=%p stdc=%p posixc.stdc=%p umask-found=%lx (0x53 = 0123 left by a previous program)\n", (RAWARG)a);
    if (argc == 3) {
        InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 7);
        struct InfModelReport r; r.size = sizeof(r);
        LONG s = InferenceBase ? InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                                                   (CONST_STRPTR)argv[2], &r, NULL) : -1;
        IPTR b[2] = {(IPTR)argv[1], (IPTR)s};
        VPrintf((CONST_STRPTR)"%s query=%ld\n", (RAWARG)b);
        if (InferenceBase) CloseLibrary(InferenceBase);
    }
    return 0;
}
