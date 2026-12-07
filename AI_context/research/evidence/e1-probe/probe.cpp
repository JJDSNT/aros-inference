#include <cstdio>
#include "net.h"

class Workspace : public ncnn::Allocator
{
public:
    explicit Workspace(unsigned fail = 0) : fail_at(fail) {}

    void *fastMalloc(size_t bytes) override
    {
        if (++attempts == fail_at)
            return nullptr;
        for (Slot &slot : slots) {
            if (slot.pointer)
                continue;
            void *pointer = ncnn::fastMalloc(bytes);
            if (!pointer)
                return nullptr;
            slot = {pointer, bytes};
            live += bytes;
            if (live > peak)
                peak = live;
            return pointer;
        }
        return nullptr;
    }

    void fastFree(void *pointer) override
    {
        if (!pointer)
            return;
        for (Slot &slot : slots) {
            if (slot.pointer == pointer) {
                live -= slot.bytes;
                slot = {};
                ncnn::fastFree(pointer);
                return;
            }
        }
        invalid_free = true;
    }

    unsigned attempts = 0;
    size_t live = 0;
    size_t peak = 0;
    bool invalid_free = false;

private:
    struct Slot { void *pointer; size_t bytes; };
    Slot slots[64] = {};
    unsigned fail_at;
};

static int evaluate(ncnn::Net &net, unsigned fixture, Workspace &workspace, bool print)
{
    ncnn::Mat input(28, 28, 1, sizeof(float), &workspace);
    if (input.empty())
        return 2;
    float *pixels = input;
    for (int i = 0; i < 784; ++i)
        pixels[i] = fixture ? (i % 17) / 16.f : 0.f;

    ncnn::Extractor execution = net.create_extractor();
    execution.set_blob_allocator(&workspace);
    execution.set_workspace_allocator(&workspace);
    ncnn::Mat output;
    if (execution.input("data", input) != 0 ||
        execution.extract("logits", output) != 0 ||
        output.dims != 1 || output.w != 10 || output.elemsize != sizeof(float))
        return 3;

    if (print) {
        const float *logits = output;
        std::printf("%s", fixture ? "ramp" : "zeros");
        for (int i = 0; i < 10; ++i)
            std::printf(" %.9g", double(logits[i]));
        std::puts("");
    }
    return 0;
}

int run_mnist(const char *param, const char *weights)
{
    ncnn::Net net;
    net.opt.num_threads = 1;
    net.opt.use_packing_layout = false;
    if (net.load_param(param) != 0 || net.load_model(weights) != 0)
        return 1;

    unsigned attempts = 0;
    for (unsigned fixture = 0; fixture < 2; ++fixture) {
        Workspace workspace;
        if (evaluate(net, fixture, workspace, true) != 0 ||
            workspace.live || workspace.invalid_free)
            return 4;
        attempts = workspace.attempts;
        std::printf("workspace attempts=%u peak_requested=%lu live=%lu\n", attempts,
                    static_cast<unsigned long>(workspace.peak),
                    static_cast<unsigned long>(workspace.live));
    }

    for (unsigned index = 1; index <= attempts; ++index) {
        Workspace failing(index);
        int status = evaluate(net, 1, failing, false);
        std::printf("injected allocation=%u rc=%d live=%lu\n", index, status,
                    static_cast<unsigned long>(failing.live));
        if (status == 0 || failing.live || failing.invalid_free)
            return 5;
    }
    Workspace retry;
    if (evaluate(net, 1, retry, false) != 0 || retry.live || retry.invalid_free)
        return 6;
    std::puts("PASS allocation recovery");
    return 0;
}

#ifdef PROBE_STANDALONE
int main(int argc, char **argv)
{
    return argc == 3 ? run_mnist(argv[1], argv[2]) : 20;
}
#endif
