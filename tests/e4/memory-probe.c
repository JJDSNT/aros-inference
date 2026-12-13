/* Resource probe for language artifacts. It uses the backend's session
 * parameters (256 positions, batch 64, microbatch 8, one thread, FP16 KV)
 * and reports memory by stage, load time, prefill and decode throughput and
 * first-token latency. No inference.library vectors.
 *
 * Usage: memory-probe MODEL.gguf [PROMPT_TOKENS]
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __AROS__
#include <exec/memory.h>
#include <proto/exec.h>
#endif
#include "gguf.h"
#include "llama.h"

enum { context_size = 256, decode_steps = 16 };

static double seconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
        return -1;
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void memory(const char *stage)
{
#ifdef __AROS__
    printf("memory %s free_bytes=%lu largest_bytes=%lu\n", stage, (unsigned long)AvailMem(MEMF_ANY),
           (unsigned long)AvailMem(MEMF_ANY | MEMF_LARGEST));
#else
    FILE *file = fopen("/proc/self/status", "r");
    char line[160];
    unsigned long rss = 0, hwm = 0;
    while (file && fgets(line, sizeof(line), file)) {
        sscanf(line, "VmRSS: %lu kB", &rss);
        sscanf(line, "VmHWM: %lu kB", &hwm);
    }
    if (file)
        fclose(file);
    printf("memory %s rss_bytes=%lu peak_bytes=%lu\n", stage, rss * 1024, hwm * 1024);
#endif
    fflush(stdout);
}

static void log_line(enum ggml_log_level level, const char *text, void *data)
{
    (void)level;
    (void)data;
    /* Keep the buffer accounting lines only. */
    if (strstr(text, "buffer size"))
        printf("llama %s", text);
}

/* Read a scalar u32 only after checking its stored type; the gguf getters
 * abort on a mismatch. */
static int metadata_u32(const struct gguf_context *gguf, const char *arch, const char *suffix,
                        uint32_t *value)
{
    char key[128];
    snprintf(key, sizeof(key), "%s.%s", arch, suffix);
    const int64_t id = gguf_find_key(gguf, key);
    if (id < 0 || gguf_get_kv_type(gguf, id) != GGUF_TYPE_UINT32)
        return 0;
    *value = gguf_get_val_u32(gguf, id);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 20;
    const int prompt_tokens = argc > 2 ? atoi(argv[2]) : 120;
    if (prompt_tokens < 1 || prompt_tokens + decode_steps > context_size)
        return 20;
    llama_log_set(log_line, NULL);
    llama_backend_init();
    memory("start");

    struct gguf_init_params gparams = {true, NULL};
    double start = seconds();
    struct gguf_context *gguf = gguf_init_from_file(argv[1], gparams);
    if (!gguf)
        return 20;
    const int64_t arch_id = gguf_find_key(gguf, "general.architecture");
    const int64_t tokens_id = gguf_find_key(gguf, "tokenizer.ggml.tokens");
    if (arch_id < 0 || gguf_get_kv_type(gguf, arch_id) != GGUF_TYPE_STRING || tokens_id < 0 ||
        gguf_get_kv_type(gguf, tokens_id) != GGUF_TYPE_ARRAY)
        return 20;
    const char *arch = gguf_get_val_str(gguf, arch_id);
    uint32_t layers, embd, heads, kv_heads, ctx_train;
    if (!metadata_u32(gguf, arch, "block_count", &layers) ||
        !metadata_u32(gguf, arch, "embedding_length", &embd) ||
        !metadata_u32(gguf, arch, "attention.head_count", &heads) ||
        !metadata_u32(gguf, arch, "context_length", &ctx_train) || !heads)
        return 20;
    if (!metadata_u32(gguf, arch, "attention.head_count_kv", &kv_heads))
        kv_heads = heads;
    uint64_t weights = 0;
    for (int64_t i = 0; i < gguf_get_n_tensors(gguf); ++i)
        weights += gguf_get_tensor_size(gguf, i);
    const uint64_t kv = (uint64_t)context_size * layers * 2 * (embd / heads) * kv_heads * 2;
    printf("metadata arch=%s layers=%u embd=%u heads=%u kv_heads=%u vocab=%zu ctx_train=%u "
           "tensor_bytes=%" PRIu64 " kv_estimate_bytes=%" PRIu64 " read_s=%.3f\n",
           arch, layers, embd, heads, kv_heads, gguf_get_arr_n(gguf, tokens_id), ctx_train, weights,
           kv, seconds() - start);
    gguf_free(gguf);
    memory("metadata");

    struct llama_model_params params = llama_model_default_params();
    params.n_gpu_layers = 0;
    params.use_mmap = false;
    params.use_mlock = false;
    params.check_tensors = true;
    start = seconds();
    struct llama_model *model = llama_model_load_from_file(argv[1], params);
    if (!model)
        return 20;
    printf("model size_bytes=%" PRIu64 " params=%" PRIu64 " load_s=%.3f\n", llama_model_size(model),
           llama_model_n_params(model), seconds() - start);
    memory("model_loaded");

    struct llama_context_params cparams = llama_context_default_params();
    cparams.n_ctx = context_size;
    cparams.n_batch = 64;
    cparams.n_ubatch = 8;
    cparams.n_seq_max = 1;
    cparams.n_threads = 1;
    cparams.n_threads_batch = 1;
    cparams.type_k = GGML_TYPE_F16;
    cparams.type_v = GGML_TYPE_F16;
    start = seconds();
    struct llama_context *context = llama_init_from_model(model, cparams);
    if (!context)
        return 20;
    printf("context create_s=%.3f\n", seconds() - start);
    memory("context_created");

    /* A fixed synthetic prompt keeps the token count independent of text. */
    const struct llama_vocab *vocab = llama_model_get_vocab(model);
    llama_token *tokens = calloc((size_t)prompt_tokens, sizeof(*tokens));
    if (!tokens)
        return 20;
    for (int i = 0; i < prompt_tokens; ++i)
        tokens[i] = 1000 + (i * 37) % 5000;
    start = seconds();
    for (int done = 0; done < prompt_tokens; done += 8) {
        const int count = prompt_tokens - done < 8 ? prompt_tokens - done : 8;
        if (llama_decode(context, llama_batch_get_one(tokens + done, count)) != 0)
            return 20;
    }
    const double prefill = seconds() - start;
    memory("prefilled");
    const int vocabulary = llama_vocab_n_tokens(vocab);
    double first = 0;
    start = seconds();
    for (int step = 0; step < decode_steps; ++step) {
        const float *logits = llama_get_logits_ith(context, -1);
        llama_token token = 0;
        for (int i = 1; i < vocabulary; ++i)
            if (logits[i] > logits[token])
                token = i;
        if (llama_decode(context, llama_batch_get_one(&token, 1)) != 0)
            return 20;
        if (step == 0)
            first = seconds() - start;
    }
    const double decode = seconds() - start;
    printf("timing prompt_tokens=%d prefill_s=%.3f prefill_tps=%.2f first_token_s=%.3f "
           "decode_tokens=%d decode_s=%.3f decode_tps=%.2f\n",
           prompt_tokens, prefill, prompt_tokens / prefill, prefill + first, decode_steps, decode,
           decode_steps / decode);
    memory("decoded");
    free(tokens);
    llama_free(context);
    llama_model_free(model);
    memory("released");
    llama_backend_free();
    puts("MEMORY PROBE PASS");
    return 0;
}
