/* Independent DOS commands can run in one task or in separate Run processes. */
#include <proto/crtprobe.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

struct Library *CrtProbeBase;

int main(int argc, char **argv)
{
    if (argc != 2)
        return 20;
    const char *mode = argv[1];
    const BOOL init = strcmp(mode, "init") == 0;
    const BOOL release = strcmp(mode, "release") == 0;
    const BOOL hold = strcmp(mode, "hold-a") == 0 || strcmp(mode, "hold-b") == 0;
    const BOOL expunge = strcmp(mode, "expunge") == 0;
    const unsigned int mask = umask(022);

    CrtProbeBase = OpenLibrary((CONST_STRPTR)"crtprobe.library", 1);
    if (!CrtProbeBase)
        return 20;
    LONG result = 0;
    if (expunge) {
        Forbid();
        RemLibrary(CrtProbeBase);
        CloseLibrary(CrtProbeBase);
        const BOOL removed = FindName(&SysBase->LibList, (CONST_STRPTR)"crtprobe.library") == NULL;
        Permit();
        result = removed;
    } else {
        if (hold) {
            const char *other = strcmp(mode, "hold-a") == 0 ? "RAM:hold-b" : "RAM:hold-a";
            const char *mine = strcmp(mode, "hold-a") == 0 ? "RAM:hold-a" : "RAM:hold-b";
            BPTR file = Open((CONST_STRPTR)mine, MODE_NEWFILE);
            if (file)
                Close(file);
            BPTR ready = 0;
            for (unsigned int attempt = 0; file && !ready && attempt < 50; ++attempt) {
                ready = Lock((CONST_STRPTR)other, ACCESS_READ);
                if (!ready)
                    Delay(2);
            }
            if (!ready) {
                CloseLibrary(CrtProbeBase);
                return 20;
            }
            UnLock(ready);
        }
        result = CrtProbeCheck(init ? 0 : release ? 2 : 1);
        CloseLibrary(CrtProbeBase);
    }
    char report[80];
    snprintf(report, sizeof(report), "CRT %s mask=%x %s\n", mode, mask, result == 1 ? "PASS" : "FAIL");
    char path[80];
    snprintf(path, sizeof(path), "SYS:probe-%s.log", mode);
    BPTR log = Open((CONST_STRPTR)path, MODE_READWRITE);
    if (!log)
        return 20;
    Seek(log, 0, OFFSET_END);
    const LONG bytes = strlen(report);
    const BOOL written = Write(log, report, bytes) == bytes;
    Close(log);
    if (!written)
        return 20;
    return result == 1 && mask == 022 ? 0 : 20;
}
