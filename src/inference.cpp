#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

extern "C" {
#include <aros/symbolsets.h>
#include <libraries/inference.h>
#ifdef INFERENCE_TEST_ALLOCATIONS
#include <aros/debug.h>
#include <proto/dos.h>
#endif
#include <proto/exec.h>
#include <utility/tagitem.h>
}

#include "datareader.h"
#include "net.h"
#include "ncnn/graph.h"
#include "snn/artifact.h"
#include "async/backend.h"
#ifdef INFERENCE_ENABLE_ORT
#include "ort/backend.h"
#endif
#ifdef INFERENCE_ENABLE_LLAMA
#include "language/backend.h"
#endif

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
    return a <= b ? b - a < input.info.bytes : a - b < output.info.bytes;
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
            if (observe_kernel) {
                observe_kernel = false;
                bug("E3 NCNN KERNEL ALLOCATED WORKSPACE\n");
                Delay(5);
            }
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

#ifdef INFERENCE_TEST_ALLOCATIONS
    bool observe_kernel = false;
#endif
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

struct Backend {
    InfBackendInfo info;
    LONG (*load)(const unsigned char *, ULONG, ULONG, void **);
    void (*destroy)(void *);
};

static LONG load_ncnn(const unsigned char *, ULONG, ULONG, void **);
static LONG load_snn(const unsigned char *, ULONG, ULONG, void **);
static LONG load_graph(const unsigned char *, ULONG, ULONG, void **);

// Explicitly selectable format under the existing ncnn backend. Keep the
// legacy backend enumeration and preferred format stable for v1–v4 clients.
static const Backend graph_backend = {
    {INF_BACKEND_NCNN_CPU, INF_FORMAT_NCNN_FIXED_FP32, INF_CAP_EVALUATE, 0, 0},
    load_graph, [](void *data) { delete static_cast<inf_graph::Model *>(data); }
};

static const Backend backends[] = {
    {{INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, INF_CAP_EVALUATE, 0, 0},
     load_ncnn, [](void *data) { delete static_cast<ncnn::Net *>(data); }},
    {{INF_BACKEND_SNN_CPU, INF_FORMAT_LIF_BINARY64,
      INF_CAP_ADVANCE | INF_CAP_REWARD | INF_CAP_LEARNING, LIF_MAX_TICKS, 1000},
     load_snn, [](void *data) { lif_free_model(static_cast<LifModel *>(data)); }},
#ifdef INFERENCE_ENABLE_LLAMA
    {{INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3, INF_CAP_GENERATE, 0, 0},
     nullptr, inf_llama_release_model},
#endif
#ifdef INFERENCE_ENABLE_ORT
    {{INF_BACKEND_ORT_CPU, INF_FORMAT_ORT, INF_CAP_NAMED_TENSORS, 0, 0},
     nullptr, inf_ort_release},
#endif
};

struct InfModel {
    const Backend *backend;
    void *data = nullptr;
    Task *owner = FindTask(nullptr);
    ULONG owner_id;
    InfModel *next = nullptr;
    ULONG references = 1;
    bool public_handle = true;

    explicit InfModel(const Backend *backend) : backend(backend) { owner_id = GetETaskID(owner); }
    ~InfModel() { backend->destroy(data); }
};

struct InfSession {
    explicit InfSession(InfModel *model) : model(model) {}
    ~InfSession()
    {
        lif_destroy(lif);
#ifdef INFERENCE_ENABLE_LLAMA
        inf_llama_release_session(language);
#endif
    }
    InfModel *model;
    LifSession *lif = nullptr;
#ifdef INFERENCE_ENABLE_LLAMA
    InfLanguageSession *language = nullptr;
#endif
    bool active = false;
    InfSession *next = nullptr;
    const void *async_context = nullptr;
    ULONG async_pins = 0;
};

namespace {

InfModel *live_models;
InfSession *live_sessions;

bool owns(const InfModel *model)
{
    Task *current = FindTask(nullptr);
    return model && model->owner == current && model->owner_id == GetETaskID(current);
}

void release(InfModel *model)
{
    if (--model->references != 0)
        return;
    auto **link = &live_models;
    while (*link != model)
        link = &(*link)->next;
    *link = model->next;
    delete model;
}

void destroy_session(InfSession *session)
{
    auto **link = &live_sessions;
    while (*link != session)
        link = &(*link)->next;
    *link = session->next;
    InfModel *model = session->model;
    delete session;
    release(model);
}

bool graph_stack_available()
{
    // The bounded ncnn chain still uses the owner's stack for synchronous
    // calls. Reject short stacks before entering its importer or evaluator.
    const char marker = 0;
    const auto address = reinterpret_cast<uintptr_t>(&marker);
    const Task *task = FindTask(nullptr);
    const auto lower = reinterpret_cast<uintptr_t>(task->tc_SPLower);
    const auto upper = reinterpret_cast<uintptr_t>(task->tc_SPUpper);
    return lower && address >= lower && address < upper && address - lower >= 32 * 1024;
}

LONG evaluate_graph(InfSession &session, const InfTensor &input, const InfTensor &output,
                    ULONG fail_at)
{
    if (!graph_stack_available())
        return INF_NO_MEMORY;
    const auto &graph = *static_cast<inf_graph::Model *>(session.model->data);
    const auto &in = graph.input;
    const auto &out = graph.output;
    Workspace allocator(fail_at);
    std::vector<float> values(out.elements());
    {
        ncnn::Mat data(in.w, in.h, in.c, sizeof(float), &allocator);
        if (data.empty())
            return INF_NO_MEMORY;
        const auto *source = static_cast<const float *>(input.data);
        for (size_t i = 0; i < in.elements(); ++i)
            if (!(source[i] >= -256.0f && source[i] <= 256.0f))
                return INF_INVALID;
        const size_t plane = size_t(in.w) * in.h;
        for (unsigned channel = 0; channel < in.c; ++channel)
            std::memcpy(data.channel(channel), source + channel * plane, plane * sizeof(float));

        auto request = graph.net.create_extractor();
        request.set_blob_allocator(&allocator);
        request.set_workspace_allocator(&allocator);
        ncnn::Mat result;
        if (request.input("b0", data) || request.extract("output", result))
            return allocator.failed ? INF_NO_MEMORY : INF_EXECUTION_FAILED;
        if (result.dims != (out.vector ? 1 : 3) || result.w != int(out.w) ||
            result.elemsize != sizeof(float) || result.elempack != 1 ||
            (!out.vector && (result.h != int(out.h) || result.c != int(out.c))))
            return INF_EXECUTION_FAILED;
        if (out.vector) {
            std::memcpy(values.data(), result, values.size() * sizeof(float));
        } else {
            const size_t result_plane = size_t(out.w) * out.h;
            for (unsigned channel = 0; channel < out.c; ++channel)
                std::memcpy(values.data() + channel * result_plane, result.channel(channel),
                            result_plane * sizeof(float));
        }
    }
    if (allocator.live || allocator.invalid_free)
        return INF_EXECUTION_FAILED;
    for (float value : values)
        if (!std::isfinite(value))
            return INF_EXECUTION_FAILED;
    std::memcpy(output.data, values.data(), output.info.bytes);
    return INF_OK;
}

LONG evaluate(InfSession &session, const InfTensor &input, const InfTensor &output,
              ULONG fail_at, bool asynchronous)
{
    if (session.model->backend == &graph_backend)
        return evaluate_graph(session, input, output, fail_at);
#ifndef INFERENCE_TEST_ALLOCATIONS
    (void)asynchronous;
#endif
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
        ncnn::Extractor request = static_cast<ncnn::Net *>(session.model->data)->create_extractor();
        request.set_blob_allocator(&allocator);
        request.set_workspace_allocator(&allocator);
        ncnn::Mat result;
#ifdef INFERENCE_TEST_ALLOCATIONS
        const bool observe = asynchronous && pixels[0] == 0.125f;
        allocator.observe_kernel = observe;
#endif
        if (request.input("data", data) || request.extract("logits", result))
            return allocator.failed ? INF_NO_MEMORY : INF_EXECUTION_FAILED;
#ifdef INFERENCE_TEST_ALLOCATIONS
        if (observe)
            bug("E3 NCNN EXTRACTION RETURNED\n");
#endif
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
    for (const Backend &candidate : backends) {
        if (candidate.info.backend == backend) {
            *format = candidate.info.format;
            return INF_OK;
        }
    }
    return INF_UNSUPPORTED;
}

static LONG load_snn(const unsigned char *bytes, ULONG size, ULONG fail_at, void **result)
{
    if (fail_at)
        return INF_UNSUPPORTED;
    // Copy before validation so the parser sees one consistently sized artifact.
    if (size > 2u * 1024u * 1024u)
        return INF_MALFORMED;
    std::unique_ptr<unsigned char[]> snapshot(new unsigned char[size]);
    std::memcpy(snapshot.get(), bytes, size);
    LifModel *model = nullptr;
    LifStatus status = lif_parse_model(snapshot.get(), size, &model);
    *result = model;
    return status == LIF_OK ? INF_OK :
           status == LIF_NO_MEMORY ? INF_NO_MEMORY : INF_MALFORMED;
}

static LONG load_ncnn(const unsigned char *data, ULONG size, ULONG fail_at, void **result)
{
    if (size != artifact_bytes)
        return INF_MALFORMED;
    if (fail_at == 1)
        return INF_NO_MEMORY;
    std::unique_ptr<unsigned char[]> snapshot(new unsigned char[artifact_bytes]);
    std::memcpy(snapshot.get(), data, artifact_bytes);
    if (!valid_artifact(snapshot.get()))
        return INF_MALFORMED;
    if (fail_at == 2)
        return INF_NO_MEMORY;
    std::unique_ptr<ncnn::Net> model(new ncnn::Net);
    model->opt.num_threads = 1;
    model->opt.use_packing_layout = false;
    model->opt.use_local_pool_allocator = false;
#ifdef INFERENCE_TEST_ALLOCATIONS
    if (fail_at == 3)
        fail_model_allocation();
#endif
    if (model->load_param_mem(network) != 0)
        return INF_EXECUTION_FAILED;
    if (fail_at == 4)
        return INF_NO_MEMORY;
    BoundedReader reader(snapshot.get(), artifact_bytes);
    if (model->load_model(reader) != 0)
        return INF_EXECUTION_FAILED;
#ifdef INFERENCE_TEST_ALLOCATIONS
    sample_memory("model-prepared");
#endif
    if (!reader.exhausted())
        return INF_EXECUTION_FAILED;
    *result = model.release();
    return INF_OK;
}

static LONG load_graph(const unsigned char *data, ULONG size, ULONG fail_at, void **result)
{
    if (fail_at)
        return INF_UNSUPPORTED;
    if (size < 20 || size > inf_graph::max_artifact_bytes)
        return INF_MALFORMED;
    if (!graph_stack_available())
        return INF_NO_MEMORY;
    std::unique_ptr<unsigned char[]> snapshot(new unsigned char[size]);
    std::memcpy(snapshot.get(), data, size);
    std::unique_ptr<inf_graph::Model> model;
    switch (inf_graph::load(snapshot.get(), size, model)) {
    case inf_graph::ok:
        *result = model.release();
        return INF_OK;
    case inf_graph::malformed:
        return INF_MALFORMED;
    case inf_graph::unsupported:
        return INF_UNSUPPORTED;
    default:
        return INF_EXECUTION_FAILED;
    }
}

extern "C" LONG InfLoadModel(ULONG backend, ULONG format, CONST_APTR bytes, ULONG size,
                             InfModel **result, const TagItem *options)
{
    if (!result)
        return INF_INVALID;
    *result = nullptr;
    if (!bytes)
        return INF_INVALID;
    ULONG fail_at = 0, required = 0;
    if (options && options->ti_Tag == INF_TAG_REQUIRED_CAPS &&
        options[1].ti_Tag == TAG_DONE && options->ti_Data <= ~ULONG(0)) {
        required = static_cast<ULONG>(options->ti_Data);
    } else {
        LONG status = read_options(options, fail_at);
        if (status != INF_OK)
            return status;
    }
    const Backend *selected = nullptr;
    for (const Backend &candidate : backends) {
        if ((backend == INF_BACKEND_AUTO || backend == candidate.info.backend) &&
            candidate.info.format == format &&
            (candidate.info.capabilities & required) == required) {
            selected = &candidate;
            break;
        }
    }
    if (!selected && (backend == INF_BACKEND_AUTO || backend == INF_BACKEND_NCNN_CPU) &&
        format == INF_FORMAT_NCNN_FIXED_FP32 && !(required & ~INF_CAP_EVALUATE))
        selected = &graph_backend;
    if (!selected || !selected->load)
        return INF_UNSUPPORTED;

    BackendLock lock;
    try {
        std::unique_ptr<InfModel> model(new InfModel(selected));
        LONG status = selected->load(static_cast<const unsigned char *>(bytes), size,
                                     fail_at, &model->data);
        if (status == INF_OK) {
            model->next = live_models;
            live_models = model.get();
            *result = model.release();
        }
        return status;
    } catch (const std::bad_alloc &) {
        return INF_NO_MEMORY;
    } catch (...) {
        return INF_EXECUTION_FAILED;
    }
}

extern "C" LONG InfLoadModelFile(ULONG backend, ULONG format, CONST_STRPTR path,
                                  InfModel **result)
{
    if (!result)
        return INF_INVALID;
    *result = nullptr;
    if (!path)
        return INF_INVALID;
    const Backend *selected = nullptr;
    LONG (*load)(CONST_STRPTR, void **) = nullptr;
    for (const Backend &candidate : backends) {
        if ((backend == INF_BACKEND_AUTO || backend == candidate.info.backend) &&
            format == candidate.info.format) {
#ifdef INFERENCE_ENABLE_LLAMA
            if (format == INF_FORMAT_GGUF_V3)
                load = inf_llama_load;
#endif
#ifdef INFERENCE_ENABLE_ORT
            if (format == INF_FORMAT_ORT)
                load = inf_ort_load;
#endif
            selected = &candidate;
            break;
        }
    }
    if (!load)
        return INF_UNSUPPORTED;
    BackendLock lock;
    try {
        std::unique_ptr<InfModel> model(new InfModel(selected));
        LONG status = load(path, &model->data);
        if (status == INF_OK) {
            model->next = live_models;
            live_models = model.get();
            *result = model.release();
        }
        return status;
    } catch (const std::bad_alloc &) {
        return INF_NO_MEMORY;
    } catch (...) {
        return INF_EXECUTION_FAILED;
    }
}

extern "C" LONG InfQueryModelFileA(ULONG backend, ULONG format, CONST_STRPTR path,
                                    InfModelReport *report, const TagItem *options)
{
    if (!path || !report || report->size < sizeof(InfModelReport))
        return INF_INVALID;
    // Configuration tags (context length, session count) are reserved.
    if (options && options->ti_Tag != TAG_DONE)
        return INF_UNSUPPORTED;
    const ULONG size = report->size;
    std::memset(report, 0, sizeof(InfModelReport));
    report->size = size;
    report->backend = backend;
    report->format = format;
    report->support = INF_SUPPORT_NO;
    report->reason = INF_UNSUPPORTED;
    LONG (*query)(CONST_STRPTR, InfModelReport *) = nullptr;
    for (const Backend &candidate : backends) {
        if ((backend == INF_BACKEND_AUTO || backend == candidate.info.backend) &&
            format == candidate.info.format) {
            report->backend = candidate.info.backend;
#ifdef INFERENCE_ENABLE_LLAMA
            if (format == INF_FORMAT_GGUF_V3)
                query = inf_llama_query;
#endif
#ifdef INFERENCE_ENABLE_ORT
            if (format == INF_FORMAT_ORT)
                query = inf_ort_query;
#endif
            break;
        }
    }
    // Formats loaded from memory, and formats or backends absent from
    // this build, cannot be loaded from a file: InfLoadModelFile would
    // return INF_UNSUPPORTED.
    if (!query)
        return INF_OK;
    BackendLock lock;
    try {
        return query(path, report);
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

static InfTensorInfo tensor_info(const InfModel &model, ULONG direction)
{
    if (model.backend == &graph_backend) {
        const auto &graph = *static_cast<const inf_graph::Model *>(model.data);
        const auto &shape = direction == INF_INPUT ? graph.input : graph.output;
        const ULONG bytes = static_cast<ULONG>(shape.elements() * sizeof(float));
        if (shape.vector)
            return {INF_ELEMENT_FP32, INF_LAYOUT_NC, 2, {1, shape.w, 0, 0}, bytes, alignof(float)};
        return {INF_ELEMENT_FP32, INF_LAYOUT_NCHW, 4, {1, shape.c, shape.h, shape.w},
                bytes, alignof(float)};
    }
    if (model.backend->info.backend == INF_BACKEND_NCNN_CPU)
        return direction == INF_INPUT ? input_info : output_info;
    const auto *lif = static_cast<const LifModel *>(model.data);
    ULONG count = direction == INF_INPUT ? lif->channels : lif->pools;
    return {INF_ELEMENT_FP64, INF_LAYOUT_VECTOR, 1,
            {count, 0, 0, 0}, count * 8, alignof(double)};
}

extern "C" LONG InfGetTensorInfo(InfModel *model, ULONG direction, InfTensorInfo *info)
{
    BackendLock lock;
    if (!owns(model) || !model->public_handle || !info || direction > INF_OUTPUT)
        return INF_INVALID;
    if (model->backend->info.capabilities & (INF_CAP_GENERATE | INF_CAP_NAMED_TENSORS))
        return INF_UNSUPPORTED;
    *info = tensor_info(*model, direction);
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
    if (model->backend->info.backend == INF_BACKEND_SNN_CPU) {
        LifStatus rc = lif_create(static_cast<LifModel *>(model->data), 0, &session->lif);
        if (rc != LIF_OK) {
            delete session;
            return rc == LIF_NO_MEMORY ? INF_NO_MEMORY : INF_EXECUTION_FAILED;
        }
    }
#ifdef INFERENCE_ENABLE_LLAMA
    if (model->backend->info.capabilities & INF_CAP_GENERATE) {
        LONG status;
        try {
            status = inf_llama_create_session(model->data, &session->language);
        } catch (const std::bad_alloc &) {
            status = INF_NO_MEMORY;
        } catch (...) {
            status = INF_EXECUTION_FAILED;
        }
        if (status != INF_OK) {
            delete session;
            return status;
        }
    }
#endif
    ++model->references;
    session->next = live_sessions;
    live_sessions = session;
    *result = session;
    return INF_OK;
}

extern "C" LONG InfReleaseSession(InfSession *session)
{
    BackendLock lock;
    if (!session || !owns(session->model))
        return INF_INVALID;
    if (session->active || session->async_pins)
        return INF_BUSY;
    destroy_session(session);
    return INF_OK;
}

namespace {

// The synchronous entry points borrow bindings for the duration of this call.
// A queued caller will supply its own copied bindings to the same adapter.
struct PreparedRequest {
    InfRequest operation;
    ULONG allocation_failure;
    bool temporal;
};

LONG validate_bindings(InfSession *session, const PreparedRequest &prepared)
{
    const InfRequest &request = prepared.operation;
    if (!prepared.temporal) {
        if (!(session->model->backend->info.capabilities & INF_CAP_EVALUATE))
            return INF_UNSUPPORTED;
        if (!request.input || !request.output ||
            !matching_tensor(*request.input, tensor_info(*session->model, INF_INPUT)) ||
            !matching_tensor(*request.output, tensor_info(*session->model, INF_OUTPUT)) ||
            ranges_overlap(*request.input, *request.output))
            return INF_INVALID;
        return INF_OK;
    }
    if (!session->lif)
        return INF_UNSUPPORTED;
    ULONG ticks = request.ticks;
    bool reward = (request.flags & INF_REQUEST_REWARD) != 0;
    auto *input = request.input;
    auto *output = request.output;
    const InfTensorInfo in = tensor_info(*session->model, INF_INPUT);
    const InfTensorInfo out = tensor_info(*session->model, INF_OUTPUT);
    LifView view;
    lif_view(session->lif, &view);
    if (!ticks || ticks > LIF_MAX_TICKS || UINT64_MAX - view.tick < ticks ||
        (request.flags & ~INF_REQUEST_REWARD) || !input || !output ||
        !matching_tensor(*input, in) || !matching_tensor(*output, out) ||
        ranges_overlap(*input, *output) ||
        (reward && (!(request.reward >= -1 && request.reward <= 1) ||
                    !(request.learning_rate >= 0 && request.learning_rate <= 1))))
        return INF_INVALID;
    return INF_OK;
}

LONG advance(InfSession *session, const InfRequest &request)
{
    const ULONG ticks = request.ticks;
    const bool reward = (request.flags & INF_REQUEST_REWARD) != 0;
    const InfTensorInfo in = tensor_info(*session->model, INF_INPUT);
    const InfTensorInfo out = tensor_info(*session->model, INF_OUTPUT);
    LifView view;
    const double value = request.reward, rate = request.learning_rate;
    if (lif_set_input(session->lif, static_cast<const double *>(request.input->data),
                      in.dimensions[0]) != LIF_OK)
        return INF_INVALID;
    // The session has no pending ticks at this boundary. All request parameters
    // are validated above, and this path does not allocate.
    for (ULONG i = 0; i < ticks; ++i) {
        lif_tick(session->lif, nullptr, nullptr);
#ifdef INFERENCE_TEST_ALLOCATIONS
        // Give the client a deterministic observation window inside the large
        // cancellation fixture after its first real state mutation.
        if (i == 0 && ticks == LIF_MAX_TICKS &&
            static_cast<const LifModel *>(session->model->data)->edge_count == 65536)
            Delay(5);
#endif
    }
    lif_publish_rates(session->lif);
    if (reward)
        lif_reward(session->lif, value, ticks * LIF_FIXED_TICK_SECONDS, rate);
    lif_view(session->lif, &view);
    std::memcpy(request.output->data, view.rates, out.bytes);
    return INF_OK;
}

LONG run_prepared(InfSession *session, const PreparedRequest &prepared,
                  InfWorker *worker = nullptr, InfQueueEntry *entry = nullptr)
{
    LONG status = validate_bindings(session, prepared);
    if (status != INF_OK)
        return status;
    if (session->active || (!worker && session->async_pins))
        return INF_BUSY;

    if (worker) {
        ObtainSemaphore(&worker->gate);
        bool run = prepared.temporal ? inf_queue_begin_effects(entry)
                                     : !entry->cancel_requested;
        ReleaseSemaphore(&worker->gate);
        if (!run)
            return INF_CANCELED;
    }
    session->active = true;
    try {
        const InfRequest &request = prepared.operation;
        status = prepared.temporal ? advance(session, request)
            : evaluate(*session, *request.input, *request.output, prepared.allocation_failure, worker != nullptr);
    } catch (const std::bad_alloc &) {
        status = INF_NO_MEMORY;
    } catch (...) {
        status = INF_EXECUTION_FAILED;
    }
    session->active = false;
    return status;
}

} // namespace

extern "C" LONG InfExecute(InfSession *session, const InfTensor *input,
                           const InfTensor *output, const TagItem *options)
{
    ULONG fail_at;
    LONG status = read_options(options, fail_at);
    if (status != INF_OK)
        return status;

    BackendLock lock;
    if (!session || !owns(session->model))
        return INF_INVALID;
    return run_prepared(session, {{sizeof(InfRequest), 0, 0, input, output, 0, 0},
                                  fail_at, false});
}

extern "C" LONG InfGetBackendInfo(ULONG index, InfBackendInfo *info)
{
    if (!info)
        return INF_INVALID;
    if (index >= sizeof(backends) / sizeof(backends[0]))
        return INF_UNSUPPORTED;
    *info = backends[index].info;
    return INF_OK;
}

extern "C" LONG InfRunRequestA(InfSession *session, const InfRequest *request)
{
    BackendLock lock;
    if (!session || !owns(session->model) || !request || request->size != sizeof(*request))
        return INF_INVALID;
    return run_prepared(session, {*request, 0, true});
}

extern "C" LONG InfSessionControlA(InfSession *session, InfSessionControl *control)
{
    BackendLock lock;
    if (!session || !owns(session->model) || !control || control->size != sizeof(*control))
        return INF_INVALID;
    if (!session->lif)
        return INF_UNSUPPORTED;
    if (session->active || session->async_pins)
        return INF_BUSY;
    switch (control->operation) {
    case INF_CONTROL_RESET:
    case INF_CONTROL_RESET_KEEP_LEARNING:
        if (control->bytes || control->capacity || control->used)
            return INF_INVALID;
        lif_reset(session->lif, control->seed, control->operation == INF_CONTROL_RESET_KEEP_LEARNING);
        return INF_OK;
    case INF_CONTROL_SAVE_LEARNING:
        control->used = lif_learning_size(session->lif);
        if (!control->bytes)
            return control->capacity == 0 ? INF_OK : INF_INVALID;
        if (control->capacity < control->used)
            return INF_INVALID;
        return lif_save_learning(session->lif, static_cast<uint8_t *>(control->bytes),
                                 control->used) == LIF_OK ? INF_OK : INF_INVALID;
    case INF_CONTROL_LOAD_LEARNING:
        if (control->used > control->capacity)
            return INF_INVALID;
        return lif_load_learning(session->lif, static_cast<const uint8_t *>(control->bytes),
                                 control->used) == LIF_OK ? INF_OK : INF_MALFORMED;
    default:
        return INF_UNSUPPORTED;
    }
}

static LONG pin_session(InfSession *session, const void *context)
{
    Forbid();
    if (session->async_context && session->async_context != context) {
        Permit();
        return INF_BUSY;
    }
    session->async_context = context;
    ++session->async_pins;
    Permit();
    return INF_OK;
}

extern "C" LONG inf_async_pin_generation(InfSession *session, const void *context)
{
    if (!session || !owns(session->model))
        return INF_INVALID;
    if (!(session->model->backend->info.capabilities & INF_CAP_GENERATE))
        return INF_UNSUPPORTED;
    return pin_session(session, context);
}

extern "C" LONG inf_async_generate(InfSession *session, InfLanguageRun *run,
                                     const char *prompt, ULONG bytes, InfLanguagePiece *piece,
                                     bool (*cancel)(void *), void *cancel_data, InfBackendTrace *trace)
{
    (void)trace;
#ifdef INFERENCE_ENABLE_LLAMA
#ifdef INFERENCE_TRACE_REQUESTS
    trace->between = inf_trace_wall();
#endif
    BackendLock lock;
#ifdef INFERENCE_TRACE_REQUESTS
    trace->acquired = inf_trace_wall();
    trace->cpu_before = inf_trace_cpu();
#endif
    LONG status;
    try {
        status = inf_llama_slice(session->language, run, prompt, bytes, piece, cancel, cancel_data);
    } catch (const std::bad_alloc &) {
        status = INF_NO_MEMORY;
    } catch (...) {
        status = INF_EXECUTION_FAILED;
    }
#ifdef INFERENCE_TRACE_REQUESTS
    trace->cpu_after = inf_trace_cpu();
    trace->finished = inf_trace_wall();
#endif
    return status;
#else
    (void)session; (void)run; (void)prompt; (void)bytes; (void)piece;
    (void)cancel; (void)cancel_data;
    return INF_UNSUPPORTED;
#endif
}

extern "C" LONG inf_async_pin(InfSession *session, const void *context,
                              ULONG operation, const InfRequest *request,
                              InfTensorInfo *output)
{
    if (!session || !owns(session->model) || !request ||
        request->size != sizeof(*request) || request->output || !request->input)
        return INF_INVALID;
    ULONG capability;
    if (operation == INF_ASYNC_EVALUATE) {
        capability = INF_CAP_EVALUATE;
        if (request->flags || request->ticks)
            return INF_INVALID;
    } else if (operation == INF_ASYNC_ADVANCE) {
        capability = INF_CAP_ADVANCE;
        if (!request->ticks || request->ticks > LIF_MAX_TICKS ||
            (request->flags & ~INF_REQUEST_REWARD) ||
            ((request->flags & INF_REQUEST_REWARD) &&
             (!(request->reward >= -1 && request->reward <= 1) ||
              !(request->learning_rate >= 0 && request->learning_rate <= 1))))
            return INF_INVALID;
    } else {
        return INF_UNSUPPORTED;
    }
    if (!(session->model->backend->info.capabilities & capability))
        return INF_UNSUPPORTED;
    if (!matching_tensor(*request->input, tensor_info(*session->model, INF_INPUT)))
        return INF_INVALID;
    *output = tensor_info(*session->model, INF_OUTPUT);
    return pin_session(session, context);
}

extern "C" void inf_async_unpin(InfSession *session)
{
    Forbid();
    if (--session->async_pins == 0)
        session->async_context = nullptr;
    Permit();
}

extern "C" LONG inf_async_execute(InfSession *session, ULONG operation,
                                  const InfRequest *request, InfWorker *worker,
                                  InfQueueEntry *entry)
{
#ifdef INFERENCE_TRACE_REQUESTS
    auto &trace = entry->backend_trace;
    trace.between = inf_trace_wall();
#endif
    BackendLock lock;
#ifdef INFERENCE_TRACE_REQUESTS
    trace.acquired = inf_trace_wall();
    trace.cpu_before = inf_trace_cpu();
#endif
    LONG status = run_prepared(session, {*request, 0, operation == INF_ASYNC_ADVANCE}, worker, entry);
#ifdef INFERENCE_TRACE_REQUESTS
    trace.cpu_after = inf_trace_cpu();
    trace.finished = inf_trace_wall();
#endif
    return status;
}

extern "C" void inf_async_reap_owner(Task *owner, ULONG id)
{
    BackendLock lock;
    for (auto *session = live_sessions; session;) {
        auto *next = session->next;
        const auto *model = session->model;
        if (model->owner == owner && model->owner_id == id && !session->async_pins)
            destroy_session(session);
        session = next;
    }
    for (auto *model = live_models; model;) {
        auto *next = model->next;
        if (model->owner == owner && model->owner_id == id && model->public_handle) {
            model->public_handle = false;
            release(model);
        }
        model = next;
    }
}


extern "C" LONG InfRunTensorRequestA(InfSession *session, const InfTensorRequest *request)
{
    BackendLock lock;
    if (!session || !owns(session->model) || !request || request->size != sizeof(*request))
        return INF_INVALID;
#ifdef INFERENCE_ENABLE_ORT
    if (session->model->backend->info.backend == INF_BACKEND_ORT_CPU)
        return inf_ort_run(session->model->data, request);
#endif
    return INF_UNSUPPORTED;
}
