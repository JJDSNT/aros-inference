// Standalone probe of one shape-dependent operator in the existing archive.
#include "net.h"

#include <cstdio>

static bool evaluate(ncnn::Net& net, int width)
{
    ncnn::Mat input(width, 4, 1, sizeof(float));
    if (input.empty())
        return false;
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < width; ++col)
            input.row(row)[col] = static_cast<float>(row * width + col);

    auto run = net.create_extractor();
    ncnn::Mat result;
    if (run.input("samples", input) || run.extract("pooled", result) ||
        result.w != width / 2 || result.h != 2 || result.c != 1)
        return false;

    for (int row = 0; row < result.h; ++row) {
        for (int col = 0; col < result.w; ++col) {
            if (result.row(row)[col] != 2 * row * width + 2 * col + (width + 1) / 2.0f)
                return false;
        }
    }
    std::printf("pool input=%dx4 output=%dx%d first=%.2f\n",
                width, result.w, result.h, result.row(0)[0]);
    return true;
}

int main()
{
    ncnn::Net net;
    net.opt.num_threads = 1;
    net.opt.use_packing_layout = false;
    static const char graph[] =
        "7767517\n2 2\n"
        "Input input 0 1 samples\n"
        "Pooling pool 1 1 samples pooled 0=1 1=2 2=2 5=1\n";
    alignas(4) static const unsigned char unused_weights[4] = {};
    if (net.load_param_mem(graph) != 0 || net.load_model(unused_weights) != 0)
        return 1;
    return evaluate(net, 4) && evaluate(net, 6) && evaluate(net, 4) ? 0 : 1;
}
