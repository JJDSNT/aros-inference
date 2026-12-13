/* Protocol between an owner and C:voice-audio, the persistent audio process.
 *
 * Application-owned and private to this repository; not a library ABI.
 *
 * voice-audio owns the audio devices for a session: continuous 16 kHz mono
 * capture, the playback queue, the reference of what was played and, in
 * full-duplex mode, the echo canceller and the barge-in detector. It never
 * calls inference.library and runs above the compute tasks, so its timing
 * does not depend on generation or synthesis. Consumers that need models
 * (the wake word) receive cleaned capture blocks and run them themselves.
 *
 * The owner creates a public event port, starts voice-audio with the port's
 * name and waits for VOICE_AUDIO_READY, which carries the private control
 * port. Commands are owner-owned messages replied when voice-audio has
 * finished with them (PCM is copied before the reply). Events come from a
 * fixed pool; the owner replies to every event. voice-audio waits for a free
 * event rather than allocating; capture blocks it cannot deliver are dropped
 * and the next block carries the gap.
 */
#ifndef VOICE_AUDIO_H
#define VOICE_AUDIO_H

#include <exec/ports.h>
#include <stddef.h>
#include <stdint.h>

enum { VOICE_AUDIO_RATE = 16000, VOICE_AUDIO_FRAME = 320, VOICE_AUDIO_PATH = 96,
       VOICE_AUDIO_ENVELOPE = 1024 };

enum VoiceAudioCommandType {
    VOICE_AUDIO_LISTEN = 1, /* capture one utterance into path (16 kHz PCM) and path.endpoint;
                               value: seconds to wait for speech (0: 12); replay: optional
                               16 kHz PCM file instead of the microphone; flags: see below */
    VOICE_AUDIO_WATCH,      /* deliver cleaned capture blocks as VOICE_AUDIO_BLOCK events until
                               VOICE_AUDIO_CANCEL; replay: optional file, then
                               VOICE_AUDIO_REPLAY_END */
    VOICE_AUDIO_CANCEL,     /* end a listen or watch */
    VOICE_AUDIO_QUEUE,      /* pcm/samples at playback_rate, envelope/windows: copied and queued;
                               result 1 when queued, 0 when the queue is full */
    VOICE_AUDIO_HOLD,       /* value 1: queued chunks wait; 0: play them */
    VOICE_AUDIO_ABORT,      /* stop playback now and drop the queue; always answered by DRAINED */
    VOICE_AUDIO_MODE,       /* value: VOICE_AUDIO_HALF or VOICE_AUDIO_FULL */
    VOICE_AUDIO_QUIT,       /* release the devices and exit */
    VOICE_AUDIO_REPLY_DONE  /* the reply a THROUGH listen was armed for is complete (generated
                               and queued, possibly with no audio): from here, once nothing
                               plays, the listen's wait for speech counts */
};

enum VoiceAudioMode { VOICE_AUDIO_HALF, VOICE_AUDIO_FULL };

/* Listen flags. THROUGH (full duplex): the listen runs across playback.
 * While audio plays, speech counts only when it passes the barge-in test
 * (VoiceBargeBlocks consecutive speech blocks above VoiceBargeLevel, after
 * the echo engine); then voice-audio aborts playback itself, sends
 * BARGE_IN and DRAINED, and the listen continues with that speech as its
 * onset. The wait for speech counts only while nothing plays, so a listen
 * armed when a reply starts also serves as the follow-up turn. */
enum { VOICE_AUDIO_THROUGH = 1 };

struct VoiceAudioCommand {
    struct Message message;
    ULONG type;
    LONG result;
    LONG value;
    char path[VOICE_AUDIO_PATH];
    char replay[VOICE_AUDIO_PATH];
    const int16_t *pcm;
    size_t samples;
    ULONG playback_rate;
    const unsigned char *envelope;
    size_t windows;
    ULONG flags;
};

enum VoiceAudioEventType {
    VOICE_AUDIO_READY = 1,   /* status: 0 when capture and playback opened; control */
    VOICE_AUDIO_CHUNK,       /* a queued chunk started: status 1 starts a timeline (first chunk
                                or after an underrun), 0 continues it; envelope/windows */
    VOICE_AUDIO_DRAINED,     /* playback idle with nothing queued: played_bytes, chunks,
                                underruns, status 1 when aborted */
    VOICE_AUDIO_ONSET,       /* listen: speech started */
    VOICE_AUDIO_UTTERANCE,   /* listen: written; samples; speech_end on the monotonic clock */
    VOICE_AUDIO_SILENCE,     /* listen: no speech within the time allowed; status 1 when cancelled */
    VOICE_AUDIO_BLOCK,       /* watch: one block; first_sample, generation, block */
    VOICE_AUDIO_REPLAY_END,  /* watch or listen from a replay file: the file ended */
    VOICE_AUDIO_BARGE_IN,    /* full duplex: the person spoke over playback, which was aborted;
                                played_bytes: audio heard of the current timeline, including the
                                part of the chunk that was playing; DRAINED follows */
    VOICE_AUDIO_FAILED,      /* status: what failed */
    VOICE_AUDIO_EXIT         /* status: 0 when every device was released */
};

struct VoiceAudioEvent {
    struct Message message;
    ULONG type;
    LONG status;
    struct MsgPort *control;
    double speech_end;
    size_t samples, windows, played_bytes;
    unsigned chunks, underruns;
    uint64_t first_sample;
    uint32_t generation;
    int16_t block[VOICE_AUDIO_FRAME];
    unsigned char envelope[VOICE_AUDIO_ENVELOPE];
};

#endif
