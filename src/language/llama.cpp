#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include <aros/symbolsets.h>
#ifdef INFERENCE_TEST_ALLOCATIONS
#include <aros/debug.h>
#include <proto/dos.h>
#endif
#include <exec/memory.h>
#include <libraries/inference.h>
#include <proto/exec.h>
}
#include "backend.h"
#include <llama.h>

struct InfLanguageSession {
    llama_context *context;
    const llama_vocab *vocab;
};

namespace {
constexpr unsigned context_length = 256;
constexpr IPTR MiB = 1024 * 1024;
constexpr IPTR artifact_limit = 640 * MiB;
constexpr IPTR additional_load_headroom = 96 * MiB;
constexpr IPTR model_budget = 136 * MiB;
constexpr IPTR session_budget = 64 * MiB;
constexpr unsigned session_limit = 2;
unsigned models, sessions;
bool runtime_started;

struct ExitHandler {
    ExitHandler *next;
    void (*function)();
};
ExitHandler *exit_handlers;

LONG validate_file(CONST_STRPTR path, IPTR &bytes)
{
    const char *name = reinterpret_cast<const char *>(path);
    if (!name || !*name)
        return INF_INVALID;
    std::FILE *file = std::fopen(name, "rb");
    if (!file)
        return INF_INVALID;
    unsigned char header[8];
    const unsigned char magic[] = {'G', 'G', 'U', 'F', 3, 0, 0, 0};
    bool valid = std::fread(header, 1, sizeof(header), file) == sizeof(header) &&
        std::memcmp(header, magic, sizeof(header)) == 0 && fseeko(file, 0, SEEK_END) == 0;
    auto size = valid ? ftello(file) : -1;
    std::fclose(file);
    if (size <= 0 || static_cast<uint64_t>(size) > artifact_limit)
        return INF_MALFORMED;
    bytes = static_cast<IPTR>(size);
    return INF_OK;
}
}

extern "C" int __wrap_atexit(void (*function)())
{
    auto *handler = static_cast<ExitHandler *>(AllocVec(sizeof(ExitHandler), MEMF_PUBLIC));
    if (!handler)
        return -1;
    handler->function = function;
    handler->next = exit_handlers;
    exit_handlers = handler;
    return 0;
}

extern "C" {
static int release_runtime(struct Library *)
{
    if (models || sessions)
        return 0;
    if (runtime_started)
        llama_backend_free();
    while (exit_handlers) {
        auto *handler = exit_handlers;
        exit_handlers = handler->next;
        handler->function();
        FreeVec(handler);
    }
    return 1;
}
ADD2EXPUNGELIB(release_runtime, 0);
}

#ifdef INFERENCE_LLAMA_AVX2
#include <cpuid.h>

// The AVX2 build runs vector code on every kernel. Reject a host without
// the instructions or without OS-enabled YMM state instead of trapping.
static bool vector_support()
{
    unsigned a, b, c, d;
    if (!__get_cpuid(1, &a, &b, &c, &d))
        return false;
    const unsigned needed = bit_FMA | bit_OSXSAVE | bit_AVX | bit_F16C;
    if ((c & needed) != needed)
        return false;
    unsigned low, high;
    __asm__ volatile("xgetbv" : "=a"(low), "=d"(high) : "c"(0));
    if ((low & 6) != 6)
        return false;
    return __get_cpuid_count(7, 0, &a, &b, &c, &d) && (b & bit_AVX2);
}
#endif

extern "C" LONG inf_llama_load(CONST_STRPTR path, void **model)
{
#ifdef INFERENCE_LLAMA_AVX2
    if (!vector_support())
        return INF_UNSUPPORTED;
#endif
    IPTR bytes = 0;
    LONG status = validate_file(path, bytes);
    if (status != INF_OK)
        return status;
    if (models)
        return INF_BUSY;
    const IPTR minimum = bytes > 112 * MiB ? bytes + additional_load_headroom : model_budget;
    if (AvailMem(0) < minimum)
        return INF_NO_MEMORY;
    if (!runtime_started) {
        llama_backend_init();
        runtime_started = true;
    }
    auto params = llama_model_default_params();
    params.n_gpu_layers = 0;
    params.use_mmap = false;
    params.use_mlock = false;
    params.check_tensors = true;
    const char *paths[] = {reinterpret_cast<const char *>(path)};
    auto *result = llama_model_load_from_splits(paths, 1, params);
    if (!result)
        return INF_MALFORMED;
    char architecture[16] = {};
    if (llama_model_meta_val_str(result, "general.architecture", architecture,
                                 sizeof(architecture)) < 0) {
        llama_model_free(result);
        return INF_UNSUPPORTED;
    }
    const uint64_t parameters = llama_model_n_params(result);
    const bool supported = (!std::strcmp(architecture, "llama") && parameters <= 140000000) ||
                           (!std::strcmp(architecture, "qwen2") && parameters <= 650000000);
    if (!supported) {
        llama_model_free(result);
        return INF_UNSUPPORTED;
    }
    *model = result;
    ++models;
    return INF_OK;
}

extern "C" void inf_llama_release_model(void *model)
{
    if (model) {
        llama_model_free(static_cast<llama_model *>(model));
        --models;
    }
}

extern "C" LONG inf_llama_create_session(void *model, InfLanguageSession **session)
{
    if (sessions >= session_limit)
        return INF_BUSY;
    if (AvailMem(0) < session_budget)
        return INF_NO_MEMORY;
    auto params = llama_context_default_params();
    params.n_ctx = context_length;
    params.n_batch = 64;
    params.n_ubatch = 8;
    params.n_seq_max = 1;
    params.n_threads = 1;
    params.n_threads_batch = 1;
    params.type_k = GGML_TYPE_F16;
    params.type_v = GGML_TYPE_F16;
    auto *loaded = static_cast<llama_model *>(model);
    std::unique_ptr<InfLanguageSession> result(new (std::nothrow) InfLanguageSession{});
    if (!result)
        return INF_NO_MEMORY;
    result->context = llama_init_from_model(loaded, params);
    if (!result->context)
        return INF_EXECUTION_FAILED;
    result->vocab = llama_model_get_vocab(loaded);
    *session = result.release();
    ++sessions;
    return INF_OK;
}

extern "C" void inf_llama_release_session(InfLanguageSession *session)
{
    if (session) {
        llama_free(session->context);
        delete session;
        --sessions;
    }
}

namespace {
struct DecodeCancel {
    bool (*check)(void *);
    void *data;
#ifdef INFERENCE_TEST_ALLOCATIONS
    const char *stage = nullptr;
    bool observed = false;
#endif
};

bool check_decode_cancel(void *data)
{
    auto *cancel = static_cast<DecodeCancel *>(data);
#ifdef INFERENCE_TEST_ALLOCATIONS
    if (cancel->stage && !cancel->observed) {
        cancel->observed = true;
        bug("E4 %s KERNEL ENTER\n", cancel->stage);
        Delay(7);
    }
#endif
    return cancel->check(cancel->data);
}

int decode(llama_context *context, llama_batch batch, DecodeCancel &cancel, const char *stage)
{
#ifdef INFERENCE_TEST_ALLOCATIONS
    cancel.stage = stage;
#else
    (void)cancel;
    (void)stage;
#endif
    int rc = llama_decode(context, batch);
#ifdef INFERENCE_TEST_ALLOCATIONS
    bug("E4 %s KERNEL RETURN %ld\n", stage, (long)rc);
#endif
    return rc;
}
}

extern "C" LONG inf_llama_slice(InfLanguageSession *session, InfLanguageRun *run,
                                  const char *prompt, ULONG bytes, InfLanguagePiece *piece,
                                  bool (*cancel)(void *), void *cancel_data)
{
    if (cancel(cancel_data))
        return INF_CANCELED;
    auto *context = session->context;
    DecodeCancel decode_cancel{cancel, cancel_data};
    struct DecodeScope {
        llama_context *context;
        ~DecodeScope()
        {
            llama_synchronize(context);
            llama_set_abort_callback(context, nullptr, nullptr);
        }
    } scope{context};
    llama_set_abort_callback(context, check_decode_cancel, &decode_cancel);
    if (!run->initialized) {
        const int count = llama_tokenize(session->vocab, prompt, bytes, run->tokens,
                                         context_length, true, run->parse_special);
        if (count <= 0 || static_cast<unsigned>(count) + run->max_tokens > context_length)
            return INF_INVALID;
        llama_memory_clear(llama_get_memory(context), true);
        run->input_count = count;
        run->initialized = true;
    }

    if (run->input_done < run->input_count) {
        const unsigned remaining = run->input_count - run->input_done;
        const unsigned count = remaining < 8 ? remaining : 8;
        int status = decode(context, llama_batch_get_one(run->tokens + run->input_done, count),
                            decode_cancel, "PREFILL");
        if (status != 0)
            return status == 2 && cancel(cancel_data) ? INF_CANCELED : INF_EXECUTION_FAILED;
        run->input_done += count;
        return INF_BUSY;
    }

    const float *logits = llama_get_logits_ith(context, -1);
    if (!logits)
        return INF_EXECUTION_FAILED;
    llama_token token = 0;
    const int count = llama_vocab_n_tokens(session->vocab);
    for (int i = 1; i < count; ++i)
        if (logits[i] > logits[token])
            token = i;
    if (llama_vocab_is_eog(session->vocab, token))
        return INF_OK;
    const int len = llama_token_to_piece(session->vocab, token, piece->data,
                                         sizeof(piece->data), 0, false);
    if (len < 0)
        return INF_EXECUTION_FAILED;
    int status = decode(context, llama_batch_get_one(&token, 1), decode_cancel, "DECODE");
    if (status != 0)
        return status == 2 && cancel(cancel_data) ? INF_CANCELED : INF_EXECUTION_FAILED;
    piece->token = token;
    piece->length = len;
    piece->produced = true;
    return ++run->generated == run->max_tokens ? INF_OK : INF_BUSY;
}
