#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <exec/libraries.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <proto/timer.h>

#define WEIGHTS_BYTES 23988
#define REPEATS 128

struct Client {
    struct InfModel *model;
    struct InfSession *session;
    float pixels[784];
    float logits[10];
    struct InfTensor input;
    struct InfTensor output;
};

static int read_weights(const char *path, unsigned char *bytes)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    int ok = fread(bytes, 1, WEIGHTS_BYTES, file) == WEIGHTS_BYTES &&
             fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok;
}

static LONG prepare(struct Library *InferenceBase, const unsigned char *weights,
                    struct Client *client)
{
    ULONG format;
    LONG status = InfQueryBackend(INF_BACKEND_NCNN_CPU, &format);
    if (status != INF_OK)
        return status;
    status = InfLoadModel(INF_BACKEND_NCNN_CPU, format, weights, WEIGHTS_BYTES,
                          &client->model, NULL);
    if (status != INF_OK)
        return status;
    status = InfGetTensorInfo(client->model, INF_INPUT, &client->input.info);
    if (status == INF_OK)
        status = InfGetTensorInfo(client->model, INF_OUTPUT, &client->output.info);
    if (status == INF_OK)
        status = InfCreateSession(client->model, &client->session, NULL);
    client->input.data = client->pixels;
    client->input.capacity = sizeof(client->pixels);
    client->output.data = client->logits;
    client->output.capacity = sizeof(client->logits);
    return status;
}

static LONG cleanup(struct Library *InferenceBase, struct Client *client)
{
    LONG session = client->session ? InfReleaseSession(client->session) : INF_OK;
    LONG model = client->model ? InfReleaseModel(client->model) : INF_OK;
    return session != INF_OK ? session : model;
}

static void fill_ramp(struct Client *client)
{
    for (unsigned i = 0; i < 784; ++i)
        client->pixels[i] = (float)(i % 17) / 16.0f;
}

static void print_logits(const char *fixture, const struct Client *client)
{
    printf("%s", fixture);
    for (unsigned i = 0; i < 10; ++i)
        printf(" %.9g", (double)client->logits[i]);
    puts("");
}

static int check(int condition, const char *name)
{
    printf("%s %s\n", condition ? "PASS" : "FAIL", name);
    fflush(stdout);
    return condition;
}

static int verify_failures(struct Library *InferenceBase, unsigned char *weights,
                           struct Client *client)
{
    struct InfModel *model = NULL;
    ULONG ignored;
    int ok = check(InfQueryBackend(0, &ignored) == INF_UNSUPPORTED,
                   "unsupported backend");
    ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, 0, weights, WEIGHTS_BYTES,
                             &model, NULL) == INF_UNSUPPORTED && !model,
                "unsupported artifact format");
    ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                             WEIGHTS_BYTES - 1, &model, NULL) == INF_MALFORMED && !model,
                "truncated artifact");
    ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                             WEIGHTS_BYTES + 1, &model, NULL) == INF_MALFORMED && !model,
                "oversized artifact");
    weights[0] = 1;
    ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                             WEIGHTS_BYTES, &model, NULL) == INF_MALFORMED && !model,
                "invalid weight block tag");
    weights[0] = 0;
    unsigned char data[4];
    memcpy(data, weights + 4, 4);
    memcpy(weights + 4, "\x00\x00\x80\x7f", 4);
    ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                             WEIGHTS_BYTES, &model, NULL) == INF_MALFORMED && !model,
                "nonfinite weight");
    memcpy(weights + 4, data, 4);

    struct InfTensor invalid = client->input;
    invalid.info.dimensions[3]--;
    client->logits[0] = 123;
    ok &= check(InfExecute(client->session, &invalid, &client->output, NULL) == INF_INVALID &&
                client->logits[0] == 123, "invalid shape and untouched output");
    invalid = client->input;
    invalid.info.element = 0;
    ok &= check(InfExecute(client->session, &invalid, &client->output, NULL) == INF_INVALID,
                "invalid element type");
    invalid = client->input;
    invalid.capacity--;
    ok &= check(InfExecute(client->session, &invalid, &client->output, NULL) == INF_INVALID,
                "short input buffer");
    invalid = client->output;
    invalid.data = client->pixels;
    ok &= check(InfExecute(client->session, &client->input, &invalid, NULL) == INF_INVALID,
                "overlapping buffers");
    client->pixels[0] = 2.0f;
    ok &= check(InfExecute(client->session, &client->input, &client->output, NULL) == INF_INVALID,
                "pixel outside normalized range");
    client->pixels[0] = 0.0f;
    struct TagItem unsupported[] = {{TAG_USER + 1, 0}, {TAG_DONE, 0}};
    ok &= check(InfExecute(client->session, &client->input, &client->output, unsupported) ==
                INF_UNSUPPORTED, "unknown option");
#ifdef INFERENCE_TEST_ALLOCATIONS
    struct TagItem failure[] = {{TAG_USER + 0x1900, 0}, {TAG_DONE, 0}};
    for (ULONG i = 1; i <= 4; ++i) {
        failure[0].ti_Data = i;
        ok &= check(InfLoadModel(INF_BACKEND_NCNN_CPU, INF_FORMAT_MNIST12_FP32, weights,
                                 WEIGHTS_BYTES, &model, failure) == INF_NO_MEMORY && !model,
                    "model allocation rollback");
    }
    failure[0].ti_Data = 1;
    struct InfSession *session = NULL;
    ok &= check(InfCreateSession(client->model, &session, failure) == INF_NO_MEMORY && !session,
                "session allocation rollback");
    for (ULONG i = 1; i <= 9; ++i) {
        failure[0].ti_Data = i;
        client->logits[0] = 123;
        ok &= check(InfExecute(client->session, &client->input, &client->output,
                               failure) == INF_NO_MEMORY && client->logits[0] == 123,
                    "request allocation rollback");
    }
    ok &= check(InfExecute(client->session, &client->input, &client->output, NULL) == INF_OK,
                "request retry");
#endif
    return ok;
}

struct Worker {
    struct Task *parent;
    struct Task *task;
    ULONG ready;
    const unsigned char *weights;
    struct InfSession *foreign_session;
    float expected[10];
    LONG status;
    int rejects_foreign;
};

static LONG worker_entry(void)
{
    struct Worker *worker = FindTask(NULL)->tc_UserData;
    worker->task = FindTask(NULL);
    struct Library *InferenceBase = OpenLibrary("inference.library", INF_EXPERIMENTAL_VERSION);
    struct Client client = {0};
    worker->status = InferenceBase ? prepare(InferenceBase, worker->weights, &client)
                                   : INF_EXECUTION_FAILED;
    if (worker->status == INF_OK) {
        worker->rejects_foreign =
            InfExecute(worker->foreign_session, &client.input, &client.output, NULL) == INF_INVALID;
        worker->status = InfExecute(client.session, &client.input, &client.output, NULL);
    }
    Signal(worker->parent, worker->ready);
    Wait(SIGBREAKF_CTRL_C);
    if (worker->status == INF_OK) {
        worker->status = InfExecute(client.session, &client.input, &client.output, NULL);
        if (worker->status == INF_OK &&
            memcmp(client.logits, worker->expected, sizeof(client.logits)) != 0)
            worker->status = INF_EXECUTION_FAILED;
    }
    if (InferenceBase) {
        LONG released = cleanup(InferenceBase, &client);
        if (worker->status == INF_OK)
            worker->status = released;
        CloseLibrary(InferenceBase);
    }
    return worker->status;
}

static int listed(void)
{
    Forbid();
    int present = FindName(&SysBase->LibList, "inference.library") != NULL;
    Permit();
    return present;
}

static int verify_clients(struct Library *InferenceBase, const unsigned char *weights,
                          struct Client *client, const float *zeros)
{
    BYTE ready = AllocSignal(-1);
    int ok = 0;
    if (ready >= 0 && GetETask(FindTask(NULL))) {
        struct Worker worker = {.parent = FindTask(NULL), .ready = 1UL << ready,
                                .weights = weights,
                                .foreign_session = client->session};
        memcpy(worker.expected, zeros, sizeof(worker.expected));
        struct Process *process = CreateNewProcTags(
            NP_Entry, (IPTR)worker_entry, NP_UserData, (IPTR)&worker,
            NP_NotifyOnDeath, (IPTR)TRUE,
            NP_Name, (IPTR)"inference-test-worker", NP_StackSize, (IPTR)65536,
            NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
        if (process) {
            Wait(worker.ready);
            ok = check(worker.task != worker.parent && worker.status == INF_OK,
                       "second client task opened and inferred");
            ok &= check(worker.rejects_foreign, "cross-task session rejected");
            RemLibrary(InferenceBase);
            ok &= check(listed() && (InferenceBase->lib_Flags & LIBF_DELEXP),
                        "expunge deferred with two clients");
            ok &= check(InfExecute(client->session, &client->input, &client->output, NULL)
                        == INF_OK, "parent inference while removal pending");
            ULONG child = GetETaskID(&process->pr_Task);
            Signal(worker.task, SIGBREAKF_CTRL_C);
            ChildWait(child);
            ChildFree(child);
            ok &= check(worker.status == INF_OK, "worker session isolated and released");
            ok &= check(listed(), "parent keeps module live after worker close");
        } else {
            check(0, "start second client task");
        }
    }
    if (ready >= 0)
        FreeSignal(ready);
    return ok;
}

static unsigned long long microseconds(struct Device *TimerBase)
{
    struct timeval now;
    GetSysTime(&now);
    return (unsigned long long)now.tv_secs * 1000000 + now.tv_micro;
}

int main(int argc, char **argv)
{
    int verify = argc == 3 && strcmp(argv[2], "--verify") == 0;
    if (argc != 2 && !verify) {
        fputs("usage: inferencetest <mnist.bin> [--verify]\n", stderr);
        return 20;
    }

    unsigned char *weights = malloc(WEIGHTS_BYTES);
    struct Client *client = calloc(1, sizeof(*client));
    struct timerequest timer = {0};
    struct Device *TimerBase = NULL;
    if (verify && OpenDevice(TIMERNAME, UNIT_MICROHZ, (struct IORequest *)&timer, 0) == 0)
        TimerBase = timer.tr_node.io_Device;
    IPTR before = AvailMem(0);
    struct Library *InferenceBase = NULL;
    int ok = weights && client && read_weights(argv[1], weights);
    if (!ok)
        fputs("could not read the exact E1 weight payload\n", stderr);
    if (ok) {
        InferenceBase = OpenLibrary("inference.library", INF_EXPERIMENTAL_VERSION);
        ok = check(InferenceBase != NULL, "OpenLibrary inference.library");
    }
    IPTR opened = AvailMem(0);
    unsigned long long start = TimerBase ? microseconds(TimerBase) : 0;
    if (ok)
        ok = check(prepare(InferenceBase, weights, client) == INF_OK, "prepare model and session");
    unsigned long long prepared = TimerBase ? microseconds(TimerBase) : 0;
    IPTR loaded = AvailMem(0), low = loaded;
    float zeros[10];
    if (ok) {
        printf("backend=ncnn-cpu format=mnist12-fp32 rank=%lu/%lu\n",
               (unsigned long)client->input.info.rank, (unsigned long)client->output.info.rank);
        ok = check(InfExecute(client->session, &client->input, &client->output, NULL) == INF_OK,
                   "zero input");
        if (ok) {
            memcpy(zeros, client->logits, sizeof(zeros));
            print_logits("zeros", client);
        }
    }
    if (ok && verify)
        ok = verify_failures(InferenceBase, weights, client);
    if (ok) {
        fill_ramp(client);
        ok = check(InfExecute(client->session, &client->input, &client->output, NULL) == INF_OK,
                   "ramp input");
        if (ok)
            print_logits("ramp", client);
    }
    if (ok && verify) {
        ok = check(InfReleaseModel(client->model) == INF_OK, "session retains released model");
        client->model = NULL;
        unsigned long long first = TimerBase ? microseconds(TimerBase) : 0;
        for (unsigned i = 0; i < REPEATS && ok; ++i) {
            ok = InfExecute(client->session, &client->input, &client->output, NULL) == INF_OK;
            IPTR available = AvailMem(0);
            if (available < low)
                low = available;
        }
        unsigned long long last = TimerBase ? microseconds(TimerBase) : 0;
        ok = check(ok, "128 repeated requests");
        if (TimerBase && prepared >= start && last >= first)
            printf("prepare_us=%llu repeated_us=%llu runs=%u\n",
                   prepared - start, last - first, REPEATS);
        if (ok)
            ok = verify_clients(InferenceBase, weights, client, zeros);
    }
    if (InferenceBase) {
        ok &= check(cleanup(InferenceBase, client) == INF_OK, "release handles");
        CloseLibrary(InferenceBase);
        if (verify && ok) {
            ok = check(!listed(), "last close expunged library");
            InferenceBase = OpenLibrary("inference.library", INF_EXPERIMENTAL_VERSION);
            ok &= check(InferenceBase != NULL, "reopen library");
            if (InferenceBase) {
                RemLibrary(InferenceBase);
                CloseLibrary(InferenceBase);
            }
            ok &= check(!listed(), "reopened base expunged");
        }
    }
    if (verify)
        printf("guest_free total=%lu before=%lu opened=%lu loaded=%lu between_requests_min=%lu after=%lu\n",
               (unsigned long)AvailMem(MEMF_TOTAL), (unsigned long)before, (unsigned long)opened, (unsigned long)loaded,
               (unsigned long)low, (unsigned long)AvailMem(0));
    if (TimerBase)
        CloseDevice((struct IORequest *)&timer);
    free(client);
    free(weights);
    if (ok && verify)
        puts("INFERENCE E1 COMPLETE");
    return ok ? 0 : 20;
}
