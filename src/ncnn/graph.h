#ifndef INFERENCE_NCNN_GRAPH_H
#define INFERENCE_NCNN_GRAPH_H

#include <cstddef>
#include <cstdint>
#include <memory>

#include "net.h"

namespace inf_graph {

enum LoadResult { ok, malformed, unsupported, backend_error };

struct Shape {
    unsigned w, h, c;
    bool vector;
    size_t elements() const { return size_t(w) * h * c; }
};

struct Model {
    Shape input{}, output{};
    ncnn::Net net;
};

constexpr size_t max_artifact_bytes = 1024 * 1024;
LoadResult load(const unsigned char *bytes, size_t size, std::unique_ptr<Model>& result);

} // namespace inf_graph

#endif
