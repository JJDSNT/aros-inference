#include <aros/config.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <libraries/inference.h>
#include <proto/exec.h>
#include "mailbox.h"
#include "worker.h"

enum { worker_limit = 4 };

struct InfContext {
    InfWorker worker; /* first member */
    InfMailbox mailbox;
};

static unsigned active_workers;

static void execute(InfWorker *worker, InfQueueEntry *entry)
{
    (void)worker;
    (void)entry;
}

static void terminal(InfWorker *worker, InfQueueEntry *entry)
{
    struct InfContext *context = (struct InfContext *)worker;
    inf_mailbox_publish(&context->mailbox, entry);
}

static void dispose(InfWorker *worker)
{
    struct InfContext *context = (struct InfContext *)worker;
    inf_mailbox_close(&context->mailbox);
    FreeVec(context);
    Forbid();
    --active_workers;
    Permit();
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
    struct Library *hold = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    if (!hold) {
        dispose(&context->worker);
        return INF_EXECUTION_FAILED;
    }
    context->worker.execute = execute;
    context->worker.terminal = terminal;
    context->worker.orphaned = dispose;
    context->worker.stopped = dispose;
    context->worker.dos_exit = close_from_dos;
    context->worker.exit_data = (IPTR)hold;
    if (!inf_worker_start(&context->worker)) {
        dispose(&context->worker);
        CloseLibrary(hold);
        return INF_NO_MEMORY;
    }
    *result = context;
    return INF_OK;
#endif
}

LONG InfCloseContext(struct InfContext *context)
{
    if (!context || context->worker.owner != FindTask(NULL) ||
        context->worker.owner_id != GetETaskID(FindTask(NULL)))
        return INF_INVALID;
    ULONG child_id = context->worker.child_id;
    inf_worker_stop(&context->worker);
    /* The worker frees the context before DOS drops its module reference. */
    if (ChildWait(child_id) <= CHILD_ACTIVE)
        return INF_EXECUTION_FAILED;
    ChildFree(child_id);
    return INF_OK;
}
