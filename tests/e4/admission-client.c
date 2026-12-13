/* Language memory admission through the library vectors.
 *
 * Usage: e4admit MODEL MODEL_EXPECT SESSION_EXPECT [FRAGMENT_MIB]
 * MODEL_EXPECT and SESSION_EXPECT are "ok" or "nomem". SESSION_EXPECT is
 * ignored when the model is refused. A retired Q4_2 descriptor staged as
 * SYS:e4-q4-2.gguf must be rejected before any allocation.
 * With FRAGMENT_MIB the client first splits free memory into holes of that
 * size, so the total passes admission but the tensor buffers cannot be
 * allocated. The load must fail with INF_NO_MEMORY, and after the holes are
 * released the same load must succeed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("FAIL line %d\n", __LINE__); return 20; } } while (0)

static LONG expected(const char *word)
{
    return strcmp(word, "nomem") ? INF_OK : INF_NO_MEMORY;
}

enum { max_blocks = 64 };
static APTR blocks[max_blocks];

/* Allocate blocks of the given size until memory runs out, then free every
 * other one. Keep the rest so that no free region exceeds one block. */
static void fragment(ULONG bytes)
{
    for (int i = 0; i < max_blocks; ++i)
        blocks[i] = AllocMem(bytes, MEMF_ANY);
    for (int i = 0; i < max_blocks; i += 2)
        if (blocks[i]) {
            FreeMem(blocks[i], bytes);
            blocks[i] = NULL;
        }
}

static void unfragment(ULONG bytes)
{
    for (int i = 0; i < max_blocks; ++i)
        if (blocks[i]) {
            FreeMem(blocks[i], bytes);
            blocks[i] = NULL;
        }
}

static void report(const char *stage)
{
    printf("memory %s free_bytes=%lu largest_bytes=%lu\n", stage, (unsigned long)AvailMem(MEMF_ANY),
           (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
    fflush(stdout);
}

int main(int argc, char **argv)
{
    CHECK(argc == 4 || argc == 5);
    const ULONG hole = argc == 5 ? (ULONG)strtoul(argv[4], NULL, 10) * 1024 * 1024 : 0;
    report("start");
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    CHECK(InferenceBase);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    const ULONG before = AvailMem(MEMF_ANY);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                          (CONST_STRPTR)"SYS:e4-q4-2.gguf", &model) == INF_MALFORMED && !model);
    puts("E4 RETIRED Q4_2 REJECTED");
    if (hole) {
        fragment(hole);
        report("fragmented");
        LONG refused = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1],
                                        &model);
        printf("fragmented_model_status=%ld\n", (long)refused);
        CHECK(refused == INF_NO_MEMORY && !model);
        unfragment(hole);
        report("unfragmented");
    }
    LONG status = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &model);
    printf("model_status=%ld\n", (long)status);
    CHECK(status == expected(argv[2]));
    if (status == INF_OK) {
        CHECK(model);
        report("model_loaded");
        status = InfCreateSession(model, &session, NULL);
        printf("session_status=%ld\n", (long)status);
        CHECK(status == expected(argv[3]));
        if (status == INF_OK) {
            CHECK(session);
            report("session_created");
            CHECK(InfReleaseSession(session) == INF_OK);
        } else {
            CHECK(!session);
        }
        CHECK(InfReleaseModel(model) == INF_OK);
    } else {
        CHECK(!model);
    }
    report("released");
    /* Admitted allocations are returned. The first load also starts the
     * runtime, which keeps small allocations until expunge. */
    CHECK(AvailMem(MEMF_ANY) + 4 * 1024 * 1024 >= before);
    CloseLibrary(InferenceBase);
    report("closed");
    puts("E4 ADMISSION PASS");
    return 0;
}
