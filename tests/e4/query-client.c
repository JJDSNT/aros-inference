/* Model query (InfQueryModelFileA) through the library vectors.
 *
 * Usage: e4query SMOLLM.gguf OTHER-ARCHITECTURE.gguf GARBAGE PIPER.ort
 *
 * The query must report metadata, estimate and an advisory verdict without
 * loading: with less free memory than the weights it still answers, with an
 * unchanged estimate and an "insufficient" verdict, and a load at that
 * moment is refused. Answers for unsupported, malformed and unknown inputs
 * match what InfLoadModelFile would return.
 */
#include <stdio.h>
#include <string.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/inference.h>

#define CHECK(expr) do { if (!(expr)) { printf("E4 QUERY FAIL line %d\n", __LINE__); fflush(stdout); return 20; } } while (0)

struct Library *InferenceBase;

static LONG query(ULONG backend, ULONG format, const char *path, struct InfModelReport *report)
{
    memset(report, 0xa5, sizeof(*report));
    report->size = sizeof(*report);
    return InfQueryModelFileA(backend, format, (CONST_STRPTR)path, report, NULL);
}

static void show(const char *name, LONG status, const struct InfModelReport *r)
{
    printf("query %s status=%ld backend=%lu format=%lu support=%lu reason=%ld flags=%lu "
           "architecture=%s tensor_bytes=%llu largest_tensor_bytes=%llu vocabulary=%llu "
           "layers=%lu embedding=%lu heads=%lu kv_heads=%lu resource=%lu context_length=%lu "
           "model_bytes=%llu model_contiguous_bytes=%llu session_bytes=%llu "
           "available_bytes=%llu largest_free_bytes=%llu reserve_bytes=%llu verdict=%lu\n",
           name, (long)status, (unsigned long)r->backend, (unsigned long)r->format,
           (unsigned long)r->support, (long)r->reason, (unsigned long)r->flags,
           r->flags & INF_REPORT_METADATA ? r->architecture : "-",
           (unsigned long long)r->tensor_bytes, (unsigned long long)r->largest_tensor_bytes,
           (unsigned long long)r->vocabulary, (unsigned long)r->layers,
           (unsigned long)r->embedding, (unsigned long)r->heads, (unsigned long)r->kv_heads,
           (unsigned long)r->resource, (unsigned long)r->context_length,
           (unsigned long long)r->model_bytes, (unsigned long long)r->model_contiguous_bytes,
           (unsigned long long)r->session_bytes, (unsigned long long)r->available_bytes,
           (unsigned long long)r->largest_free_bytes, (unsigned long long)r->reserve_bytes,
           (unsigned long)r->verdict);
    fflush(stdout);
}

static int same_answer(const struct InfModelReport *a, const struct InfModelReport *b)
{
    return a->backend == b->backend && a->format == b->format && a->support == b->support &&
           a->reason == b->reason && !strcmp(a->architecture, b->architecture) &&
           a->tensor_bytes == b->tensor_bytes && a->vocabulary == b->vocabulary &&
           a->layers == b->layers && a->model_bytes == b->model_bytes &&
           a->model_contiguous_bytes == b->model_contiguous_bytes &&
           a->session_bytes == b->session_bytes && a->context_length == b->context_length;
}

static ULONG file_bytes(const char *path)
{
    FILE *file = fopen(path, "rb");
    long size = file && fseek(file, 0, SEEK_END) == 0 ? ftell(file) : -1;
    if (file)
        fclose(file);
    return size > 0 ? (ULONG)size : 0;
}

enum { hog_block = 1024 * 1024, hog_blocks = 2048 };
static APTR hog[hog_blocks];

/* Take memory in 1 MiB blocks until less than `left` bytes are free. */
static void take_memory(ULONG left)
{
    for (int i = 0; i < hog_blocks && AvailMem(MEMF_ANY) > left + hog_block; ++i)
        hog[i] = AllocMem(hog_block, MEMF_ANY);
}

static void return_memory(void)
{
    for (int i = 0; i < hog_blocks; ++i)
        if (hog[i]) {
            FreeMem(hog[i], hog_block);
            hog[i] = NULL;
        }
}

int main(int argc, char **argv)
{
    CHECK(argc == 5);
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_MODEL_QUERY_VERSION);
    CHECK(InferenceBase);
    struct InfModelReport report, first, ort;
    struct InfModel *model = NULL;
    LONG status;

    /* Arguments. */
    report.size = sizeof(report) - 4;
    CHECK(InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1],
                             &report, NULL) == INF_INVALID);
    report.size = sizeof(report);
    CHECK(InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, NULL, &report, NULL) == INF_INVALID);
    CHECK(InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1],
                             NULL, NULL) == INF_INVALID);
    struct TagItem tags[] = {{TAG_USER + 1, 0}, {TAG_DONE, 0}};
    CHECK(InfQueryModelFileA(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1],
                             &report, tags) == INF_UNSUPPORTED);
    CHECK(query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, "SYS:missing.gguf", &report) == INF_INVALID);
    CHECK(query(INF_BACKEND_AUTO, INF_FORMAT_ORT, "SYS:missing.ort", &report) == INF_INVALID);
    puts("E4 QUERY ARGUMENTS PASS");

    /* SmolLM: metadata, estimate and verdict, twice, without retaining memory. */
    const ULONG before = AvailMem(MEMF_ANY);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[1], &first);
    const ULONG after = AvailMem(MEMF_ANY);
    show("smollm", status, &first);
    printf("query smollm free_before=%lu free_after=%lu\n", (unsigned long)before, (unsigned long)after);
    CHECK(status == INF_OK && first.size == sizeof(first));
    CHECK(first.backend == INF_BACKEND_LLAMA_CPU && first.format == INF_FORMAT_GGUF_V3);
    CHECK(first.support == INF_SUPPORT_YES && first.reason == INF_OK);
    CHECK((first.flags & (INF_REPORT_METADATA | INF_REPORT_ESTIMATE | INF_REPORT_CONDITION)) ==
          (INF_REPORT_METADATA | INF_REPORT_ESTIMATE | INF_REPORT_CONDITION));
    CHECK(!strcmp(first.architecture, "llama") && first.layers && first.embedding &&
          first.heads && first.kv_heads && first.vocabulary);
    CHECK(first.tensor_bytes && first.tensor_bytes <= file_bytes(argv[1]) &&
          first.largest_tensor_bytes <= first.tensor_bytes);
    CHECK(first.resource == INF_RESOURCE_SYSTEM_MEMORY && first.context_length);
    CHECK(first.model_bytes > first.tensor_bytes && first.model_contiguous_bytes &&
          first.model_contiguous_bytes <= first.model_bytes && first.session_bytes);
    CHECK(first.verdict == INF_VERDICT_ADMIT && first.available_bytes && first.largest_free_bytes &&
          first.reserve_bytes);
    /* The header read releases what it allocates. */
    CHECK(after + 64 * 1024 >= before);
    CHECK(query(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3, argv[1], &report) == INF_OK &&
          same_answer(&report, &first));
    puts("E4 QUERY SMOLLM PASS");

    /* Less free memory than the weights: the query still answers, the
     * verdict changes, the estimate does not, and a load is refused. */
    take_memory((ULONG)(first.tensor_bytes / 2));
    const ULONG starved = AvailMem(MEMF_ANY);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[1], &report);
    show("smollm-low-memory", status, &report);
    const int low_ok = status == INF_OK && same_answer(&report, &first) &&
                       report.verdict == INF_VERDICT_INSUFFICIENT &&
                       report.available_bytes < first.tensor_bytes;
    status = InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &model);
    printf("query smollm-low-memory free=%lu load_status=%ld\n", (unsigned long)starved, (long)status);
    return_memory();
    CHECK(low_ok && starved < first.tensor_bytes);
    CHECK(status == INF_NO_MEMORY && !model);
    puts("E4 QUERY LOW MEMORY PASS");

    /* A loaded model: the backend holds its one model. */
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[1], &model) == INF_OK);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[1], &report);
    show("smollm-loaded", status, &report);
    CHECK(status == INF_OK && same_answer(&report, &first) && report.verdict == INF_VERDICT_BUSY);
    CHECK(InfReleaseModel(model) == INF_OK);
    model = NULL;
    CHECK(query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[1], &report) == INF_OK &&
          report.verdict == INF_VERDICT_ADMIT);
    puts("E4 QUERY BUSY PASS");

    /* Another architecture: metadata, but no support and no estimate. */
    status = query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[2], &report);
    show("other-architecture", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_UNSUPPORTED);
    CHECK(report.flags == INF_REPORT_METADATA && !strcmp(report.architecture, "gpt2") &&
          report.layers == 1 && report.vocabulary == 2 && report.verdict == INF_VERDICT_UNKNOWN);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, (CONST_STRPTR)argv[2], &model) ==
          INF_UNSUPPORTED && !model);
    puts("E4 QUERY UNSUPPORTED ARCHITECTURE PASS");

    /* Malformed files, unknown formats and formats loaded from memory. */
    status = query(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3, argv[3], &report);
    show("garbage-gguf", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_MALFORMED &&
          !report.flags);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_ORT, argv[3], &report);
    show("garbage-ort", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_MALFORMED &&
          !report.flags);
    status = query(INF_BACKEND_AUTO, 99, argv[1], &report);
    show("unknown-format", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_UNSUPPORTED &&
          report.backend == INF_BACKEND_AUTO && report.format == 99 && !report.flags);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_MNIST12_FP32, argv[1], &report);
    show("memory-format", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_UNSUPPORTED &&
          report.backend == INF_BACKEND_NCNN_CPU && !report.flags);
    status = query(INF_BACKEND_ORT_CPU, INF_FORMAT_GGUF_V3, argv[1], &report);
    show("backend-format-mismatch", status, &report);
    CHECK(status == INF_OK && report.support == INF_SUPPORT_NO && report.reason == INF_UNSUPPORTED);
    puts("E4 QUERY UNKNOWN AND MALFORMED PASS");

    /* ORT: format known, operator coverage known only at load. */
    const ULONG ort_size = file_bytes(argv[4]);
    status = query(INF_BACKEND_AUTO, INF_FORMAT_ORT, argv[4], &ort);
    show("piper-ort", status, &ort);
    CHECK(status == INF_OK && ort.backend == INF_BACKEND_ORT_CPU && ort.support == INF_SUPPORT_UNKNOWN &&
          ort.reason == INF_OK);
    CHECK(ort.flags == (INF_REPORT_ESTIMATE | INF_REPORT_CONDITION) &&
          ort.resource == INF_RESOURCE_SYSTEM_MEMORY);
    CHECK(ort_size && ort.model_contiguous_bytes == ort_size &&
          ort.model_bytes == 2 * (UQUAD)ort_size + 16 * 1024 * 1024 && !ort.session_bytes);
    CHECK(ort.verdict == INF_VERDICT_ADMIT);
    CHECK(InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_ORT, (CONST_STRPTR)argv[4], &model) == INF_OK);
    CHECK(InfReleaseModel(model) == INF_OK);
    model = NULL;
    puts("E4 QUERY ORT PASS");

    RemLibrary(InferenceBase);
    CloseLibrary(InferenceBase);
    Forbid();
    int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    CHECK(expunged);
    puts("E4 QUERY PASS");
    return 0;
}
