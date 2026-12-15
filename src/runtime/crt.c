/* inference.library's own C runtime context (ISSUE-0029).
 *
 * posixc, stdc and stdcio are per-task libraries: OpenLibrary from a task
 * that already has a base returns that base. Library init runs in the
 * first opener's task, so opening them there (what libautoinit's LIBS set
 * does) made the library hold its first client program's own C runtime
 * instance, which that program ends at exit and which the next program in
 * the same task (the next Shell command) is handed again.
 *
 * Instead the library defines the base variables the C runtime linklib
 * stubs use, which keeps the linker from pulling the linklibs' autoinit
 * objects, and fills them from a process of its own: "inference-runtime"
 * opens posixc (whose own per-task stdc/stdcio bases are adopted, as
 * AROS's compiler/startup/relbases.c does for rel-linked programs) and
 * keeps them until the library is expunged. The process is orphaned
 * before it opens them, so that the new bases are not linked to its
 * creator's (genmodule's parent fallback). No client program's start or
 * end touches that instance, and the shared state the library keeps
 * between clients (backend globals, caches, libstdc++ statics) is
 * allocated from it.
 *
 * Start: INIT set, before the C++ constructors run. Stop: EXIT set, after
 * the destructors. The process ends like the helper processes of
 * bluetooth.library and Envoy's nipc.library: it replies to the stop
 * message under Forbid() and returns, so the expunging task cannot run
 * again, and the segment cannot be unloaded, before the process has left
 * the library's code. */
#include <aros/symbolsets.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/ports.h>
#include <libraries/posixc.h>
#include <proto/dos.h>
#include <proto/exec.h>

struct PosixCBase *PosixCBase;
struct StdCBase *StdCBase;
struct StdCIOBase *StdCIOBase;

struct RuntimeMessage {
    struct Message message;
    BOOL ok;
};

static struct Process *runtime;

static void runtime_entry(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    struct RuntimeMessage *start, *stop;

    WaitPort(&me->pr_MsgPort);
    start = (struct RuntimeMessage *)GetMsg(&me->pr_MsgPort);

    /* The instance's stdin, stdout and stderr: the library has no console. */
    BPTR input = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE);
    BPTR output = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    BPTR old_input = SelectInput(input);
    BPTR old_output = SelectOutput(output);
    BPTR old_error = SelectErrorOutput(output);

    struct PosixCBase *posixc = input && output ?
        (struct PosixCBase *)OpenLibrary((CONST_STRPTR)"posixc.library", 0) : NULL;
    if (posixc && posixc->StdCBase && posixc->StdCIOBase) {
        PosixCBase = posixc;
        StdCBase = posixc->StdCBase;
        StdCIOBase = posixc->StdCIOBase;
        start->ok = TRUE;
        ReplyMsg(&start->message);

        WaitPort(&me->pr_MsgPort);
        stop = (struct RuntimeMessage *)GetMsg(&me->pr_MsgPort);
        PosixCBase = NULL;
        StdCBase = NULL;
        StdCIOBase = NULL;
    } else {
        start->ok = FALSE;
        stop = start;
    }
    if (posixc)
        CloseLibrary((struct Library *)posixc);
    SelectErrorOutput(old_error);
    SelectOutput(old_output);
    SelectInput(old_input);
    if (output)
        Close(output);
    if (input)
        Close(input);

    /* Forbid() lasts until this process is gone: the task waiting for the
     * reply runs again only once no code of the library is executing here. */
    Forbid();
    ReplyMsg(&stop->message);
}

/* Sends one message to the runtime process and waits for its reply. */
static BOOL runtime_call(void)
{
    /* Match the current caller, including an expunger in a different task,
     * and keep shutdown possible even if allocating a signal would fail. */
    struct MsgPort reply = {0};
    struct RuntimeMessage message = {0};
    reply.mp_Node.ln_Type = NT_MSGPORT;
    reply.mp_Flags = PA_SIGNAL;
    reply.mp_SigBit = SIGB_SINGLE;
    reply.mp_SigTask = FindTask(NULL);
    NewList(&reply.mp_MsgList);
    message.message.mn_Node.ln_Type = NT_MESSAGE;
    message.message.mn_ReplyPort = &reply;
    message.message.mn_Length = sizeof(message);
    SetSignal(0, SIGF_SINGLE);
    PutMsg(&runtime->pr_MsgPort, &message.message);
    WaitPort(&reply);
    GetMsg(&reply);
    SetSignal(0, SIGF_SINGLE);
    return message.ok;
}

static int runtime_start(struct ExecBase *sysbase)
{
    (void)sysbase;
    runtime = CreateNewProcTags(
        NP_Entry, (IPTR)runtime_entry, NP_Name, (IPTR)"inference-runtime",
        NP_StackSize, 65536, NP_CopyVars, (IPTR)FALSE,
        NP_Input, BNULL, NP_Output, BNULL, NP_Error, BNULL,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, NP_CloseError, (IPTR)FALSE,
        TAG_DONE);
    if (!runtime)
        return FALSE;
    /* Detach it from its creator, the client task that happens to run the
     * library's init, before it opens anything: a per-task library opened
     * by a task with a parent links the new base to the parent's base
     * (genmodule's parent fallback), which is that client program's C
     * runtime instance again. Orphaned, the process has no parent. */
    ChildOrphan(GetETaskID(&runtime->pr_Task));
    if (!runtime_call()) {
        /* The process has replied under Forbid() and ended. */
        runtime = NULL;
        return FALSE;
    }
    return TRUE;
}

static void runtime_stop(struct ExecBase *sysbase)
{
    (void)sysbase;
    if (runtime) {
        runtime_call();
        runtime = NULL;
    }
}

/* INIT runs after the LIBS set and before the constructors; EXIT runs in
 * reverse after the destructors. The lowest priority makes this the first
 * INIT and the last EXIT function. */
ADD2INIT(runtime_start, -127);
ADD2EXIT(runtime_stop, -127);
