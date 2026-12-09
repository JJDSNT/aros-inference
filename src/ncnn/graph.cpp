#include "graph.h"
#include "datareader.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace inf_graph {
namespace {

enum Op : unsigned { conv = 1, average_pool, flatten, dense, relu, softmax };
constexpr unsigned max_layers = 32;
constexpr unsigned max_axis = 256;
constexpr unsigned max_channels = 128;
constexpr size_t max_elements = 16384;
constexpr uint64_t max_work = 8 * 1024 * 1024;

class Reader {
public:
    Reader(const unsigned char *data, size_t size) : next(data), left(size) {}

    bool word(unsigned& result)
    {
        if (left < 4)
            return false;
        result = unsigned(next[0]) | unsigned(next[1]) << 8 |
            unsigned(next[2]) << 16 | unsigned(next[3]) << 24;
        next += 4;
        left -= 4;
        return true;
    }

    bool weights(size_t count, std::vector<unsigned char>& output)
    {
        if (count > left / 4)
            return false;
        for (size_t i = 0; i < count; ++i) {
            unsigned bits;
            if (!word(bits) || ((bits >> 23) & 255) >= 135)
                return false;
            // ncnn model weights use the same little-endian encoding.
            append(output, bits);
        }
        return true;
    }

    static void append(std::vector<unsigned char>& output, unsigned value)
    {
        for (unsigned shift = 0; shift < 32; shift += 8)
            output.push_back(static_cast<unsigned char>(value >> shift));
    }

    size_t remaining() const { return left; }

private:
    const unsigned char *next;
    size_t left;
};

class WeightReader final : public ncnn::DataReader {
public:
    explicit WeightReader(const std::vector<unsigned char>& weights)
        : next(weights.data()), remaining(weights.size()) {}

    size_t read(void *output, size_t length) const override
    {
        if (remaining < length)
            return 0;
        if (length) {
            std::memcpy(output, next, length);
            next += length;
            remaining -= length;
        }
        return length;
    }

    bool done() const { return remaining == 0; }

private:
    mutable const unsigned char *next;
    mutable size_t remaining;
};

bool spatial_shape(const Shape& shape)
{
    return shape.w && shape.h && shape.c &&
        shape.w <= max_axis && shape.h <= max_axis && shape.c <= max_channels &&
        shape.elements() <= max_elements;
}

bool unused_are_zero(const unsigned *args, unsigned first)
{
    for (unsigned i = first; i < 10; ++i)
        if (args[i])
            return false;
    return true;
}

LoadResult add_layer(unsigned op, const unsigned *args, unsigned layer,
                     Shape& shape, uint64_t& work, Reader& reader,
                     std::vector<unsigned char>& weights, std::string& param)
{
    const unsigned channels = args[0], kw = args[1], kh = args[2];
    const unsigned sw = args[3], sh = args[4];
    const unsigned pl = args[5], pr = args[6], pt = args[7], pb = args[8], groups = args[9];
    char line[256];
    int length;

    switch (op) {
    case conv:
    case average_pool: {
        if (shape.vector || !kw || kw > max_axis || !kh || kh > max_axis ||
            !sw || sw > max_axis || !sh || sh > max_axis ||
            pl > kw || pr > kw || pt > kh || pb > kh ||
            shape.w + pl + pr < kw || shape.h + pt + pb < kh)
            return malformed;
        const Shape next{(shape.w + pl + pr - kw) / sw + 1,
                         (shape.h + pt + pb - kh) / sh + 1,
                         op == conv ? channels : shape.c, false};
        if (!spatial_shape(next))
            return malformed;
        const uint64_t area = uint64_t(kw) * kh;
        if (op == average_pool) {
            if (channels || !unused_are_zero(args, 5))
                return malformed;
            work += next.elements() * area;
            length = std::snprintf(line, sizeof(line),
                "Pooling l%u 1 1 b%u b%u 0=1 1=%u 11=%u 2=%u 12=%u 5=1\n",
                layer, layer - 1, layer, kw, kh, sw, sh);
        } else {
            if (!groups || shape.c % groups || next.c % groups)
                return malformed;
            const uint64_t count = area * (shape.c / groups) * next.c;
            work += count * next.w * next.h;
            if (count > max_artifact_bytes / 4)
                return malformed;
            Reader::append(weights, 0);
            if (!reader.weights(static_cast<size_t>(count) + channels, weights))
                return malformed;
            length = std::snprintf(line, sizeof(line),
                "%s l%u 1 1 b%u b%u 0=%u 1=%u 11=%u 3=%u 13=%u 4=%u 15=%u 14=%u 16=%u 5=1 6=%u 7=%u\n",
                groups == 1 ? "Convolution" : "ConvolutionDepthWise", layer, layer - 1, layer,
                channels, kw, kh, sw, sh, pl, pr, pt, pb, unsigned(count), groups);
        }
        shape = next;
        break;
    }
    case flatten:
        if (shape.vector || !unused_are_zero(args, 0))
            return malformed;
        shape = {unsigned(shape.elements()), 1, 1, true};
        length = std::snprintf(line, sizeof(line), "Flatten l%u 1 1 b%u b%u\n", layer, layer - 1, layer);
        break;
    case dense: {
        if (!shape.vector || !channels || channels > max_axis || !unused_are_zero(args, 1))
            return malformed;
        const size_t count = shape.elements() * channels;
        work += count;
        Reader::append(weights, 0);
        if (!reader.weights(count + channels, weights))
            return malformed;
        shape = {channels, 1, 1, true};
        length = std::snprintf(line, sizeof(line), "InnerProduct l%u 1 1 b%u b%u 0=%u 1=1 2=%u\n",
                               layer, layer - 1, layer, channels, unsigned(count));
        break;
    }
    case relu:
    case softmax:
        if (!unused_are_zero(args, 0) || (op == softmax && !shape.vector))
            return malformed;
        length = std::snprintf(line, sizeof(line), "%s l%u 1 1 b%u b%u%s\n",
                               op == relu ? "ReLU" : "Softmax", layer, layer - 1, layer,
                               op == softmax ? " 0=0 1=1" : "");
        break;
    default:
        return unsupported;
    }
    if (work > max_work || length < 0 || size_t(length) >= sizeof(line))
        return malformed;
    param.append(line, static_cast<size_t>(length));
    return ok;
}

} // namespace

LoadResult load(const unsigned char *bytes, size_t size, std::unique_ptr<Model>& result)
{
    static_assert(sizeof(unsigned) == 4 && sizeof(float) == 4, "IFG1 words are 32-bit");
    result.reset();
    if (!bytes || size < 20 || size > max_artifact_bytes || std::memcmp(bytes, "IFG1", 4))
        return malformed;
    Reader reader(bytes + 4, size - 4);
    Shape shape{0, 0, 0, false};
    unsigned layers;
    if (!reader.word(shape.w) || !reader.word(shape.h) || !reader.word(shape.c) ||
        !reader.word(layers) || !spatial_shape(shape) || !layers || layers > max_layers)
        return malformed;

    const Shape input = shape;
    char header[128];
    const int length = std::snprintf(header, sizeof(header),
        "7767517\n%u %u\nInput input 0 1 b0 0=%u 1=%u 2=%u\n",
        layers + 1, layers + 1, shape.w, shape.h, shape.c);
    if (length < 0 || size_t(length) >= sizeof(header))
        return malformed;
    std::string param(header, static_cast<size_t>(length));
    std::vector<unsigned char> weights;
    uint64_t work = 0;
    for (unsigned layer = 1; layer <= layers; ++layer) {
        unsigned op, args[10];
        if (!reader.word(op))
            return malformed;
        for (unsigned& value : args)
            if (!reader.word(value))
                return malformed;
        const LoadResult status = add_layer(op, args, layer, shape, work, reader, weights, param);
        if (status != ok)
            return status;
    }
    if (reader.remaining())
        return malformed;

    // Stable external output name without accepting artifact-defined identifiers.
    const size_t final_blob = param.rfind(" b" + std::to_string(layers));
    if (final_blob == std::string::npos)
        return backend_error;
    param.replace(final_blob + 1, 1 + std::to_string(layers).size(), "output");

    std::unique_ptr<Model> model(new Model);
    model->input = input;
    model->output = shape;
    model->net.opt.num_threads = 1;
    model->net.opt.use_packing_layout = false;
    model->net.opt.use_local_pool_allocator = false;
    WeightReader source(weights);
    if (model->net.load_param_mem(param.c_str()) || model->net.load_model(source) || !source.done())
        return backend_error;
    result = std::move(model);
    return ok;
}

} // namespace inf_graph
