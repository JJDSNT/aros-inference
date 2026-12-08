#include <string.h>
#include <aros/debug.h>
#include <exec/execbase.h>
#include <proto/exec.h>
#include <proto/e4probe.h>

static int listed(void)
{
    Forbid();
    int found = FindName(&SysBase->LibList, (CONST_STRPTR)"e4probe.library") != NULL;
    Permit();
    return found;
}

int main(int argc, char **argv)
{
    if (argc > 2)
        return 20;
    const int once = argc == 2 && !strcmp(argv[1], "--once");
    struct Library *E4ProbeBase = OpenLibrary((CONST_STRPTR)"e4probe.library", 1);
    if (!E4ProbeBase)
        return 20;
    RemLibrary(E4ProbeBase);
    int ok = listed() && (E4ProbeBase->lib_Flags & LIBF_DELEXP);
    bug("E4 MODULE REMOVAL DEFERRED %ld\n", (long)ok);
    if (argc == 2 && !once)
        ok &= E4RunProbe((CONST_STRPTR)argv[1]) == 0;
    bug("E4 MODULE BEFORE CLOSE %ld\n", (long)ok);
    CloseLibrary(E4ProbeBase);
    bug("E4 MODULE AFTER CLOSE\n");
    ok &= !listed();
    bug("E4 MODULE FIRST EXPUNGE %ld\n", (long)ok);
    if (once)
        return ok ? 0 : 20;
    E4ProbeBase = OpenLibrary((CONST_STRPTR)"e4probe.library", 1);
    bug("E4 MODULE REOPEN %ld\n", (long)(E4ProbeBase != NULL));
    ok &= E4ProbeBase != NULL;
    if (E4ProbeBase) {
        RemLibrary(E4ProbeBase);
        CloseLibrary(E4ProbeBase);
    }
    ok &= !listed();
    bug(ok ? "E4 DISK MODULE PASS\n" : "E4 DISK MODULE FAIL\n");
    return ok ? 0 : 20;
}
