/* Compare prompt serialization and history with the same model and sampler. */
#include <cstdio>
#include <string>
#include <llama.h>

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    llama_backend_init();
    auto model_params = llama_model_default_params();
    auto *model = llama_model_load_from_file(argv[1], model_params);
    if (!model)
        return 1;
    auto settings = llama_context_default_params();
    settings.n_ctx = 256;
    settings.n_batch = 256;
    settings.n_ubatch = 8;
    settings.n_threads = settings.n_threads_batch = 4;
    auto *context = llama_init_from_model(model, settings);
    const auto *vocab = llama_model_get_vocab(model);
    auto *sampler = llama_sampler_init_greedy();
    const char instruction[] = "Responda em português brasileiro, em uma frase breve.";
    const char user[] = "Meu nome é Helena e moro em Recife.";
    const char question[] = "Qual é o meu nome e em que cidade moro?";
    const std::string plain = std::string(instruction) + "\nUsuário: " + user +
        "\nAssistente: Entendi.\nUsuário: " + question + "\nAssistente:";
    const std::string prefix = std::string("<|im_start|>system\n") + instruction + "<|im_end|>\n";
    const std::string past = std::string("<|im_start|>user\n") + user +
        "<|im_end|>\n<|im_start|>assistant\nEntendi.<|im_end|>\n";
    const std::string last = std::string("<|im_start|>user\n") + question +
        "<|im_end|>\n<|im_start|>assistant\n";
    const std::string chat = prefix + past + last, no_history = prefix + last;
    const std::string prompts[] = {plain, chat, chat, no_history};
    const char *const labels[] = {"plain", "chatml-literal", "chatml", "chatml-no-history"};
    int status = 0;
    for (unsigned i = 0; context && i < 4; ++i) {
        llama_memory_clear(llama_get_memory(context), true);
        llama_token tokens[256];
        int count = llama_tokenize(vocab, prompts[i].data(), prompts[i].size(), tokens, 256, true, i >= 2);
        if (count <= 0 || llama_decode(context, llama_batch_get_one(tokens, count))) {
            status = 1;
            break;
        }
        printf("format=%s prompt_tokens=%d reply=", labels[i], count);
        for (int piece = 0; piece < 32; ++piece) {
            llama_token token = llama_sampler_sample(sampler, context, -1);
            if (llama_vocab_is_eog(vocab, token))
                break;
            char text[256];
            int length = llama_token_to_piece(vocab, token, text, sizeof(text), 0, false);
            if (length < 0 || llama_decode(context, llama_batch_get_one(&token, 1))) {
                status = 1;
                break;
            }
            fwrite(text, 1, length, stdout);
        }
        puts("\n---");
        fflush(stdout);
    }
    llama_sampler_free(sampler);
    llama_free(context);
    llama_model_free(model);
    llama_backend_free();
    return context ? status : 1;
}
