/* Speech model sessions for a voice process, with adaptive residency: the
 * seed of the VO3 voice sessions. Each model (JVscribe STT, Piper TTS) has
 * its own slot. A slot stays resident between turns while
 * inference.library admits it; otherwise a turn loads, uses and releases
 * it (transient). The library's admission is the only memory decision;
 * this layer only chooses what to keep, from observed load costs:
 *
 *  - acquire: use the resident session, or load one. When the library
 *    refuses, release idle resident slots with the least benefit per byte
 *    and retry once.
 *  - after use: a slot loaded while backing off is released again.
 *  - idle: one slot whose backoff expired tries to become resident again,
 *    highest benefit first. Each refusal or eviction doubles its backoff,
 *    so loads and releases cannot cycle.
 *
 * Statistics are observed by this layer until the library offers per-Model
 * statistics (ADR 0002). The caller opens inference.library and keeps it
 * open while slots exist. Not a stable ABI. */
#ifndef VOICE_SESSIONS_H
#define VOICE_SESSIONS_H

#include <stddef.h>
#include <stdint.h>

#include <exec/types.h>

struct InfSession;

enum { VOICE_TTS_RATE = 22050 };
enum VoiceKind { VOICE_STT, VOICE_TTS };

struct VoiceSlot {
    enum VoiceKind kind;
    const char *name;           /* for traces: "stt", "tts" */
    char model[128];            /* artifact path, the slot's identity here */
    struct InfSession *session; /* open while resident or in use */
    int resident;               /* kept between turns */
    int in_use;
    /* Observed on the last load: seconds and bytes it took. */
    double load_seconds;
    ULONG load_bytes;
    unsigned refusals;          /* consecutive refusals or evictions */
    double retry_after;         /* monotonic seconds; 0 when not backing off */
    char vocabulary[500][64];   /* STT token table */
};

/* Prepare a slot; loads nothing. tokens is the STT token table, or NULL. */
int voice_slot_init(struct VoiceSlot *slot, enum VoiceKind kind, const char *name,
                    const char *model, const char *tokens);
/* Get a session for one operation. Returns an inference status; on INF_OK
 * slot->session is valid until voice_slot_done. others are the slots that
 * may be released to make room (NULL-terminated). */
LONG voice_slot_acquire(struct VoiceSlot *slot, struct VoiceSlot **others);
void voice_slot_done(struct VoiceSlot *slot);
/* At an idle point: let one slot whose backoff expired become resident
 * again. Returns 1 when a slot was loaded. */
int voice_slots_idle(struct VoiceSlot **slots);
/* Release everything. Returns INF_OK when every release succeeded. */
LONG voice_slot_close(struct VoiceSlot *slot);

/* Transcribe a file of 80-wide FP32 fbank frames into UTF-8 text with an
 * acquired STT slot. Returns 1 with text, 0 when nothing was recognized,
 * -1 on failure. */
int voice_stt_run(struct VoiceSlot *stt, const char *features, char *text, size_t capacity);
/* Render one Piper binding (scales header and int64 IDs from
 * piper-phonemize) with an acquired TTS slot, writing 16-bit PCM at
 * 22050 Hz. Returns the samples written, 0 on failure or when it does not
 * fit. */
size_t voice_tts_render(struct VoiceSlot *tts, const char *binding, int16_t *pcm, size_t capacity);

#endif
