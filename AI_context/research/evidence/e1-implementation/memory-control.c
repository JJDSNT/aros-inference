#include <stdio.h>
#include <proto/dos.h>
#include <proto/exec.h>

int main(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        IPTR before = AvailMem(0);
        BPTR seg = LoadSeg("LIBS:inference.library");
        if (!seg || !UnLoadSeg(seg))
            return 20;
        printf("raw inference ELF cycle=%u retained=%ld\n", i, (long)(before - AvailMem(0)));
    }

    for (unsigned i = 0; i < 3; ++i) {
        IPTR before = AvailMem(0);
        struct Library *base = OpenLibrary("inference.library", 1);
        if (!base)
            return 20;
        RemLibrary(base);
        CloseLibrary(base);
        printf("empty inference library cycle=%u retained=%ld\n", i, (long)(before - AvailMem(0)));
    }

    for (unsigned i = 0; i < 3; ++i) {
        IPTR before = AvailMem(0);
        BPTR seg = LoadSeg("C:Echo");
        if (!seg || !UnLoadSeg(seg))
            return 20;
        printf("raw Echo ELF cycle=%u retained=%ld\n", i, (long)(before - AvailMem(0)));
    }
    return 0;
}
