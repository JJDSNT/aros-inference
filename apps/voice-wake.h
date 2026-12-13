/* Wake-word detection over 16 kHz capture blocks (W2/W3 scope, used by the
 * hands-free conversation). The model is a fixed-graph KWS run through
 * inference.library; its frontend works at 44.1 kHz over one second, so
 * blocks are upsampled (the frontend uses 20-8000 Hz, which 16 kHz keeps).
 * A wake is declared when the wake score reaches the threshold in
 * consecutive windows, evaluated every 100 ms. The phrase is a property of
 * the model: another model changes it without code changes. Not a stable
 * ABI. */
#ifndef VOICE_WAKE_H
#define VOICE_WAKE_H

#include <stddef.h>
#include <stdint.h>

struct Library;
struct VoiceWake;

/* Load the model and its descriptor: the same path with .json in place of
 * .ifg (format aros-wake-1, written by tests/voice/wake_metadata.py). The
 * descriptor names the phrase, the feature contract, the wake output and
 * the decision policy; a model for another frontend is refused. Without a
 * descriptor: wake output 1, threshold 0.8, two windows, no phrase. ENV
 * VoiceWakeThreshold and VoiceWakeWindows override the policy. NULL on
 * failure. */
struct VoiceWake *voice_wake_open(struct Library *inference, const char *model);
/* The phrase from the descriptor (UTF-8), or "" when unknown. */
const char *voice_wake_phrase(const struct VoiceWake *wake);
/* Forget the audio heard so far (after a gap, a turn or a reset). */
void voice_wake_reset(struct VoiceWake *wake);
/* Feed 16 kHz samples; first is the position of samples[0] in a stream
 * whose discontinuities reset the window. Returns 1 when the phrase was
 * detected, 0 otherwise, -1 on failure. */
int voice_wake_feed(struct VoiceWake *wake, const int16_t *samples, size_t count, uint64_t first);
/* Highest wake score since the last reset, for traces. */
float voice_wake_peak(const struct VoiceWake *wake);
void voice_wake_close(struct VoiceWake *wake);

#endif
