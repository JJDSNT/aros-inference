#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include <aros/symbolsets.h>
#ifdef INFERENCE_TEST_ALLOCATIONS
#include <aros/debug.h>
#endif
#include <proto/dos.h>
#include <exec/memory.h>
#include <libraries/inference.h>
#include <proto/exec.h>
}
#include "backend.h"
#include "../admission.h"
#include <gguf.h>
#include <llama.h>

struct InfLanguageSession {
    llama_context *context;
    const llama_vocab *vocab;
    // Prompt tokens whose KV entries can serve a later request. Only whole
    // microbatches aligned to position 0 qualify: the vector kernels round
    // full and partial batches differently, and single-token decoding uses
    // another path. Reusing other entries would change later logits.
    llama_token cached[INF_LANGUAGE_CONTEXT];
    unsigned reusable;
};

namespace {
constexpr unsigned context_length = INF_LANGUAGE_CONTEXT;
constexpr unsigned microbatch = 8;
constexpr uint64_t MiB = 1024 * 1024;
constexpr unsigned session_limit = 2;

// Memory admission. Requirements derive from the artifact's own metadata,
// so they scale with the model instead of capping it. The coefficients
// bound the hosted x86_64 measurements of SmolLM2 135M and Qwen2.5 0.5B
// and 1.5B with margin (AI_context/research/2026-12-12-language-admission.md).
// A model needs its tensor bytes plus loader structures that grow with the
// vocabulary and the tensor data. A session needs its FP16 KV cache, logits
// and compute buffers that grow with the vocabulary, and graph metadata.
constexpr uint64_t model_fixed = 8 * MiB;
constexpr uint64_t model_per_token = 384;
constexpr uint64_t model_tensor_divisor = 16;
constexpr uint64_t session_fixed = 56 * MiB;
constexpr uint64_t session_per_embedding = 16 * 1024;
static_assert(sizeof(InfLanguageSession::cached) / sizeof(llama_token) == context_length,
              "reuse cache covers the context");
unsigned models, sessions;
bool runtime_started;

struct ExitHandler {
    ExitHandler *next;
    void (*function)();
};
ExitHandler *exit_handlers;

struct Metadata {
    char architecture[16];
    uint64_t tensor_bytes;
    uint64_t largest_tensor;
    uint64_t vocabulary;
    uint32_t layers, embedding, heads, kv_heads;
};

// The gguf getters abort on a type mismatch, so check every stored type.
bool metadata_u32(const gguf_context *gguf, const char *architecture, const char *suffix,
                  uint32_t &value)
{
    char key[96];
    std::snprintf(key, sizeof(key), "%s.%s", architecture, suffix);
    const int64_t id = gguf_find_key(gguf, key);
    if (id < 0 || gguf_get_kv_type(gguf, id) != GGUF_TYPE_UINT32)
        return false;
    value = gguf_get_val_u32(gguf, id);
    return true;
}

// Read the header only. No tensor data is allocated.
LONG read_metadata(CONST_STRPTR path, Metadata &metadata)
{
    const char *name = reinterpret_cast<const char *>(path);
    if (!name || !*name)
        return INF_INVALID;
    std::FILE *file = std::fopen(name, "rb");
    if (!file)
        return INF_INVALID;
    unsigned char header[8];
    const unsigned char magic[] = {'G', 'G', 'U', 'F', 3, 0, 0, 0};
    const bool valid = std::fread(header, 1, sizeof(header), file) == sizeof(header) &&
        std::memcmp(header, magic, sizeof(header)) == 0;
    std::fclose(file);
    if (!valid)
        return INF_MALFORMED;
    gguf_init_params params = {true, nullptr};
    gguf_context *gguf = gguf_init_from_file(name, params);
    if (!gguf)
        return INF_MALFORMED;
    LONG status = INF_MALFORMED;
    const int64_t architecture = gguf_find_key(gguf, "general.architecture");
    const int64_t tokens = gguf_find_key(gguf, "tokenizer.ggml.tokens");
    if (architecture >= 0 && gguf_get_kv_type(gguf, architecture) == GGUF_TYPE_STRING &&
        tokens >= 0 && gguf_get_kv_type(gguf, tokens) == GGUF_TYPE_ARRAY) {
        const char *value = gguf_get_val_str(gguf, architecture);
        std::snprintf(metadata.architecture, sizeof(metadata.architecture), "%s", value);
        metadata.vocabulary = gguf_get_arr_n(gguf, tokens);
        metadata.tensor_bytes = 0;
        metadata.largest_tensor = 0;
        for (int64_t i = 0; i < gguf_get_n_tensors(gguf); ++i) {
            const uint64_t size = gguf_get_tensor_size(gguf, i);
            metadata.tensor_bytes += size;
            if (size > metadata.largest_tensor)
                metadata.largest_tensor = size;
        }
        if (metadata_u32(gguf, value, "block_count", metadata.layers) &&
            metadata_u32(gguf, value, "embedding_length", metadata.embedding) &&
            metadata_u32(gguf, value, "attention.head_count", metadata.heads) &&
            metadata.heads && metadata.layers && metadata.vocabulary && metadata.tensor_bytes) {
            if (!metadata_u32(gguf, value, "attention.head_count_kv", metadata.kv_heads))
                metadata.kv_heads = metadata.heads;
            status = INF_OK;
        }
    }
    gguf_free(gguf);
    return status;
}

uint64_t model_requirement(const Metadata &m)
{
    return m.tensor_bytes + model_fixed + model_per_token * m.vocabulary +
           m.tensor_bytes / model_tensor_divisor;
}

uint64_t session_requirement(uint64_t layers, uint64_t embedding, uint64_t heads,
                             uint64_t kv_heads, uint64_t vocabulary)
{
    const uint64_t kv = uint64_t(context_length) * layers * 2 * (embedding / heads) * kv_heads * 2;
    const uint64_t logits = vocabulary * sizeof(float) * (microbatch + 1);
    return kv + logits + session_fixed + session_per_embedding * embedding;
}

// Resources this backend and build profile need for an artifact, from its
// header alone. A pure function of the metadata and the profile: it reads no
// system state, so a future query can answer without loading the model.
// Admission compares it with the memory available at the time.
struct Requirements {
    uint64_t model;
    uint64_t model_contiguous;
    uint64_t session;
};

Requirements estimate(const Metadata &m)
{
    // llama.cpp allocates one buffer per buffer type. Without SIMD repacking
    // every weight lands in the single CPU buffer. The AVX2 build moves the
    // repackable weights to a second buffer whose share depends on tensor
    // types, so only the largest tensor is a certain contiguous need.
#ifdef INFERENCE_LLAMA_AVX2
    const uint64_t contiguous = m.largest_tensor;
#else
    const uint64_t contiguous = m.tensor_bytes;
#endif
    return {model_requirement(m), contiguous,
            session_requirement(m.layers, m.embedding, m.heads, m.kv_heads, m.vocabulary)};
}

bool admit(uint64_t required, uint64_t contiguous)
{
    return inf_admit(required, contiguous);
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

// llama.cpp reports progress through its log at every level. A library has
// no console of its own: a Workbench client would see a console window open
// over its own window. Only errors reach stderr by default. For diagnostics,
// set the variable InferenceLlamaLog to warn, info or debug (for example
// "SetEnv InferenceLlamaLog debug"); it is read at every model load.
static enum ggml_log_level log_threshold = GGML_LOG_LEVEL_ERROR;

static void quiet_log(enum ggml_log_level level, const char *text, void *)
{
    // GGML_LOG_LEVEL_CONT continues the previous message at its level.
    static bool shown;
    if (level != GGML_LOG_LEVEL_CONT)
        shown = level >= log_threshold;
    if (shown)
        std::fputs(text, stderr);
}

static void read_log_threshold()
{
    char value[16];
    log_threshold = GGML_LOG_LEVEL_ERROR;
    if (GetVar((CONST_STRPTR)"InferenceLlamaLog", (STRPTR)value, sizeof(value), 0) <= 0)
        return;
    if (!std::strcmp(value, "warn"))
        log_threshold = GGML_LOG_LEVEL_WARN;
    else if (!std::strcmp(value, "info"))
        log_threshold = GGML_LOG_LEVEL_INFO;
    else if (!std::strcmp(value, "debug"))
        log_threshold = GGML_LOG_LEVEL_DEBUG;
}

// The family check shared by the query and the load.
static bool qualified_family(const Metadata &metadata)
{
    // Qualified families. Other llama.cpp architectures need their own
    // tokenizer, template and generation checks before admission.
    return !std::strcmp(metadata.architecture, "llama") ||
           !std::strcmp(metadata.architecture, "qwen2");
}

// Feasibility query (ADR 0002): the same header read, family check and
// estimate as a load, without loading. The caller holds the backend lock
// and has cleared the report.
extern "C" LONG inf_llama_query(CONST_STRPTR path, InfModelReport *report)
{
#ifdef INFERENCE_LLAMA_AVX2
    report->flags |= INF_REPORT_PROFILE_AVX2;
#endif
    Metadata metadata = {};
    LONG status = read_metadata(path, metadata);
    if (status == INF_INVALID)
        return status;
    report->support = INF_SUPPORT_NO;
    report->reason = status;
    if (status != INF_OK)
        return INF_OK;
    std::snprintf(report->architecture, sizeof(report->architecture), "%s", metadata.architecture);
    report->tensor_bytes = metadata.tensor_bytes;
    report->largest_tensor_bytes = metadata.largest_tensor;
    report->vocabulary = metadata.vocabulary;
    report->layers = metadata.layers;
    report->embedding = metadata.embedding;
    report->heads = metadata.heads;
    report->kv_heads = metadata.kv_heads;
    report->flags |= INF_REPORT_METADATA;
#ifdef INFERENCE_LLAMA_AVX2
    if (!vector_support()) {
        report->reason = INF_UNSUPPORTED;
        return INF_OK;
    }
#endif
    if (!qualified_family(metadata)) {
        report->reason = INF_UNSUPPORTED;
        return INF_OK;
    }
    report->support = INF_SUPPORT_YES;
    const Requirements required = estimate(metadata);
    report->resource = INF_RESOURCE_SYSTEM_MEMORY;
    report->context_length = context_length;
    report->model_bytes = required.model;
    report->model_contiguous_bytes = required.model_contiguous;
    report->session_bytes = required.session;
    report->flags |= INF_REPORT_ESTIMATE;
    report->available_bytes = AvailMem(MEMF_ANY);
    report->largest_free_bytes = AvailMem(MEMF_ANY | MEMF_LARGEST);
    report->reserve_bytes = INF_SYSTEM_RESERVE;
    report->flags |= INF_REPORT_CONDITION;
    if (models)
        report->verdict = INF_VERDICT_BUSY;
    else
        report->verdict = admit(required.model + required.session, required.model_contiguous)
                              ? INF_VERDICT_ADMIT : INF_VERDICT_INSUFFICIENT;
    return INF_OK;
}

extern "C" LONG inf_llama_load(CONST_STRPTR path, void **model)
{
#ifdef INFERENCE_LLAMA_AVX2
    if (!vector_support())
        return INF_UNSUPPORTED;
#endif
    Metadata metadata = {};
    LONG status = read_metadata(path, metadata);
    if (status != INF_OK)
        return status;
    if (!qualified_family(metadata))
        return INF_UNSUPPORTED;
    if (models)
        return INF_BUSY;
    const Requirements required = estimate(metadata);
    if (!admit(required.model, required.model_contiguous))
        return INF_NO_MEMORY;
    read_log_threshold();
    if (!runtime_started) {
        llama_log_set(quiet_log, nullptr);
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
    if (!result) {
        // A failed buffer allocation also returns no model. When the free
        // blocks could not hold the tensors in one piece, report memory.
        return AvailMem(MEMF_ANY | MEMF_LARGEST) < metadata.tensor_bytes ? INF_NO_MEMORY
                                                                          : INF_MALFORMED;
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
    auto *loaded = static_cast<llama_model *>(model);
    const uint64_t required = session_requirement(
        llama_model_n_layer(loaded), llama_model_n_embd(loaded), llama_model_n_head(loaded),
        llama_model_n_head_kv(loaded), llama_vocab_n_tokens(llama_model_get_vocab(loaded)));
    if (!admit(required, 0))
        return INF_NO_MEMORY;
    auto params = llama_context_default_params();
    params.n_ctx = context_length;
    params.n_batch = 64;
    params.n_ubatch = microbatch;
    params.n_seq_max = 1;
    params.n_threads = 1;
    params.n_threads_batch = 1;
    params.type_k = GGML_TYPE_F16;
    params.type_v = GGML_TYPE_F16;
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
        // Keep the common prefix of whole microbatches and recompute the rest,
        // so the result equals a request on a cleared cache. At least one
        // prompt token is decoded to produce the first logits.
        unsigned keep = 0;
        while (keep < session->reusable && keep + 1 < static_cast<unsigned>(count) &&
               session->cached[keep] == run->tokens[keep])
            ++keep;
        keep -= keep % microbatch;
        auto *memory = llama_get_memory(context);
        if (!keep || !llama_memory_seq_rm(memory, 0, keep, -1)) {
            llama_memory_clear(memory, true);
            keep = 0;
        }
        session->reusable = keep;
#ifdef INFERENCE_TRACE_REQUESTS
        bug("E4 KV REUSE %lu OF %ld\n", (unsigned long)keep, (long)count);
#endif
        run->input_count = count;
        run->input_done = keep;
        run->initialized = true;
    }

    if (run->input_done < run->input_count) {
        const unsigned remaining = run->input_count - run->input_done;
        const unsigned count = remaining < microbatch ? remaining : microbatch;
        int status = decode(context, llama_batch_get_one(run->tokens + run->input_done, count),
                            decode_cancel, "PREFILL");
        if (status != 0) {
            // An aborted or failed batch leaves the cache state unknown.
            session->reusable = 0;
            return status == 2 && cancel(cancel_data) ? INF_CANCELED : INF_EXECUTION_FAILED;
        }
        if (count == microbatch && session->reusable == run->input_done) {
            std::memcpy(session->cached + run->input_done, run->tokens + run->input_done,
                        count * sizeof(llama_token));
            session->reusable += count;
        }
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
    if (status != 0) {
        session->reusable = 0;
        return status == 2 && cancel(cancel_data) ? INF_CANCELED : INF_EXECUTION_FAILED;
    }
    piece->token = token;
    piece->length = len;
    piece->produced = true;
    return ++run->generated == run->max_tokens ? INF_OK : INF_BUSY;
}
