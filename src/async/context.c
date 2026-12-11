#include <string.h>
#include <aros/config.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <libraries/inference.h>
#include <proto/exec.h>
#define __KERNEL_NOLIBBASE__
#include <proto/kernel.h>
#include "backend.h"
#include "mailbox.h"
#include "worker.h"

#ifdef INFERENCE_TRACE_REQUESTS
#include <aros/debug.h>
enum { trace_limit = 1024 };
struct TraceRow {
    InfQueueEntry entry;
    uint64_t observed;
    unsigned operation, input_tokens, generated_tokens;
};
#endif

enum { worker_limit = 4, session_limit = 8, context_bytes = 256 * 1024 };

struct Stream {
    InfLanguageRun run;
    ULONG prompt_bytes;
    struct InfPartial partial;
    char bytes[INF_PARTIAL_BYTES];
    bool partial_read;
};

struct Work {
    struct InfSession *session;
    struct InfRequest request;
    struct InfTensor input;
    struct InfTensor output;
    ULONG operation;
    LONG status;
    bool borrowed;
    struct Stream *stream;
};

struct InfContext {
    InfWorker worker; /* first member */
    InfMailbox mailbox;
    BYTE completion_signal;
    struct Work *work[INF_QUEUE_SLOTS];
#ifdef INFERENCE_TRACE_REQUESTS
    unsigned trace_count, trace_dropped;
    struct TraceRow trace[trace_limit];
#endif
#ifdef INFERENCE_TEST_ALLOCATIONS
    bool injected_failure;
#endif
};

static unsigned active_workers;

#ifdef INFERENCE_TRACE_REQUESTS
/* Called under the existing gate; printing is deferred until an empty close. */
static void trace_record(struct InfContext *context, InfQueueEntry *entry,
                         unsigned operation, uint64_t observed, unsigned input, unsigned generated)
{
    if (context->trace_count == trace_limit) {
        ++context->trace_dropped;
        return;
    }
    context->trace[context->trace_count++] =
        (struct TraceRow){*entry, observed, operation, input, generated};
}

static void trace_dump(const struct InfContext *context)
{
    for (unsigned i = 0; i < context->trace_count; ++i) {
        const struct TraceRow *row = &context->trace[i];
        const InfQueueEntry *entry = &row->entry;
        const InfBackendTrace *timing = &entry->backend_trace;
        bug("INFTRACE op=%u req=%lu ready=%u rest=%u admit=%lu dispatch=%lu wait=%lu acquired=%lu "
            "finish=%lu publish=%lu seen=%lu cpu0=%lu cpu1=%lu prefill=%u tokens=%u\n",
            row->operation, (unsigned long)entry->key.generation,
            entry->ready_at_admit, entry->ready_at_dispatch,
            (unsigned long)entry->admitted, (unsigned long)entry->dispatched,
            (unsigned long)timing->between, (unsigned long)timing->acquired,
            (unsigned long)timing->finished, (unsigned long)entry->published,
            (unsigned long)row->observed, (unsigned long)timing->cpu_before,
            (unsigned long)timing->cpu_after, row->input_tokens, row->generated_tokens);
    }
    bug("INFTRACE_END count=%u dropped=%u\n", context->trace_count, context->trace_dropped);
}
#endif

static void execute(InfWorker *worker, InfQueueEntry *entry)
{
    struct InfContext *context = (struct InfContext *)worker;
    struct Work *work = context->work[entry->key.slot];
    work->status = inf_async_execute(work->session, work->operation,
                                     &work->request, worker, entry);
}

static void notify(InfWorker *worker)
{
    struct InfContext *context = (struct InfContext *)worker;
    Forbid();
    struct Task *owner = FindTaskByPID(worker->owner_id);
    if (owner && owner == worker->owner)
        Signal(owner, 1UL << context->completion_signal);
    Permit();
}

static void terminal(InfWorker *worker, InfQueueEntry *entry)
{
    struct InfContext *context = (struct InfContext *)worker;
#ifdef INFERENCE_TRACE_REQUESTS
    entry->published = inf_trace_wall();
#endif
    inf_mailbox_publish(&context->mailbox, entry);
    notify(worker);
}

struct CancelCheck {
    InfWorker *worker;
    InfQueueEntry *entry;
};

static bool check_cancel(void *data)
{
    struct CancelCheck *check = data;
    InfWorker *worker = check->worker;
    ObtainSemaphore(&worker->gate);
    bool cancelled = check->entry->cancel_requested ||
        FindTaskByPID(worker->owner_id) != worker->owner;
    ReleaseSemaphore(&worker->gate);
    return cancelled;
}

static bool execute_slice(InfWorker *worker, InfQueueEntry *entry)
{
    struct InfContext *context = (struct InfContext *)worker;
    struct Work *work = context->work[entry->key.slot];
    if (!work->stream) {
        execute(worker, entry);
        return true;
    }

    struct Stream *stream = work->stream;
    struct CancelCheck cancel = {worker, entry};
    InfLanguagePiece piece = {0};
#ifdef INFERENCE_TRACE_REQUESTS
    const unsigned input_before = stream->run.input_done;
    const unsigned generated_before = stream->run.generated;
    InfBackendTrace timing = {0};
#endif
    work->status = inf_async_generate(work->session, &stream->run,
        (const char *)(stream + 1), stream->prompt_bytes, &piece, check_cancel, &cancel,
#ifdef INFERENCE_TRACE_REQUESTS
        &timing
#else
        NULL
#endif
    );
#ifdef INFERENCE_TRACE_REQUESTS
    ObtainSemaphore(&worker->gate);
    entry->backend_trace = timing;
    trace_record(context, entry, INF_CAP_GENERATE, 0, stream->run.input_done - input_before,
                 stream->run.generated - generated_before);
    ReleaseSemaphore(&worker->gate);
#endif
    if (piece.produced) {
        ObtainSemaphore(&worker->gate);
        stream->partial = (struct InfPartial){
            INF_PARTIAL_UTF8_BYTES, stream->run.generated, piece.length, piece.token
        };
        CopyMem(piece.data, stream->bytes, piece.length);
        stream->partial_read = false;
        entry->partial_pending = true;
        notify(worker);
        ReleaseSemaphore(&worker->gate);
    }
    return work->status != INF_BUSY;
}

static bool slice_ready(InfWorker *worker, InfQueueEntry *entry)
{
    (void)worker;
    return !entry->partial_pending;
}

static void reclaim(struct InfContext *context, unsigned slot)
{
    struct Work *work = context->work[slot];
    inf_async_unpin(work->session);
    FreeVec(work);
    context->work[slot] = NULL;
}

static void dispose_context(InfWorker *worker, bool abandoned)
{
    struct InfContext *context = (struct InfContext *)worker;
    while (GetMsg(context->mailbox.events))
        ;
    while (GetMsg(context->mailbox.receipts))
        ;
    for (unsigned i = 0; i < INF_QUEUE_SLOTS; ++i)
        if (context->work[i])
            reclaim(context, i);
    if (abandoned)
        inf_async_reap_owner(worker->owner, worker->owner_id);
    inf_mailbox_close(&context->mailbox);
    FreeVec(context);
    Forbid();
    --active_workers;
    Permit();
}

static void dispose(InfWorker *worker)
{
    dispose_context(worker, false);
}

static void dispose_abandoned(InfWorker *worker)
{
    dispose_context(worker, true);
}

#if defined(__x86_64__) && !defined(__AROSEXEC_SMP__)
/* DOS supplies its return address, result in RDI and NP_ExitData in RSI.
 * Jump into Exec so the last close can unload us without returning here. */
_Static_assert(sizeof(struct JumpVec) == 8, "x86_64 Exec vector layout");
__attribute__((naked)) static void close_from_dos(IPTR result __attribute__((unused)),
                                                IPTR library __attribute__((unused)))
{
    __asm__ volatile (
        "movq %rsi, %rdi\n\t"
        "movq SysBase(%rip), %rsi\n\t"
        "jmp *-552(%rsi)");
}
#endif

LONG InfCreateContext(struct InfContext **result)
{
    if (!result)
        return INF_INVALID;
    *result = NULL;
#if !defined(__x86_64__) || defined(__AROSEXEC_SMP__)
    return INF_UNSUPPORTED;
#else
    void *KernelBase = OpenResource((CONST_STRPTR)"kernel.resource");
    if (!KernelBase || KrnGetCPUCount() != 1)
        return INF_UNSUPPORTED;
    Forbid();
    if (active_workers >= worker_limit) {
        Permit();
        return INF_BUSY;
    }
    ++active_workers;
    Permit();

    struct InfContext *context = AllocVec(sizeof(*context), MEMF_PUBLIC | MEMF_CLEAR);
    if (!context) {
        Forbid();
        --active_workers;
        Permit();
        return INF_NO_MEMORY;
    }
    inf_mailbox_open_passive(&context->mailbox);
    context->completion_signal = AllocSignal(-1);
    if (context->completion_signal < 0) {
        dispose(&context->worker);
        return INF_NO_MEMORY;
    }
    struct Library *hold = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    if (!hold) {
        FreeSignal(context->completion_signal);
        dispose(&context->worker);
        return INF_EXECUTION_FAILED;
    }
    context->worker.execute = execute;
    context->worker.slice = execute_slice;
    context->worker.slice_ready = slice_ready;
#ifdef INFERENCE_ENABLE_LLAMA
    context->worker.stack_bytes = 256 * 1024;
#endif
    context->worker.terminal = terminal;
    context->worker.orphaned = dispose_abandoned;
    context->worker.stopped = dispose;
    context->worker.dos_exit = close_from_dos;
    context->worker.exit_data = (IPTR)hold;
    if (!inf_worker_start(&context->worker)) {
        FreeSignal(context->completion_signal);
        dispose(&context->worker);
        CloseLibrary(hold);
        return INF_NO_MEMORY;
    }
    *result = context;
    return INF_OK;
#endif
}

static bool owns_context(const struct InfContext *context)
{
    struct Task *current = FindTask(NULL);
    return context && context->worker.owner == current &&
        context->worker.owner_id == GetETaskID(current);
}

LONG InfCloseContext(struct InfContext *context)
{
    if (!owns_context(context))
        return INF_INVALID;
    ObtainSemaphore(&context->worker.gate);
    inf_worker_quiesce(&context->worker);
    const bool busy = context->worker.queue.retained_bytes != 0;
    ULONG child_id = context->worker.child_id;
    BYTE signal = context->completion_signal;
    ReleaseSemaphore(&context->worker.gate);
    if (busy)
        return INF_BUSY;
#ifdef INFERENCE_TRACE_REQUESTS
    trace_dump(context);
#endif
    inf_worker_stop(&context->worker);
    /* The worker frees the context before DOS drops its module reference. */
    if (ChildWait(child_id) <= CHILD_ACTIVE)
        return INF_EXECUTION_FAILED;
    ChildFree(child_id);
    FreeSignal(signal);
    return INF_OK;
}

ULONG InfCompletionSignal(struct InfContext *context)
{
    return owns_context(context) ? 1UL << context->completion_signal : 0;
}

static InfQueueEntry *lookup(struct InfContext *context, const struct InfRequestID *id)
{
    if (!id)
        return NULL;
    return inf_queue_find(&context->worker.queue, (InfQueueKey){id->generation, id->slot});
}

static struct Work *allocate_work(struct InfContext *context, size_t bytes)
{
#ifdef INFERENCE_TEST_ALLOCATIONS
    if (!context->injected_failure) {
        context->injected_failure = true;
        return NULL;
    }
#else
    (void)context;
#endif
    return AllocVec(bytes, MEMF_PUBLIC | MEMF_CLEAR);
}

LONG InfSubmitA(struct InfContext *context, struct InfSession *session, ULONG operation,
                const struct InfRequest *request, struct InfRequestID *id)
{
    if (!id || !owns_context(context))
        return INF_INVALID;
    *id = (struct InfRequestID){0};
    struct InfTensorInfo output;
    LONG status = inf_async_pin(session, context, operation, request, &output);
    if (status != INF_OK)
        return status;

    const size_t input_bytes = request->input->info.bytes;
    const size_t output_offset = (input_bytes + output.alignment - 1) &
        ~((size_t)output.alignment - 1);
    const size_t bytes = sizeof(struct Work) + output_offset + output.bytes;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = worker->stopping ? NULL
        : inf_queue_admit(&worker->queue, session, bytes, session_limit, context_bytes);
    if (!entry) {
        status = INF_BUSY;
    } else {
        struct Work *work = allocate_work(context, bytes);
        if (!work) {
            inf_queue_rollback(&worker->queue, entry);
            status = INF_NO_MEMORY;
        } else {
            work->session = session;
            work->operation = operation;
            work->request = *request;
            work->input = *request->input;
            work->input.data = work + 1;
            work->input.capacity = input_bytes;
            CopyMem(request->input->data, work->input.data, input_bytes);
            work->output = (struct InfTensor){
                .info = output, .data = (unsigned char *)(work + 1) + output_offset,
                .capacity = output.bytes
            };
            work->request.input = &work->input;
            work->request.output = &work->output;
            context->work[entry->key.slot] = work;
#ifdef INFERENCE_TRACE_REQUESTS
            entry->admitted = inf_trace_wall();
            entry->ready_at_admit = worker->queue.ready_count;
#endif
            *id = (struct InfRequestID){entry->key.generation, entry->key.slot};
            inf_worker_wake(worker);
        }
    }
    ReleaseSemaphore(&worker->gate);
    if (status != INF_OK)
        inf_async_unpin(session);
    return status;
}

LONG InfCancel(struct InfContext *context, const struct InfRequestID *id)
{
    if (!owns_context(context))
        return INF_INVALID;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry && entry->handle_live) {
        if (inf_queue_cancel(&worker->queue, entry))
            terminal(worker, entry);
        inf_worker_wake(worker);
        status = INF_OK;
    }
    ReleaseSemaphore(&worker->gate);
    return status;
}

static void snapshot(struct InfContext *context, const InfQueueEntry *entry,
                     struct InfAsyncStatus *result)
{
    const struct Work *work = context->work[entry->key.slot];
    const bool done = entry->phase == INF_QUEUE_TERMINAL;
    result->id = (struct InfRequestID){entry->key.generation, entry->key.slot};
    result->phase = entry->phase;
    result->flags = entry->cancel_requested ? INF_ASYNC_CANCEL_REQUESTED : 0;
    result->status = !done ? INF_BUSY : entry->canceled ? INF_CANCELED : work->status;
    if (!done && entry->effects_started)
        result->flags |= INF_ASYNC_EFFECTS_STARTED;
    if (done && ((result->status == INF_OK && entry->effects_started) ||
                 (work->stream && work->stream->partial.sequence)))
        result->flags |= INF_ASYNC_EFFECTS_COMMITTED;
    result->result_bytes = result->status == INF_OK ? work->output.capacity : 0;
}

LONG InfPollRequest(struct InfContext *context, const struct InfRequestID *id,
                    struct InfAsyncStatus *result)
{
    if (!owns_context(context) || !result)
        return INF_INVALID;
    ObtainSemaphore(&context->worker.gate);
    InfQueueEntry *entry = lookup(context, id);
    const bool valid = entry && entry->handle_live;
    if (valid)
        snapshot(context, entry, result);
    ReleaseSemaphore(&context->worker.gate);
    return valid ? INF_OK : INF_INVALID;
}

LONG InfGetCompletion(struct InfContext *context, struct InfAsyncStatus *result)
{
    if (!owns_context(context) || !result)
        return INF_INVALID;
    ObtainSemaphore(&context->worker.gate);
    InfTerminalMessage *event = (InfTerminalMessage *)GetMsg(context->mailbox.events);
    if (event) {
        InfQueueEntry *entry = inf_queue_find(&context->worker.queue, event->key);
        context->work[event->key.slot]->borrowed = true;
        snapshot(context, entry, result);
#ifdef INFERENCE_TRACE_REQUESTS
        const struct Work *work = context->work[event->key.slot];
        if (!work->stream && entry->backend_trace.finished)
            trace_record(context, entry, work->operation, inf_trace_wall(), 0, 0);
#endif
    }
    ReleaseSemaphore(&context->worker.gate);
    return event ? INF_OK : INF_EMPTY;
}

LONG InfAckCompletion(struct InfContext *context, const struct InfRequestID *id)
{
    if (!owns_context(context))
        return INF_INVALID;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry && context->work[id->slot]->borrowed) {
        context->work[id->slot]->borrowed = false;
        ReplyMsg(&context->mailbox.envelopes[id->slot].message);
        InfQueueEntry *receipt = inf_mailbox_receipt(&context->mailbox, &worker->queue);
        if (receipt == entry) {
            if (inf_queue_ack(&worker->queue, entry))
                reclaim(context, id->slot);
            status = INF_OK;
        } else {
            status = INF_EXECUTION_FAILED;
        }
    }
    ReleaseSemaphore(&worker->gate);
    return status;
}

LONG InfCopyResult(struct InfContext *context, const struct InfRequestID *id,
                   APTR bytes, ULONG capacity)
{
    if (!owns_context(context) || !bytes)
        return INF_INVALID;
    ObtainSemaphore(&context->worker.gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry && entry->handle_live && context->work[id->slot]->stream) {
        status = INF_UNSUPPORTED;
    } else if (entry && entry->handle_live) {
        struct InfAsyncStatus result;
        snapshot(context, entry, &result);
        status = result.status;
        if (status == INF_OK) {
            if (capacity < result.result_bytes)
                status = INF_INVALID;
            else
                CopyMem(context->work[id->slot]->output.data, bytes, result.result_bytes);
        }
    }
    ReleaseSemaphore(&context->worker.gate);
    return status;
}

LONG InfReleaseRequest(struct InfContext *context, const struct InfRequestID *id)
{
    if (!owns_context(context))
        return INF_INVALID;
    ObtainSemaphore(&context->worker.gate);
    InfQueueEntry *entry = lookup(context, id);
    const bool valid = entry && entry->handle_live;
    if (valid && inf_queue_release(&context->worker.queue, entry))
        reclaim(context, id->slot);
    ReleaseSemaphore(&context->worker.gate);
    return valid ? INF_OK : INF_INVALID;
}

LONG InfSubmitGenerationA(struct InfContext *context, struct InfSession *session,
                          const struct InfGeneration *options, struct InfRequestID *id)
{
    if (!owns_context(context) || !options || !id)
        return INF_INVALID;
    *id = (struct InfRequestID){0};
    if ((options->size != sizeof(*options) &&
         options->size != sizeof(struct InfGenerationOptions)) || !options->prompt ||
        !options->prompt_bytes || options->prompt_bytes > INF_LANGUAGE_PROMPT_BYTES ||
        !options->max_tokens || options->max_tokens > INF_GENERATION_REQUEST_MAX_TOKENS)
        return INF_INVALID;
    const ULONG flags = options->size == sizeof(struct InfGenerationOptions)
        ? ((const struct InfGenerationOptions *)options)->flags : 0;
    if (flags & ~INF_GENERATION_PARSE_SPECIAL)
        return INF_INVALID;
    LONG status = inf_async_pin_generation(session, context);
    if (status != INF_OK)
        return status;

    const size_t bytes = sizeof(struct Work) + sizeof(struct Stream) + options->prompt_bytes;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = worker->stopping ? NULL
        : inf_queue_admit(&worker->queue, session, bytes, session_limit, context_bytes);
    if (!entry) {
        status = INF_BUSY;
    } else {
        struct Work *work = allocate_work(context, bytes);
        if (!work) {
            inf_queue_rollback(&worker->queue, entry);
            status = INF_NO_MEMORY;
        } else {
            work->session = session;
            work->stream = (struct Stream *)(work + 1);
            work->stream->run.max_tokens = options->max_tokens;
            work->stream->run.parse_special = (flags & INF_GENERATION_PARSE_SPECIAL) != 0;
            work->stream->prompt_bytes = options->prompt_bytes;
            CopyMem(options->prompt, work->stream + 1, options->prompt_bytes);
            context->work[entry->key.slot] = work;
#ifdef INFERENCE_TRACE_REQUESTS
            entry->admitted = inf_trace_wall();
            entry->ready_at_admit = worker->queue.ready_count;
#endif
            *id = (struct InfRequestID){entry->key.generation, entry->key.slot};
            inf_worker_wake(worker);
        }
    }
    ReleaseSemaphore(&worker->gate);
    if (status != INF_OK)
        inf_async_unpin(session);
    return status;
}

LONG InfGetPartial(struct InfContext *context, const struct InfRequestID *id,
                   struct InfPartial *info, APTR bytes, ULONG capacity)
{
    if (!owns_context(context) || !info || !bytes)
        return INF_INVALID;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry && context->work[id->slot]->stream) {
        struct Stream *stream = context->work[id->slot]->stream;
        status = INF_EMPTY;
        if (entry->partial_pending) {
            if (capacity < stream->partial.bytes) {
                status = INF_INVALID;
            } else {
                CopyMem(stream->bytes, bytes, stream->partial.bytes);
                *info = stream->partial;
                stream->partial_read = true;
                status = INF_OK;
            }
        }
    }
    ReleaseSemaphore(&worker->gate);
    return status;
}

LONG InfAckPartial(struct InfContext *context, const struct InfRequestID *id, ULONG sequence)
{
    if (!owns_context(context))
        return INF_INVALID;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry && entry->partial_pending) {
        struct Stream *stream = context->work[id->slot]->stream;
        if (stream && stream->partial_read && stream->partial.sequence == sequence) {
            if (inf_queue_ack_partial(&worker->queue, entry))
                reclaim(context, id->slot);
            inf_worker_wake(worker);
            status = INF_OK;
        }
    }
    ReleaseSemaphore(&worker->gate);
    return status;
}

LONG InfGetLastSequence(struct InfContext *context, const struct InfRequestID *id,
                        ULONG *sequence)
{
    if (!owns_context(context) || !sequence)
        return INF_INVALID;
    InfWorker *worker = &context->worker;
    ObtainSemaphore(&worker->gate);
    InfQueueEntry *entry = lookup(context, id);
    LONG status = INF_INVALID;
    if (entry) {
        const struct Stream *stream = context->work[id->slot]->stream;
        status = stream ? INF_OK : INF_UNSUPPORTED;
        if (stream)
            *sequence = stream->partial.sequence;
    }
    ReleaseSemaphore(&worker->gate);
    return status;
}
