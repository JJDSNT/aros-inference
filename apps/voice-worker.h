/* Protocol between a dialogue client and C:voice-worker.
 *
 * Application-owned and private to this repository; not a library ABI.
 *
 * The client creates a public event port, starts the worker with that port's
 * name and waits for VOICE_READY, which carries the worker's private control
 * port. Commands are client-owned messages; the worker replies to each one
 * when it has finished with it, setting result. Events come from a fixed pool
 * owned by the worker; the client must reply to every event, and the worker
 * waits for a free event rather than allocating.
 *
 * VOICE_STOP and VOICE_QUIT are sent with Ctrl-C to the worker inside one
 * Forbid(), so the running stage sees the request even while a helper
 * command runs in the worker's process. A stop ends the current turn and
 * drops turns queued before it; a stopped turn never enters the history.
 * Every event carries the session generation, which VOICE_STOP and
 * VOICE_RESET advance: events of an earlier generation belong to work that
 * was stopped or reset.
 */
#ifndef VOICE_WORKER_H
#define VOICE_WORKER_H

#include <exec/ports.h>

enum { VOICE_LINE = 384, VOICE_TEXT = 1024, VOICE_PATH = 96 };

enum VoiceCommandType {
    VOICE_TEXT_TURN = 1, /* text: the user's words */
    VOICE_LISTEN_TURN,   /* replay: PCM file instead of the microphone; stt_model: optional */
    VOICE_RESET,         /* clear the history */
    VOICE_STOP,          /* end the current turn and drop queued turns */
    VOICE_QUIT,          /* stop, release every resource and exit */
    VOICE_HANDSFREE      /* text: "on" or "off". While on and idle, the worker waits for the
                            wake word, takes the turn that follows it and keeps listening for
                            follow-up turns until one hears nothing; then it waits for the
                            wake word again. Commands still arrive and take precedence; a stop
                            ends the current turn, not the mode. Tests: replay, a 16 kHz file
                            for the wake word (once); stt_model, a 16 kHz file for the first
                            turn after it (once). */
};

enum VoiceCommandResult { VOICE_COMMAND_DONE, VOICE_COMMAND_DROPPED };

struct VoiceCommand {
    struct Message message;
    ULONG type;
    LONG result;
    char text[VOICE_LINE];
    char replay[VOICE_PATH];
    char stt_model[VOICE_PATH];
};

enum VoiceEventType {
    VOICE_READY = 1,  /* status: inference status of the model and session; control */
    VOICE_STATE,      /* stage: the stage the turn entered */
    VOICE_REPLY,      /* text: the assistant's reply, before it is spoken */
    VOICE_TURN_DONE,  /* status: a VoiceTurnResult */
    VOICE_STOPPED,    /* generation: the new generation */
    VOICE_RESET_DONE, /* generation: the new generation */
    VOICE_EXIT,       /* status: 0 when every handle was released; stage: 1 when the library
                         was expunged, 0 when another opener defers it */
    VOICE_HEARD,      /* text: the transcript of a listen turn, before generation */
    VOICE_ENVELOPE,   /* text: unsigned bytes, the playback envelope from the start of the
                         audio, sent before the PLAYING state; status: number of bytes; stage:
                         window in ms. Each byte is the mean absolute amplitude of one window,
                         255 = full scale. Sent again with PLAYING when playback restarts after
                         an underrun: the timeline starts over at that audio. */
    VOICE_ENVELOPE_MORE, /* text, status, stage: as VOICE_ENVELOPE, for audio that continues the
                         current timeline without a gap; append it. */
    VOICE_WAKE           /* status: 2 waiting for the wake word, text its phrase (UTF-8, empty when
                            the model does not name it); 1 the wake word was heard; 0 a replay
                            ended without it; -1 hands-free listening is not available */
};

enum VoiceStage {
    VOICE_CAPTURING = 1, VOICE_TRANSCRIBING, VOICE_GENERATING, VOICE_PHONEMIZING,
    VOICE_SYNTHESIZING, VOICE_PLAYING, VOICE_WAITING /* for the wake word */
};

enum VoiceTurnResult {
    VOICE_TURN_REPLIED, VOICE_TURN_NO_UTTERANCE, VOICE_TURN_STT_REJECTED, VOICE_TURN_IGNORED,
    VOICE_TURN_STOPPED, VOICE_TURN_FAILED,
    VOICE_TURN_INTERRUPTED /* full duplex: the person spoke over the reply; the worker continues
                              with what they said, in the same command, before VOICE_TURN_DONE */
};

struct VoiceEvent {
    struct Message message;
    ULONG type;
    ULONG generation;
    LONG status;
    ULONG stage;
    struct MsgPort *control;
    char text[VOICE_TEXT];
};

#endif
