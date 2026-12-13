#include "voice-client.h"
#include <exec/memory.h>
#include <exec/execbase.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/inference.h>
#include <stdio.h>
#include <string.h>
struct Library *InferenceBase;
static struct VoiceClient client;
static int await(ULONG type, struct VoiceEvent *copy)
{
    ULONG r; int e; struct VoiceEvent *ev;
    while ((ev = voice_client_next(&client, 0, &r, &e))) {
        memcpy(copy, ev, sizeof(*copy)); voice_client_done(&client, ev);
        if (copy->type == type) return 1;
    }
    return 0;
}
static int lifetime(const char *mode, int turn)
{
    struct VoiceEvent ev;
    if (!voice_client_start(&client, "SYS:dialogue.gguf", mode) || !await(VOICE_READY, &ev)) return 0;
    if (turn && (!voice_client_send(&client, VOICE_TEXT_TURN, "Olá.", NULL, NULL) || !await(VOICE_TURN_DONE, &ev))) return 0;
    int ok = voice_client_send(&client, VOICE_QUIT, NULL, NULL, NULL) && await(VOICE_EXIT, &ev);
    return voice_client_finish(&client) && ok;
}
static int direct(void)
{
    InferenceBase = OpenLibrary((CONST_STRPTR)"inference.library", 0);
    if (!InferenceBase) return 0;
    struct InfModel *m = NULL; struct InfSession *s = NULL;
    LONG st = InfLoadModelFile(INF_BACKEND_LLAMA_CPU, INF_FORMAT_GGUF_V3, (CONST_STRPTR)"SYS:dialogue.gguf", &m);
    if (st == INF_OK) st = InfCreateSession(m, &s, NULL);
    if (s) InfReleaseSession(s);
    if (m) InfReleaseModel(m);
    RemLibrary(InferenceBase); CloseLibrary(InferenceBase);
    return st == INF_OK;
}
static void series(const char *name, const char *mode, int turn)
{
    ULONG prev = AvailMem(MEMF_ANY);
    for (int i = 1; i <= 3; ++i) {
        int ok = mode ? lifetime(mode, turn) : direct();
        ULONG now = AvailMem(MEMF_ANY);
        printf("leak %s run=%d ok=%d delta=%ld\n", name, i, ok, (long)now - (long)prev);
        fflush(stdout);
        prev = now;
    }
}
int main(void)
{
    series("direct-library", NULL, 0);
    series("worker-chatml-idle", "--chatml", 0);



    puts("leak_done");
    return 0;
}
