/* Standalone deterministic llama.cpp probe. No inference.library vectors. */
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __AROS__
#include <proto/exec.h>
#endif
#include "llama.h"

enum { context_size = 256, max_steps = 16 };

struct trace {
    llama_token token[max_steps];
    float chosen_logit[max_steps];
    float control_logit[max_steps];
    unsigned count;
};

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
    printf("memory %s guest_free_bytes=%lu\n", stage, (unsigned long)AvailMem(0));
#else
    FILE *file = fopen("/proc/self/status", "r");
    if (!file)
        return;
    char line[160];
    while (fgets(line, sizeof(line), file)) {
        if (!strncmp(line, "VmRSS:", 6) || !strncmp(line, "VmHWM:", 6))
            printf("memory %s %s", stage, line);
    }
    fclose(file);
#endif
    fflush(stdout);
}

#ifdef __AROS__
static unsigned long load_free_min;

static bool sample_load(float progress, void *data)
{
    (void)progress;
    (void)data;
    const unsigned long bytes = AvailMem(0);
    if (bytes < load_free_min)
        load_free_min = bytes;
    return true;
}

static void guest_log(enum ggml_log_level level, const char *text, void *data)
{
    (void)data;
    if (level >= GGML_LOG_LEVEL_WARN || strstr(text, "buffer size")) {
        fputs(text, stdout);
        fflush(stdout);
    }
}
#endif

static int prefill(struct llama_context *ctx, const struct llama_vocab *vocab,
                   const char *prompt, const char *label)
{
    llama_token tokens[64];
    int count = llama_tokenize(vocab, prompt, (int)strlen(prompt), tokens, 64, true, false);
    if (count <= 0 || count + max_steps > context_size)
        return 0;
    printf("prompt %s", label);
    for (int i = 0; i < count; ++i)
        printf(" %" PRId32, tokens[i]);
    puts("");
    return llama_decode(ctx, llama_batch_get_one(tokens, count)) == 0;
}

static int step(struct llama_context *ctx, const struct llama_vocab *vocab,
                struct llama_sampler *sampler, struct trace *trace, double *sampled_at)
{
    float *logits = llama_get_logits_ith(ctx, -1);
    if (!logits)
        return -1;
    llama_token token = llama_sampler_sample(sampler, ctx, -1);
    if (token < 0 || token >= llama_vocab_n_tokens(vocab) ||
        !isfinite(logits[token]) || !isfinite(logits[0]))
        return -1;
    unsigned at = trace->count++;
    trace->token[at] = token;
    trace->chosen_logit[at] = logits[token];
    trace->control_logit[at] = logits[0];
    if (sampled_at)
        *sampled_at = seconds();
    if (llama_vocab_is_eog(vocab, token))
        return 0;
    return llama_decode(ctx, llama_batch_get_one(&token, 1)) == 0 ? 1 : -1;
}

static void print_trace(const struct trace *trace, const struct llama_vocab *vocab)
{
    for (unsigned i = 0; i < trace->count; ++i) {
        char piece[128];
        int size = llama_token_to_piece(vocab, trace->token[i], piece, sizeof(piece), 0, false);
        printf("step %u token=%" PRId32 " chosen=%.9g control=%.9g piece_hex=",
               i, trace->token[i], (double)trace->chosen_logit[i], (double)trace->control_logit[i]);
        for (int j = 0; j < size; ++j)
            printf("%02x", (unsigned)(unsigned char)piece[j]);
        puts("");
    }
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 20;
    const char *prompt = "The capital of France is";
    struct llama_model *model = NULL;
    struct llama_context *a = NULL, *b = NULL;
    struct llama_sampler *sampler_a = NULL, *sampler_b = NULL;
    struct trace baseline = {0}, interleaved = {0}, other = {0};
    int status = 20;
    llama_backend_init();
    memory("before_model");
#ifdef __AROS__
    llama_log_set(guest_log, NULL);
    load_free_min = AvailMem(0);
#endif
    struct llama_model_params model_params = llama_model_default_params();
    model_params.n_gpu_layers = 0;
    model_params.use_mmap = false;
    model_params.use_mlock = false;
#ifdef __AROS__
    model_params.progress_callback = sample_load;
#endif
    double start = seconds();
    model = llama_model_load_from_file(argv[1], model_params);
    if (!model)
        goto done;
    printf("model bytes=%" PRIu64 " params=%" PRIu64 " load_s=%.6f\n",
           llama_model_size(model), llama_model_n_params(model), seconds() - start);
    memory("after_model");
#ifdef __AROS__
    printf("memory model_load sampled_min_guest_free_bytes=%lu\n", load_free_min);
#endif
    const struct llama_vocab *vocab = llama_model_get_vocab(model);
    struct llama_context_params params = llama_context_default_params();
    params.n_ctx = context_size;
    params.n_batch = 32;
    params.n_ubatch = 32;
#ifdef __AROS__
    // The fixture prefill is smaller than this. Reduce scratch capacity
    // while keeping the same prompt batching and context length.
    params.n_batch = 8;
    params.n_ubatch = 8;
#endif
    params.n_seq_max = 1;
    params.n_threads = 1;
    params.n_threads_batch = 1;
    params.type_k = GGML_TYPE_F16;
    params.type_v = GGML_TYPE_F16;
    a = llama_init_from_model(model, params);
    sampler_a = llama_sampler_init_greedy();
    if (!a || !sampler_a || llama_n_ctx(a) != context_size)
        goto done;
    memory("after_session_a");
    start = seconds();
    if (!prefill(a, vocab, prompt, "baseline"))
        goto done;
    double prefill_done = seconds();
    double first = -1;
    for (unsigned i = 0; i < max_steps; ++i) {
        int next = step(a, vocab, sampler_a, &baseline, i == 0 ? &first : NULL);
        if (next < 0)
            goto done;
        if (next == 0)
            break;
    }
    double finish = seconds();
    printf("timing prefill_s=%.6f first_token_s=%.6f tokens=%u "
           "generation_s=%.6f tokens_per_s=%.3f\n",
           prefill_done - start, first - start, baseline.count, finish - prefill_done,
           (double)baseline.count / (finish - prefill_done));
    print_trace(&baseline, vocab);

    b = llama_init_from_model(model, params);
    sampler_b = llama_sampler_init_greedy();
    if (!b || !sampler_b)
        goto done;
    memory("after_session_b");
    llama_memory_clear(llama_get_memory(a), true);
    llama_sampler_reset(sampler_a);
    if (!prefill(a, vocab, prompt, "interleaved") ||
        !prefill(b, vocab, "One plus one equals", "other"))
        goto done;
    int next_b = 1;
    for (unsigned i = 0; i < baseline.count; ++i) {
        int next_a = step(a, vocab, sampler_a, &interleaved, NULL);
        if (next_a < 0 || (next_a == 0 && i + 1 != baseline.count))
            goto done;
        if (next_b > 0)
            next_b = step(b, vocab, sampler_b, &other, NULL);
        if (next_b < 0)
            goto done;
    }
    for (unsigned i = 0; i < baseline.count; ++i)
        if (interleaved.token[i] != baseline.token[i] ||
            interleaved.chosen_logit[i] != baseline.chosen_logit[i] ||
            interleaved.control_logit[i] != baseline.control_logit[i])
            goto done;
    status = 0;

done:
    if (sampler_b) llama_sampler_free(sampler_b);
    if (sampler_a) llama_sampler_free(sampler_a);
    if (b) llama_free(b);
    if (a) llama_free(a);
    if (model) llama_model_free(model);
    llama_backend_free();
    memory("after_release");
    puts(status == 0 ? "E4 RUNTIME PROBE PASS" : "E4 RUNTIME PROBE FAIL");
    return status;
}
