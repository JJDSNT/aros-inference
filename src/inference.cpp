#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

extern "C" {
#include <aros/symbolsets.h>
#include <libraries/inference.h>
#ifdef INFERENCE_TEST_ALLOCATIONS
#include <aros/debug.h>
#endif
#include <proto/exec.h>
#include <utility/tagitem.h>
}

#include "datareader.h"
#include "net.h"

extern "C" {
extern const unsigned char __eh_frame_start[];
void __register_frame_info(const void *frame, void *registration);
void *__deregister_frame_info(const void *frame);
}

namespace __gnu_cxx {
void __freeres();
}

extern "C" {
static int release_exception_pool(ExecBase *)
{
    // A DOS executable has a program-end path. An Exec library needs
    // to release its own statically linked libstdc++ emergency pool.
    __gnu_cxx::__freeres();
    return 1;
}
ADD2EXIT(release_exception_pool, 0);
}

namespace {

constexpr char network[] =
    "7767517\n9 9\n"
    "Input input 0 1 data 0=28 1=28 2=1\n"
    "Convolution conv1 1 1 data c1 0=8 1=5 4=2 5=1 6=200\n"
    "ReLU relu1 1 1 c1 r1\n"
    "Pooling pool1 1 1 r1 p1 0=0 1=2 2=2 5=1\n"
    "Convolution conv2 1 1 p1 c2 0=16 1=5 4=2 5=1 6=3200\n"
    "ReLU relu2 1 1 c2 r2\n"
    "Pooling pool2 1 1 r2 p2 0=0 1=3 2=3 5=1\n"
    "Flatten flat 1 1 p2 flat\n"
    "InnerProduct dense 1 1 flat logits 0=10 1=1 2=2560\n";

constexpr size_t blocks[] = {200 + 8, 3200 + 16, 2560 + 10};
constexpr size_t artifact_bytes = (3 + blocks[0] + blocks[1] + blocks[2]) * 4;
constexpr InfTensorInfo input_info = {INF_ELEMENT_FP32, INF_LAYOUT_NCHW, 4,
                                     {1, 1, 28, 28}, 784 * 4, alignof(float)};
constexpr InfTensorInfo output_info = {INF_ELEMENT_FP32, INF_LAYOUT_NC, 2,
                                      {1, 10, 0, 0}, 10 * 4, alignof(float)};
static_assert(sizeof(float) == 4, "E1 requires binary32 floats");

SignalSemaphore backend_lock;

struct BackendLock {
    BackendLock() { ObtainSemaphore(&backend_lock); }
    ~BackendLock() { ReleaseSemaphore(&backend_lock); }
};

// The pinned x86_64 GCC 10.5 libgcc needs at most 56 bytes for an
// unwind registration object. The module's libgcc owns its frame registry.
alignas(void *) unsigned char unwind_registration[64];

struct BackendInit {
    BackendInit()
    {
        InitSemaphore(&backend_lock);
        __register_frame_info(__eh_frame_start, unwind_registration);
    }
    ~BackendInit() { __deregister_frame_info(__eh_frame_start); }
} backend_init;

class BoundedReader final : public ncnn::DataReader {
public:
    BoundedReader(const unsigned char *data, size_t bytes) : next(data), remaining(bytes) {}

    size_t read(void *output, size_t bytes) const override
    {
        if (bytes > remaining)
            return 0;
        std::memcpy(output, next, bytes);
        next += bytes;
        remaining -= bytes;
        return bytes;
    }

    bool exhausted() const { return remaining == 0; }

private:
    mutable const unsigned char *next;
    mutable size_t remaining;
};

// E1 accepts only the FP32 weight blocks for the embedded topology.
// Validate the tag and every IEEE binary32 encoding before the ncnn reader.
bool valid_artifact(const unsigned char *data)
{
    for (size_t count : blocks) {
        if (data[0] || data[1] || data[2] || data[3])
            return false;
        data += 4;
        for (size_t index = 0; index < count; ++index, data += 4) {
            const unsigned exponent = ((data[3] & 0x7f) << 1) | (data[2] >> 7);
            // Absolute weights below 256 keep all supported accumulations bounded.
            if (exponent >= 135)
                return false;
        }
    }
    return true;
}

bool matching_tensor(const InfTensor &tensor, const InfTensorInfo &expected)
{
    const InfTensorInfo &given = tensor.info;
    return tensor.data && given.element == expected.element &&
           given.layout == expected.layout && given.rank == expected.rank &&
           given.bytes == expected.bytes && given.alignment == expected.alignment &&
           std::memcmp(given.dimensions, expected.dimensions, sizeof(given.dimensions)) == 0 &&
           tensor.capacity >= expected.bytes &&
           reinterpret_cast<uintptr_t>(tensor.data) % expected.alignment == 0;
}

bool ranges_overlap(const InfTensor &input, const InfTensor &output)
{
    auto a = reinterpret_cast<uintptr_t>(input.data);
    auto b = reinterpret_cast<uintptr_t>(output.data);
    return a <= b ? b - a < input_info.bytes : a - b < output_info.bytes;
}

#ifdef INFERENCE_TEST_ALLOCATIONS
constexpr Tag fail_allocation = TAG_USER + 0x1900;

__attribute__((noinline)) void fail_model_allocation()
{
    throw std::bad_alloc();
}

void sample_memory(const char *stage)
{
    static IPTR lowest = ~IPTR(0);
    IPTR free = AvailMem(0);
    if (free < lowest) {
        lowest = free;
        bug("inference memory stage=%s free=%lu\n", stage, (unsigned long)free);
    }
}
#endif

LONG read_options(const TagItem *options, ULONG &fail_at)
{
    fail_at = 0;
    if (!options || options->ti_Tag == TAG_DONE)
        return INF_OK;
#ifdef INFERENCE_TEST_ALLOCATIONS
    if (options->ti_Tag == fail_allocation && options[1].ti_Tag == TAG_DONE &&
        options->ti_Data <= 128) {
        fail_at = static_cast<ULONG>(options->ti_Data);
        return INF_OK;
    }
#endif
    return INF_UNSUPPORTED;
}

class Workspace final : public ncnn::Allocator {
public:
    explicit Workspace(ULONG fail_at) : fail_at(fail_at) {}

    void *fastMalloc(size_t bytes) override
    {
        if (bytes > budget - live || (fail_at && ++attempt == fail_at)) {
            failed = true;
            return nullptr;
        }
        for (auto &slot : slots) {
            if (slot.pointer)
                continue;
            void *pointer = ncnn::fastMalloc(bytes);
            if (!pointer) {
                failed = true;
                return nullptr;
            }
            slot = {pointer, bytes};
            live += bytes;
#ifdef INFERENCE_TEST_ALLOCATIONS
            sample_memory("workspace");
#endif
            return pointer;
        }
        failed = true;
        return nullptr;
    }

    void fastFree(void *pointer) override
    {
        if (!pointer)
            return;
        for (auto &slot : slots) {
            if (slot.pointer == pointer) {
                live -= slot.bytes;
                slot = {};
                ncnn::fastFree(pointer);
                return;
            }
        }
        invalid_free = true;
    }

    ~Workspace() override
    {
        for (const auto &slot : slots)
            if (slot.pointer)
                ncnn::fastFree(slot.pointer);
    }

    bool failed = false;
    bool invalid_free = false;
    size_t live = 0;

private:
    static constexpr size_t budget = 128 * 1024;
    struct Slot { void *pointer; size_t bytes; };
    Slot slots[64] = {};
    ULONG fail_at;
    ULONG attempt = 0;
};

} // namespace

struct InfModel {
    ncnn::Net net;
    Task *owner = FindTask(nullptr);
    ULONG references = 1;
    bool public_handle = true;
};

struct InfSession {
    explicit InfSession(InfModel *model) : model(model) {}
    InfModel *model;
    bool active = false;
};

namespace {

bool owns(const InfModel *model)
{
    return model && model->owner == FindTask(nullptr);
}

void release(InfModel *model)
{
    if (--model->references == 0)
        delete model;
}

LONG evaluate(InfSession &session, const InfTensor &input, const InfTensor &output,
              ULONG fail_at)
{
    Workspace allocator(fail_at);
    float logits[10];
    {
        ncnn::Mat data(28, 28, 1, sizeof(float), &allocator);
        if (data.empty())
            return INF_NO_MEMORY;
        auto *pixels = static_cast<float *>(data);
        std::memcpy(pixels, input.data, input_info.bytes);
        for (unsigned i = 0; i < 784; ++i)
            if (!(pixels[i] >= 0.0f && pixels[i] <= 1.0f))
                return INF_INVALID;
        ncnn::Extractor request = session.model->net.create_extractor();
        request.set_blob_allocator(&allocator);
        request.set_workspace_allocator(&allocator);
        ncnn::Mat result;
        if (request.input("data", data) || request.extract("logits", result))
            return allocator.failed ? INF_NO_MEMORY : INF_EXECUTION_FAILED;
        if (result.dims != 1 || result.w != 10 || result.elemsize != sizeof(float))
            return INF_EXECUTION_FAILED;
        std::memcpy(logits, static_cast<const float *>(result), sizeof(logits));
    }
    if (allocator.live || allocator.invalid_free)
        return INF_EXECUTION_FAILED;
    for (float value : logits)
        if (!std::isfinite(value))
            return INF_EXECUTION_FAILED;
    std::memcpy(output.data, logits, sizeof(logits));
    return INF_OK;
}

} // namespace

extern "C" LONG InfQueryBackend(ULONG backend, ULONG *format)
{
    if (!format)
        return INF_INVALID;
    *format = 0;
    if (backend != INF_BACKEND_NCNN_CPU)
        return INF_UNSUPPORTED;
    *format = INF_FORMAT_MNIST12_FP32;
    return INF_OK;
}

extern "C" LONG InfLoadModel(ULONG backend, ULONG format, CONST_APTR bytes, ULONG size,
                             InfModel **result, const TagItem *options)
{
    if (!result)
        return INF_INVALID;
    *result = nullptr;
    if (backend != INF_BACKEND_NCNN_CPU || format != INF_FORMAT_MNIST12_FP32)
        return INF_UNSUPPORTED;
    if (!bytes)
        return INF_INVALID;
    ULONG fail_at;
    LONG status = read_options(options, fail_at);
    if (status != INF_OK)
        return status;
    const auto *data = static_cast<const unsigned char *>(bytes);
    if (size != artifact_bytes)
        return INF_MALFORMED;
    BackendLock lock;
    try {
        if (fail_at == 1)
            return INF_NO_MEMORY;
        std::unique_ptr<unsigned char[]> snapshot(new unsigned char[artifact_bytes]);
        std::memcpy(snapshot.get(), data, artifact_bytes);
        if (!valid_artifact(snapshot.get()))
            return INF_MALFORMED;
        if (fail_at == 2)
            return INF_NO_MEMORY;
        std::unique_ptr<InfModel> model(new InfModel);
        model->net.opt.num_threads = 1;
        model->net.opt.use_packing_layout = false;
        model->net.opt.use_local_pool_allocator = false;
#ifdef INFERENCE_TEST_ALLOCATIONS
        if (fail_at == 3)
            fail_model_allocation();
#endif
        if (model->net.load_param_mem(network) != 0)
            return INF_EXECUTION_FAILED;
        if (fail_at == 4)
            return INF_NO_MEMORY;
        BoundedReader reader(snapshot.get(), artifact_bytes);
        if (model->net.load_model(reader) != 0)
            return INF_EXECUTION_FAILED;
#ifdef INFERENCE_TEST_ALLOCATIONS
        sample_memory("model-prepared");
#endif
        if (!reader.exhausted())
            return INF_EXECUTION_FAILED;
        *result = model.release();
        return INF_OK;
    } catch (const std::bad_alloc &) {
        return INF_NO_MEMORY;
    } catch (...) {
        return INF_EXECUTION_FAILED;
    }
}

extern "C" LONG InfReleaseModel(InfModel *model)
{
    BackendLock lock;
    if (!owns(model) || !model->public_handle)
        return INF_INVALID;
    model->public_handle = false;
    release(model);
    return INF_OK;
}

extern "C" LONG InfGetTensorInfo(InfModel *model, ULONG direction, InfTensorInfo *info)
{
    BackendLock lock;
    if (!owns(model) || !model->public_handle || !info || direction > INF_OUTPUT)
        return INF_INVALID;
    *info = direction == INF_INPUT ? input_info : output_info;
    return INF_OK;
}

extern "C" LONG InfCreateSession(InfModel *model, InfSession **result, const TagItem *options)
{
    if (!result)
        return INF_INVALID;
    *result = nullptr;
    ULONG fail_at;
    LONG status = read_options(options, fail_at);
    if (status != INF_OK)
        return status;
    BackendLock lock;
    if (!owns(model) || !model->public_handle)
        return INF_INVALID;
    if (fail_at == 1 || model->references == ~ULONG(0))
        return INF_NO_MEMORY;
    auto *session = new (std::nothrow) InfSession(model);
    if (!session)
        return INF_NO_MEMORY;
    ++model->references;
    *result = session;
    return INF_OK;
}

extern "C" LONG InfReleaseSession(InfSession *session)
{
    BackendLock lock;
    if (!session || !owns(session->model))
        return INF_INVALID;
    if (session->active)
        return INF_BUSY;
    release(session->model);
    delete session;
    return INF_OK;
}

extern "C" LONG InfExecute(InfSession *session, const InfTensor *input,
                           const InfTensor *output, const TagItem *options)
{
    if (!input || !output || !matching_tensor(*input, input_info) ||
        !matching_tensor(*output, output_info) || ranges_overlap(*input, *output))
        return INF_INVALID;
    ULONG fail_at;
    LONG status = read_options(options, fail_at);
    if (status != INF_OK)
        return status;

    BackendLock lock;
    if (!session || !owns(session->model))
        return INF_INVALID;
    if (session->active)
        return INF_BUSY;
    session->active = true;
    try {
        status = evaluate(*session, *input, *output, fail_at);
    } catch (const std::bad_alloc &) {
        status = INF_NO_MEMORY;
    } catch (...) {
        status = INF_EXECUTION_FAILED;
    }
    session->active = false;
    return status;
}
