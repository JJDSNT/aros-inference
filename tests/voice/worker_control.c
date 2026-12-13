/* Voice worker control qualification.
 *
 * Usage: worker-control UTTERANCE.pcm, with the model at SYS:dialogue.gguf
 *
 * Starts C:voice-worker in spoken mode and stops a turn in each stage:
 * live capture, transcription, generation, phonemization, synthesis and
 * playback. Each stop must end the turn as stopped, advance the generation
 * and leave nothing queued. An idle stop must not leak into the next turn.
 * The text turn after the stops must equal the same turn on a restarted
 * worker, so stops leave the session, cache and history consistent. Quit
 * must release every resource. Devices opened by the first worker, such as
 * ahi.device, stay resident, and a load and expunge of inference.library
 * itself does not return all memory on hosted AROS. So this client holds a
 * library reference across worker lifetimes, the third lifetime must return
 * to the memory left by the second, and the library must expunge when this
 * client lets it go.
 */
#include "voice-client.h"

#include <dos/dos.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define CHECK(expr) do { if (!(expr)) { printf("WORKER CONTROL FAIL line %d\n", __LINE__); fflush(stdout); return 20; } } while (0)

static struct VoiceClient client;
static ULONG generation;
static const char text[] = "Meu nome é Helena e moro em Recife. Cumprimente-me pelo nome.";

static double seconds(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec + now.tv_nsec * 1e-9;
}

/* Next event; the copy keeps the fields after the event goes back. */
static int next(struct VoiceEvent *copy)
{
    ULONG received;
    int exited;
    struct VoiceEvent *event = voice_client_next(&client, 0, &received, &exited);
    if (!event)
        return 0;
    memcpy(copy, event, sizeof(*copy));
    voice_client_done(&client, event);
    return 1;
}

static int await(ULONG type, struct VoiceEvent *event)
{
    while (next(event))
        if (event->type == type)
            return 1;
    return 0;
}

static int start(void)
{
    struct VoiceEvent event;
    if (!voice_client_start(&client, "SYS:dialogue.gguf", "--speak") || !await(VOICE_READY, &event))
        return 0;
    generation = event.generation;
    return event.status == 0;
}

/* While this client holds the library, the worker's expunge is deferred. */
static int quit(ULONG expunged)
{
    struct VoiceEvent event;
    int ok = voice_client_send(&client, VOICE_QUIT, NULL, NULL, NULL) && await(VOICE_EXIT, &event) &&
             event.status == 0 && event.stage == expunged;
    return voice_client_finish(&client) && ok;
}

/* Run a text turn and return its reply. */
static int reply_turn(char *reply, size_t size)
{
    struct VoiceEvent event;
    *reply = 0;
    if (!voice_client_send(&client, VOICE_TEXT_TURN, text, NULL, NULL))
        return 0;
    while (next(&event)) {
        if (event.type == VOICE_REPLY)
            snprintf(reply, size, "%s", event.text);
        if (event.type == VOICE_TURN_DONE)
            return event.status == VOICE_TURN_REPLIED && event.generation == generation && *reply;
    }
    return 0;
}

/* Start a turn, stop it when it enters the stage, and check the outcome. */
static int stop_in(ULONG stage, ULONG type, const char *replay, LONG settle)
{
    struct VoiceEvent event;
    if (!voice_client_send(&client, type, type == VOICE_TEXT_TURN ? text : NULL, replay, NULL))
        return 0;
    while (next(&event)) {
        if (event.generation != generation)
            return 0;
        if (event.type == VOICE_TURN_DONE)
            return 0; /* finished before reaching the stage */
        if (event.type == VOICE_STATE && event.stage == stage)
            break;
    }
    if (event.type != VOICE_STATE)
        return 0;
    if (settle)
        Delay(settle);
    double requested = seconds();
    if (!voice_client_send(&client, VOICE_STOP, NULL, NULL, NULL))
        return 0;
    int done = 0;
    while (next(&event)) {
        if (event.type == VOICE_TURN_DONE) {
            if (event.status != VOICE_TURN_STOPPED || event.generation != generation)
                return 0;
            done = 1;
        } else if (event.type == VOICE_STOPPED) {
            if (!done || event.generation != generation + 1)
                return 0;
            generation = event.generation;
            printf("worker_stop stage=%lu latency_seconds=%.6f generation=%lu free=%lu\n",
                   (unsigned long)stage, seconds() - requested, (unsigned long)generation,
                   (unsigned long)AvailMem(MEMF_ANY));
            fflush(stdout);
            return 1;
        } else if (event.generation != generation ||
                   (event.type != VOICE_STATE && event.type != VOICE_REPLY)) {
            return 0;
        }
    }
    return 0;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const ULONG before = AvailMem(MEMF_ANY);
    struct Library *held = OpenLibrary((CONST_STRPTR)"inference.library", 0);
    CHECK(held);
    CHECK(start());
    puts("worker_ready=pass");
    fflush(stdout);

    /* Capture waits for speech, so let it arm before stopping it. */
    CHECK(stop_in(VOICE_CAPTURING, VOICE_LISTEN_TURN, NULL, 50));
    CHECK(stop_in(VOICE_TRANSCRIBING, VOICE_LISTEN_TURN, argv[1], 0));
    CHECK(stop_in(VOICE_GENERATING, VOICE_TEXT_TURN, NULL, 0));
    CHECK(stop_in(VOICE_PHONEMIZING, VOICE_TEXT_TURN, NULL, 0));
    CHECK(stop_in(VOICE_SYNTHESIZING, VOICE_TEXT_TURN, NULL, 0));
    CHECK(stop_in(VOICE_PLAYING, VOICE_TEXT_TURN, NULL, 25));
    puts("worker_stage_stops=pass");

    struct VoiceEvent event;
    CHECK(voice_client_send(&client, VOICE_STOP, NULL, NULL, NULL));
    CHECK(await(VOICE_STOPPED, &event) && event.generation == generation + 1);
    generation = event.generation;
    puts("worker_idle_stop=pass");
    fflush(stdout);

    char after_stops[VOICE_TEXT], restarted[VOICE_TEXT];
    CHECK(reply_turn(after_stops, sizeof(after_stops)));
    CHECK(voice_client_send(&client, VOICE_RESET, NULL, NULL, NULL));
    CHECK(await(VOICE_RESET_DONE, &event) && event.generation == generation + 1);
    puts("worker_reset=pass");
    fflush(stdout);
    CHECK(quit(0));
    const ULONG released = AvailMem(MEMF_ANY);
    printf("worker_released free_before=%lu free_after=%lu\n", (unsigned long)before,
           (unsigned long)released);
    fflush(stdout);

    /* Restart twice: each lifetime must reproduce the reply, and the last
     * must return to the memory left by the one before. */
    ULONG previous = released;
    for (int lifetime = 2; lifetime <= 3; ++lifetime) {
        CHECK(start());
        CHECK(reply_turn(restarted, sizeof(restarted)));
        printf("worker_reply_after_stops=%s\nworker_reply_restarted=%s\n", after_stops, restarted);
        CHECK(!strcmp(after_stops, restarted));
        CHECK(quit(0));
        const ULONG now = AvailMem(MEMF_ANY);
        printf("worker_restart lifetime=%d free_after=%lu delta=%ld\n", lifetime, (unsigned long)now,
               (long)now - (long)previous);
        fflush(stdout);
        if (lifetime == 3)
            CHECK(now + 1024 * 1024 >= previous);
        previous = now;
    }
    puts("worker_restart=pass");
    RemLibrary(held);
    CloseLibrary(held);
    Forbid();
    const int expunged = FindName(&SysBase->LibList, (CONST_STRPTR)"inference.library") == NULL;
    Permit();
    printf("worker_library_expunged=%d free=%lu\n", expunged, (unsigned long)AvailMem(MEMF_ANY));
    CHECK(expunged);
    puts("WORKER CONTROL PASS");
    return 0;
}
