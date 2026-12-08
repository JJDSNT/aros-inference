#include <stdbool.h>
#include <stdio.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

static struct Task *observer;
static ULONG ready;
static bool produced;

static LONG client(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    struct InfModel *model = NULL;
    struct InfSession *session = NULL;
    struct InfContext *context = NULL;
    const char prompt[] = "The capital of France is";
    struct InfGeneration options = {sizeof(options), prompt, sizeof(prompt) - 1, 16};
    struct InfRequestID id;
    if (InferenceBase && InfCreateContext(&context) == INF_OK &&
        InfLoadModelFile(INF_BACKEND_AUTO, INF_FORMAT_GGUF_V3,
                         (CONST_STRPTR)"SYS:e4-model.gguf", &model) == INF_OK &&
        InfCreateSession(model, &session, NULL) == INF_OK &&
        InfSubmitGenerationA(context, session, &options, &id) == INF_OK) {
        struct InfPartial partial;
        char bytes[256];
        LONG code;
        while ((code = InfGetPartial(context, &id, &partial, bytes, sizeof(bytes))) == INF_EMPTY)
            Wait(InfCompletionSignal(context));
        produced = code == INF_OK && partial.sequence == 1;
    }
    if (InferenceBase)
        CloseLibrary(InferenceBase);
    Signal(observer, ready);
    Wait(SIGBREAKF_CTRL_C);
    return produced ? 0 : 20;
}

static bool listed(void)
{
    Forbid();
    bool result = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") != NULL;
    Permit();
    return result;
}

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E4_VERSION);
    if (!InferenceBase)
        return 20;
    observer = FindTask(NULL);
    BYTE bit = AllocSignal(-1);
    if (bit < 0) {
        CloseLibrary(InferenceBase);
        return 20;
    }
    ready = 1UL << bit;
    struct Process *child = CreateNewProcTags(
        NP_Entry, (IPTR)client, NP_NotifyOnDeath, (IPTR)TRUE,
        NP_Name, (IPTR)"e4-abandon-client", NP_CopyVars, (IPTR)FALSE,
        NP_StackSize, (IPTR)1048576, NP_CloseInput, (IPTR)FALSE,
        NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    if (!child) {
        FreeSignal(bit);
        CloseLibrary(InferenceBase);
        return 20;
    }
    ULONG id = GetETaskID(&child->pr_Task);
    Wait(ready);
    RemLibrary(InferenceBase);
    bool ok = produced && (InferenceBase->lib_Flags & LIBF_DELEXP);
    CloseLibrary(InferenceBase);
    ok &= listed();
    Signal(&child->pr_Task, SIGBREAKF_CTRL_C);
    ChildWait(id);
    ChildFree(id);
    for (unsigned i = 0; listed() && i < 100; ++i)
        Delay(1);
    ok &= !listed();
    FreeSignal(bit);
    puts(ok ? "E4 ABANDONED FULL PARTIAL EXPUNGE PASS" : "E4 ABANDONED FULL PARTIAL EXPUNGE FAIL");
    return ok ? 0 : 20;
}
