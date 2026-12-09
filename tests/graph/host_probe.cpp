#include "graph.h"

#include <cstdio>
#include <fstream>
#include <vector>

static bool evaluate(inf_graph::Model &model, const char *path)
{
    const auto &in = model.input;
    std::ifstream fixture(path, std::ios::binary);
    ncnn::Mat input(in.w, in.h, in.c, sizeof(float));
    if (input.empty())
        return false;
    for (unsigned channel = 0; channel < in.c; ++channel) {
        float *plane = input.channel(channel);
        if (!fixture.read(reinterpret_cast<char *>(plane), in.w * in.h * sizeof(float)))
            return false;
    }
    if (fixture.peek() != EOF)
        return false;
    auto request = model.net.create_extractor();
    ncnn::Mat output;
    if (request.input("b0", input) || request.extract("output", output) || !model.output.vector)
        return false;
    for (int i = 0; i < output.w; ++i)
        std::printf("%s%.9g", i ? " " : "", double(output[i]));
    std::puts("");
    return true;
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return 2;
    std::vector<unsigned char> artifact(inf_graph::max_artifact_bytes);
    std::ifstream source(argv[1], std::ios::binary);
    if (!source)
        return 1;
    source.read(reinterpret_cast<char *>(artifact.data()), artifact.size());
    const auto size = static_cast<size_t>(source.gcount());
    if (source.bad() || (!source.eof() && source.peek() != EOF))
        return 1;
    std::unique_ptr<inf_graph::Model> model;
    const auto status = inf_graph::load(artifact.data(), size, model);
    if (status != inf_graph::ok) {
        std::fprintf(stderr, "graph load status=%d\n", status);
        return 1;
    }

    for (int i = 2; i < argc; ++i)
        if (!evaluate(*model, argv[i]))
            return 1;
    return 0;
}
