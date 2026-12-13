/* Bounded chunk playback through AHI (TB4). The caller queues 16-bit mono
 * PCM chunks in order; two AHI requests alternate, each linked to the other
 * while it plays, so consecutive chunks play without a gap. A chunk that
 * starts after the previous one has finished is an underrun: it starts a new
 * timeline, and the start callback says so. Abort stops the active writes and
 * drops queued chunks. Not a stable ABI. */
#ifndef VOICE_PLAYBACK_H
#define VOICE_PLAYBACK_H

#include <stddef.h>
#include <stdint.h>

#include <exec/types.h>

struct MsgPort;
struct AHIRequest;
struct VoiceChunk;

/* Called when a chunk is handed to AHI. restart is 1 for the first chunk and
 * after an underrun, 0 when the chunk follows the previous one without a gap.
 * envelope and windows are what the caller attached to the chunk. */
typedef void (*VoiceChunkStart)(void *context, int restart, const unsigned char *envelope,
                                size_t windows);

struct VoicePlayback {
    struct MsgPort *port;
    struct AHIRequest *io[2];
    struct VoiceChunk *active[2];
    int device_open, last, failed, held;
    struct VoiceChunk *head, *tail;
    unsigned pending, limit;
    ULONG rate;
    size_t played_bytes;
    unsigned chunks, underruns;
    VoiceChunkStart start;
    void *context;
};

/* Open AHI for 16-bit mono at rate; at most limit chunks wait beyond the two
 * in AHI. Returns 1 on success. */
int voice_playback_open(struct VoicePlayback *playback, ULONG rate, unsigned limit,
                        VoiceChunkStart start, void *context);
/* Copy and queue a chunk with its envelope. Returns 1 when queued, 0 when
 * the queue is full (poll and retry) or on failure (failed is set). */
int voice_playback_queue(struct VoicePlayback *playback, const int16_t *pcm, size_t samples,
                         const unsigned char *envelope, size_t windows);
/* While held, queued chunks wait and nothing starts: the caller builds a lead
 * before the first audio so later chunks arrive before the earlier ones
 * end. Releasing starts the queue. */
void voice_playback_hold(struct VoicePlayback *playback, int held);
/* Seconds of audio queued and not yet handed to AHI. */
double voice_playback_waiting(const struct VoicePlayback *playback);
/* Signal mask of the AHI reply port, to include in Wait. */
ULONG voice_playback_signal(const struct VoicePlayback *playback);
/* Collect finished writes and start waiting chunks. Returns 1 while anything
 * is playing or waiting. */
int voice_playback_poll(struct VoicePlayback *playback);
/* Stop the active writes and drop the waiting chunks. */
void voice_playback_abort(struct VoicePlayback *playback);
/* Abort anything left and close AHI. */
void voice_playback_close(struct VoicePlayback *playback);

#endif
