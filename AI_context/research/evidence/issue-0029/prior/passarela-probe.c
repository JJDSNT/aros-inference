/* Probe for the E3 evaluation (not shipped). Assesses every package of
 * the catalog, `rounds` times, in this one process, pausing `pause`
 * seconds between rounds.  Usage: probe <name> <rounds> <pause> */
#include <stdio.h>
#include <stdlib.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/passarela.h>
struct Library *PassarelaBase;
static const char *const names[] = {"unavailable", "supported", "unsupported", "unknown"};
int main(int argc, char **argv)
{
    if (argc != 4) return 20;
    int rounds = atoi(argv[2]), pause = atoi(argv[3]);
    PassarelaBase = OpenLibrary((CONST_STRPTR)PASSARELA_NAME, 0);
    struct PasCatalog *catalog;
    if (!PassarelaBase || PasOpenCatalog(NULL, &catalog) != PAS_OK) return 20;
    static const char *const aliases[] = {"smollm", "piper", "gpt2"};
    for (int r = 1; r <= rounds; ++r) {
        for (int i = 0; i < 3; ++i) {
            struct PasLease *lease;
            if (PasResolve(catalog, (CONST_STRPTR)aliases[i], 0, NULL, &lease) != PAS_OK) return 20;
            struct PasPackageInfo info = {sizeof(info)};
            PasGetPackageInfo(lease, &info);
            for (ULONG f = 0; f < info.file_count; ++f) {
                struct PasAssessment a = {sizeof(a)};
                LONG s = PasAssess(lease, f, NULL, &a);
                printf("%s round=%d %s file=%lu status=%ld result=%s arch=%s model_bytes=%llu\n", argv[1], r,
                       aliases[i], (unsigned long)f, (long)s, a.result < 4 ? names[a.result] : "?",
                       (a.flags & PAS_ASSESSED_METADATA) ? a.architecture : "-",
                       (unsigned long long)a.model_bytes);
                fflush(stdout);
            }
            PasReleaseLease(lease);
        }
        if (r < rounds) Delay(50 * pause);
    }
    printf("%s done\n", argv[1]);
    PasCloseCatalog(catalog);
    CloseLibrary(PassarelaBase);
    return 0;
}
