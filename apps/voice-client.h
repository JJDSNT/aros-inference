/* Client side of the voice worker protocol, shared by the Shell client, the
 * qualification client and later GUI clients. */
#ifndef VOICE_CLIENT_H
#define VOICE_CLIENT_H

#include "voice-worker.h"
#include <exec/tasks.h>

struct VoiceClient {
    struct MsgPort *events;  /* public, named; the worker finds it by name */
    struct MsgPort *replies; /* command replies */
    struct MsgPort *control; /* the worker's, from VOICE_READY */
    struct Task *worker;
    ULONG worker_id;
    unsigned outstanding;    /* commands not yet returned by the worker */
    char name[48];
};

/* Start C:voice-worker beside the calling program with the given mode
 * ("", "--chatml" or "--speak"). VOICE_READY arrives as the first event.
 * Returns 0 on failure, with nothing left to release. */
int voice_client_start(struct VoiceClient *client, const char *model, const char *mode);

/* Send a command. Stop and quit also signal Ctrl-C to the worker, inside the
 * same Forbid() as the message. Turn commands need VOICE_READY first. */
int voice_client_send(struct VoiceClient *client, ULONG type, const char *text,
                      const char *replay, const char *stt_model);

/* Wait for the next event or for any of the extra signals. Returns the event,
 * which the caller must pass to voice_client_done, or NULL with the received
 * signals in *received. A NULL return with *exited set means the worker is
 * gone without VOICE_EXIT. */
struct VoiceEvent *voice_client_next(struct VoiceClient *client, ULONG extra, ULONG *received,
                                     int *exited);
void voice_client_done(struct VoiceClient *client, struct VoiceEvent *event);

/* After VOICE_EXIT, or after the worker died, wait until the worker process
 * is gone and release the ports. Returns 1 when every command came back. */
int voice_client_finish(struct VoiceClient *client);

#endif
