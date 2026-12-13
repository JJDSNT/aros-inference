/* Owner side of the voice-audio protocol (voice-audio.h). Not a stable ABI. */
#ifndef VOICE_AUDIO_CLIENT_H
#define VOICE_AUDIO_CLIENT_H

#include <exec/types.h>

#include "voice-audio.h"

struct VoiceAudioClient {
    char name[48];
    struct MsgPort *events, *replies, *control;
    int running;
};

/* Start program (e.g. "C:voice-audio") and wait for its READY. Returns 1 when
 * capture and playback are open. */
int voice_audio_start(struct VoiceAudioClient *client, const char *program);
/* Send a command and wait for its reply; returns the command's result.
 * Events keep arriving on the event port meanwhile. */
LONG voice_audio_command(struct VoiceAudioClient *client, struct VoiceAudioCommand *command);
/* Signal of the event port, for Wait. */
ULONG voice_audio_signal(const struct VoiceAudioClient *client);
/* The next event or NULL; reply with voice_audio_done when finished. */
struct VoiceAudioEvent *voice_audio_next(struct VoiceAudioClient *client);
void voice_audio_done(struct VoiceAudioClient *client, struct VoiceAudioEvent *event);
/* Quit the process, replying to every event until it exits. handle sees
 * each event first (may be NULL). */
void voice_audio_stop(struct VoiceAudioClient *client,
                      void (*handle)(struct VoiceAudioEvent *event));

#endif
