/* Exercise lifetime of the actual disk-loaded v3 module. */
#include <stdio.h>
#include <stdbool.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <exec/execbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>

static struct Task *observer;
static ULONG ready;
static LONG orphan_status;

static bool listed(void)
{
    Forbid();
    bool present = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") != NULL;
    Permit();
    return present;
}

static LONG abandoning_client(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    struct InfContext *context = NULL;
    orphan_status = InferenceBase ? InfCreateContext(&context) : INF_UNSUPPORTED;
    if (orphan_status == INF_OK) {
        unsigned char artifact[512];
        FILE *file = fopen("SYS:e2-model.lif", "rb");
        ULONG size = file ? fread(artifact, 1, sizeof(artifact), file) : 0;
        if (file)
            fclose(file);
        struct InfModel *model = NULL;
        struct InfSession *session = NULL;
        double level = 1;
        struct InfTensor tensor = {.data = &level, .capacity = sizeof(level)};
        struct InfRequest request = {.size = sizeof(request), .ticks = 4, .input = &tensor};
        struct InfRequestID id;
        struct InfAsyncStatus status;
        if (InfLoadModel(INF_BACKEND_SNN_CPU, INF_FORMAT_LIF_BINARY64, artifact, size,
                         &model, NULL) != INF_OK ||
            InfGetTensorInfo(model, INF_INPUT, &tensor.info) != INF_OK ||
            InfCreateSession(model, &session, NULL) != INF_OK ||
            InfSubmitA(context, session, INF_ASYNC_ADVANCE, &request, &id) != INF_OK) {
            orphan_status = INF_EXECUTION_FAILED;
        } else {
            LONG read;
            while ((read = InfGetCompletion(context, &status)) == INF_EMPTY)
                Wait(InfCompletionSignal(context));
            if (read != INF_OK || status.status != INF_OK ||
                InfSubmitA(context, session, INF_ASYNC_ADVANCE, &request, &id) != INF_OK)
                orphan_status = INF_EXECUTION_FAILED;
        }
    }
    if (InferenceBase)
        CloseLibrary(InferenceBase);
    Signal(observer, ready);
    Wait(SIGBREAKF_CTRL_C);
    return orphan_status;
}

int main(void)
{
    struct Library *InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    if (!InferenceBase)
        return 20;
    struct InfContext *contexts[4] = {0}, *excess = NULL;
    bool ok = true;
    for (unsigned i = 0; i < 4; ++i)
        ok &= InfCreateContext(&contexts[i]) == INF_OK;
    ok &= InfCreateContext(&excess) == INF_BUSY && !excess;
    RemLibrary(InferenceBase);
    ok &= listed() && (InferenceBase->lib_Flags & LIBF_DELEXP);
    for (unsigned i = 0; i < 4; ++i)
        if (contexts[i])
            ok &= InfCloseContext(contexts[i]) == INF_OK;
    CloseLibrary(InferenceBase);
    ok &= !listed();
    puts(ok ? "E3 CONTEXT NORMAL PASS" : "E3 CONTEXT NORMAL FAIL");

    observer = FindTask(NULL);
    BYTE bit = AllocSignal(-1);
    if (bit < 0)
        return 20;
    ready = 1UL << bit;
    struct Process *process = CreateNewProcTags(
        NP_Entry, (IPTR)abandoning_client, NP_NotifyOnDeath, (IPTR)TRUE,
        NP_Name, (IPTR)"inference-abandon-context", NP_CopyVars, (IPTR)FALSE,
        NP_CloseInput, (IPTR)FALSE, NP_CloseOutput, (IPTR)FALSE, TAG_DONE);
    if (!process)
        return 20;
    ULONG child_id = GetETaskID(&process->pr_Task);
    Wait(ready);
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", INF_E3_VERSION);
    if (InferenceBase) {
        RemLibrary(InferenceBase);
        CloseLibrary(InferenceBase);
    }
    bool orphan_ok = InferenceBase && listed() && orphan_status == INF_OK;
    Signal(&process->pr_Task, SIGBREAKF_CTRL_C);
    ChildWait(child_id);
    ChildFree(child_id);
    for (unsigned i = 0; i < 50 && listed(); ++i)
        Delay(1);
    orphan_ok &= !listed();
    FreeSignal(bit);
    puts(orphan_ok ? "E3 CONTEXT ORPHAN EXPUNGE PASS" : "E3 CONTEXT ORPHAN EXPUNGE FAIL");
    return ok && orphan_ok ? 0 : 20;
}
