#include <string.h>

#include <devices/ahi.h>
#include <exec/memory.h>
#include <proto/exec.h>

#include "voice-playback.h"

struct VoiceChunk {
    struct VoiceChunk *next;
    size_t samples, windows;
    unsigned char *envelope;
    int16_t pcm[];
};

static void free_chunk(struct VoiceChunk *chunk)
{
    FreeVec(chunk);
}

int voice_playback_open(struct VoicePlayback *playback, ULONG rate, unsigned limit,
                        VoiceChunkStart start, void *context)
{
    memset(playback, 0, sizeof(*playback));
    playback->rate = rate;
    playback->limit = limit;
    playback->start = start;
    playback->context = context;
    playback->port = CreateMsgPort();
    if (!playback->port)
        return 0;
    playback->io[0] = (struct AHIRequest *)CreateIORequest(playback->port, sizeof(struct AHIRequest));
    if (!playback->io[0])
        return 0;
    playback->io[0]->ahir_Version = 4;
    if (OpenDevice((CONST_STRPTR)AHINAME, 0, (struct IORequest *)playback->io[0], 0))
        return 0;
    playback->device_open = 1;
    /* The second request is a copy of the opened one, as AHI expects for
       double buffering. */
    playback->io[1] = AllocVec(sizeof(struct AHIRequest), MEMF_PUBLIC);
    if (!playback->io[1])
        return 0;
    CopyMem(playback->io[0], playback->io[1], sizeof(struct AHIRequest));
    playback->last = 1;
    return 1;
}

ULONG voice_playback_signal(const struct VoicePlayback *playback)
{
    return playback->port ? 1UL << playback->port->mp_SigBit : 0;
}

static void finish(struct VoicePlayback *playback, int slot)
{
    struct IORequest *io = (struct IORequest *)playback->io[slot];
    struct VoiceChunk *chunk = playback->active[slot];
    WaitIO(io);
    if (io->io_Error || playback->io[slot]->ahir_Std.io_Actual != chunk->samples * sizeof(int16_t))
        playback->failed = 1;
    else
        playback->played_bytes += chunk->samples * sizeof(int16_t);
    free_chunk(chunk);
    playback->active[slot] = NULL;
}

/* Hand the next waiting chunk to the free request after the last one. */
static void submit(struct VoicePlayback *playback)
{
    int slot = playback->last ^ 1;
    struct VoiceChunk *chunk = playback->head;
    if (!chunk || playback->active[slot] || playback->failed || playback->held)
        return;
    playback->head = chunk->next;
    if (!playback->head)
        playback->tail = NULL;
    --playback->pending;
    struct AHIRequest *io = playback->io[slot];
    struct AHIRequest *previous = playback->active[slot ^ 1] ? playback->io[slot ^ 1] : NULL;
    io->ahir_Std.io_Message.mn_Node.ln_Pri = 0;
    io->ahir_Std.io_Command = CMD_WRITE;
    io->ahir_Std.io_Data = chunk->pcm;
    io->ahir_Std.io_Length = chunk->samples * sizeof(int16_t);
    io->ahir_Std.io_Offset = 0;
    io->ahir_Std.io_Actual = 0; /* read after an abort */
    io->ahir_Frequency = playback->rate;
    io->ahir_Type = AHIST_M16S;
    io->ahir_Volume = 0x10000;
    io->ahir_Position = 0x8000;
    io->ahir_Link = previous;
    playback->active[slot] = chunk;
    playback->last = slot;
    ++playback->chunks;
    if (!previous && playback->chunks > 1)
        ++playback->underruns;
    if (playback->start)
        playback->start(playback->context, !previous, chunk->envelope, chunk->windows);
    SendIO((struct IORequest *)io);
}

void voice_playback_hold(struct VoicePlayback *playback, int held)
{
    playback->held = held;
    if (!held)
        voice_playback_poll(playback);
}

double voice_playback_waiting(const struct VoicePlayback *playback)
{
    size_t samples = 0;
    for (const struct VoiceChunk *chunk = playback->head; chunk; chunk = chunk->next)
        samples += chunk->samples;
    return playback->rate ? (double)samples / playback->rate : 0;
}

int voice_playback_poll(struct VoicePlayback *playback)
{
    for (int slot = 0; slot < 2; ++slot)
        if (playback->active[slot] && CheckIO((struct IORequest *)playback->io[slot]))
            finish(playback, slot);
    /* Two passes: both requests may be free. */
    submit(playback);
    submit(playback);
    return playback->active[0] || playback->active[1] || playback->head;
}

int voice_playback_queue(struct VoicePlayback *playback, const int16_t *pcm, size_t samples,
                         const unsigned char *envelope, size_t windows)
{
    if (!playback->device_open || playback->failed || !samples)
        return 0;
    if (playback->pending >= playback->limit) {
        voice_playback_poll(playback);
        if (playback->pending >= playback->limit)
            return 0;
    }
    struct VoiceChunk *chunk = AllocVec(sizeof(*chunk) + samples * sizeof(int16_t) + windows,
                                        MEMF_PUBLIC);
    if (!chunk) {
        playback->failed = 1;
        return 0;
    }
    chunk->next = NULL;
    chunk->samples = samples;
    chunk->windows = windows;
    memcpy(chunk->pcm, pcm, samples * sizeof(int16_t));
    chunk->envelope = (unsigned char *)(chunk->pcm + samples);
    memcpy(chunk->envelope, envelope, windows);
    if (playback->tail)
        playback->tail->next = chunk;
    else
        playback->head = chunk;
    playback->tail = chunk;
    ++playback->pending;
    voice_playback_poll(playback);
    return 1;
}

void voice_playback_abort(struct VoicePlayback *playback)
{
    for (int slot = 0; slot < 2; ++slot)
        if (playback->active[slot]) {
            struct IORequest *io = (struct IORequest *)playback->io[slot];
            if (!CheckIO(io))
                AbortIO(io);
            WaitIO(io);
            /* What was heard of an interrupted chunk: AHI reports the bytes
               written before the abort (the request behind it reports 0). */
            ULONG actual = playback->io[slot]->ahir_Std.io_Actual;
            if (actual <= playback->active[slot]->samples * sizeof(int16_t))
                playback->played_bytes += actual;
            free_chunk(playback->active[slot]);
            playback->active[slot] = NULL;
        }
    while (playback->head) {
        struct VoiceChunk *next = playback->head->next;
        free_chunk(playback->head);
        playback->head = next;
    }
    playback->tail = NULL;
    playback->pending = 0;
}

void voice_playback_close(struct VoicePlayback *playback)
{
    voice_playback_abort(playback);
    if (playback->device_open)
        CloseDevice((struct IORequest *)playback->io[0]);
    if (playback->io[1])
        FreeVec(playback->io[1]);
    if (playback->io[0])
        DeleteIORequest((struct IORequest *)playback->io[0]);
    if (playback->port)
        DeleteMsgPort(playback->port);
    memset(playback, 0, sizeof(*playback));
}
