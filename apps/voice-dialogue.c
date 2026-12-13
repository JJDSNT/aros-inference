/* Shell dialogue client. The voice worker owns the model, the history and
 * the helpers; this client maps Shell input and Ctrl-C to its commands.
 * The worker shares this client's output, and both write only while the
 * other waits, so the log keeps one order. */
#include "voice-client.h"

#include <dos/dos.h>
#include <exec/memory.h>
#include <libraries/inference.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct VoiceClient client;
static int stop_sent;

static ULONG last_stage;

/* Wait for an event of the given type, forwarding Ctrl-C as a stop. Returns
 * its status, or -1 if the worker exited without it. */
static LONG wait_for(ULONG type)
{
    for (;;) {
        ULONG received;
        int exited;
        struct VoiceEvent *event = voice_client_next(&client, SIGBREAKF_CTRL_C, &received, &exited);
        if (!event) {
            if (exited)
                return -1;
            if (!stop_sent)
                stop_sent = voice_client_send(&client, VOICE_STOP, NULL, NULL, NULL);
            continue;
        }
        ULONG kind = event->type;
        LONG status = event->status;
        last_stage = event->stage;
        voice_client_done(&client, event);
        if (kind == type)
            return status;
    }
}

static LONG run_turn(ULONG type, const char *text, const char *replay, const char *stt_model)
{
    if (!voice_client_send(&client, type, text, replay, stt_model))
        return VOICE_TURN_FAILED;
    return wait_for(VOICE_TURN_DONE);
}

int main(int argc, char **argv)
{
    int live = (argc == 3 || argc == 4) && !strcmp(argv[2], "--listen");
    unsigned limit = 0;
    if (argc == 4 && live) {
        char *end;
        unsigned long parsed = strtoul(argv[3], &end, 10);
        if (!*argv[3] || *end || !parsed || parsed > 1000)
            return 20;
        limit = parsed;
    }
    int spoken = live || (argc == 3 && !strcmp(argv[2], "--speak"));
    int chatml = spoken || (argc == 3 && !strcmp(argv[2], "--chatml"));
    if (argc != 2 && !chatml) {
        fputs("Usage: voice-dialogue model.gguf [--chatml|--speak|--listen [turns]]\n", stderr);
        return 20;
    }
    if (spoken)
        printf("dialogue_task=%lu\n", (unsigned long)GetETaskID(FindTask(NULL)));
    fflush(stdout);
    if (!voice_client_start(&client, argv[1], spoken ? "--speak" : chatml ? "--chatml" : "")) {
        fputs("Cannot start C:voice-worker\n", stderr);
        return 20;
    }
    int passed = wait_for(VOICE_READY) == INF_OK;
    char line[VOICE_LINE];
    while (passed && !stop_sent) {
        LONG result;
        if (live) {
            result = run_turn(VOICE_LISTEN_TURN, NULL, NULL, NULL);
        } else {
            if (!fgets(line, sizeof(line), stdin))
                break;
            char *end = strchr(line, '\n');
            if (!end && !feof(stdin)) {
                int character;
                while ((character = getchar()) != EOF && character != '\n')
                    ;
                puts("input=too_long");
                fflush(stdout);
                continue;
            }
            line[strcspn(line, "\r\n")] = 0;
            if (!strcmp(line, "/quit"))
                break;
            if (!strcmp(line, "/reset")) {
                passed = voice_client_send(&client, VOICE_RESET, NULL, NULL, NULL) &&
                         wait_for(VOICE_RESET_DONE) >= 0;
                continue;
            }
            /* /handsfree WAKE FIRST: hands-free with a replayed wake word and
               first turn; the follow-up turns listen live. Ends after the
               first turn's report. */
            if (spoken && !strncmp(line, "/handsfree ", 11)) {
                char wake[VOICE_PATH], first[VOICE_PATH];
                if (sscanf(line + 11, "%95s %95s", wake, first) != 2 ||
                    !voice_client_send(&client, VOICE_HANDSFREE, "on", wake, first)) {
                    passed = 0;
                    continue;
                }
                LONG woke;
                while ((woke = wait_for(VOICE_WAKE)) == 2)
                    ; /* armed; the phrase is in the worker's trace */
                printf("handsfree_wake=%ld\n", (long)woke);
                fflush(stdout);
                result = woke == 1 ? wait_for(VOICE_TURN_DONE) : VOICE_TURN_NO_UTTERANCE;
                printf("handsfree_turn=%ld\n", (long)result);
                fflush(stdout);
                if (!voice_client_send(&client, VOICE_HANDSFREE, "off", "", ""))
                    passed = 0;
                if (woke < 0)
                    passed = 0;
                continue;
            }
            if (spoken && !strcmp(line, "/listen"))
                result = run_turn(VOICE_LISTEN_TURN, NULL, NULL, NULL);
            else if (spoken && !strcmp(line, "/replay-silence"))
                result = run_turn(VOICE_LISTEN_TURN, NULL, "SYS:silence.pcm", NULL);
            else if (spoken && !strcmp(line, "/replay-stt-fail"))
                result = run_turn(VOICE_LISTEN_TURN, NULL, "SYS:stt-fail.pcm", "SYS:missing.ort");
            else
                result = run_turn(VOICE_TEXT_TURN, line, NULL, NULL);
        }
        if (result == VOICE_TURN_FAILED || result < 0)
            passed = 0;
        if (result == VOICE_TURN_REPLIED && limit && !--limit) {
            puts("spoken_turn_limit=complete");
            fflush(stdout);
            break;
        }
    }
    if (ferror(stdin))
        passed = 0;
    /* A stop ends the client: Ctrl-C in the Shell means stop the program. */
    if (stop_sent && wait_for(VOICE_STOPPED) < 0)
        passed = 0;
    LONG exit_status = -1;
    if (voice_client_send(&client, VOICE_QUIT, NULL, NULL, NULL))
        exit_status = wait_for(VOICE_EXIT);
    /* This client holds no library reference, so the worker must expunge it. */
    if (exit_status == 0 && last_stage != 1)
        exit_status = 20;
    int finished = voice_client_finish(&client);
    if (passed && finished && exit_status == 0)
        printf("dialogue_closed=pass guest_free_released=%lu\n", (unsigned long)AvailMem(MEMF_ANY));
    return passed && finished && exit_status == 0 ? 0 : 20;
}
