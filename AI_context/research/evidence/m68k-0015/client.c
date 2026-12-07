#include <stdio.h>
#include <proto/exec.h>
#include <proto/m68kprobe.h>

static UBYTE payload[23988];
struct Library *M68kProbeBase;

int main(void)
{
    FILE *file = fopen("SYS:mnist.bin", "rb");
    if (!file)
        return 20;
    int read_ok = fread(payload, 1, sizeof(payload), file) == sizeof(payload) &&
                  fgetc(file) == EOF && !ferror(file);
    fclose(file);
    if (!read_ok)
        return 20;
    M68kProbeBase = OpenLibrary("m68kprobe.library", 1);
    if (!M68kProbeBase) {
        puts("FAIL OpenLibrary");
        return 20;
    }
    ULONG digest = 0;
    ULONG status = DecodeWeights(payload, sizeof(payload), &digest);
    printf("m68k status=%lu fnv=%08lx\n", (unsigned long)status, (unsigned long)digest);
    ULONG bad_size = DecodeWeights(payload, sizeof(payload) - 1, &digest);
    payload[0] = 1;
    ULONG bad_tag = DecodeWeights(payload, sizeof(payload), &digest);
    printf("m68k truncated=%lu bad_tag=%lu\n", (unsigned long)bad_size, (unsigned long)bad_tag);
    CloseLibrary(M68kProbeBase);
    return status == 0 && bad_size == 1 && bad_tag == 2 ? 0 : 20;
}
