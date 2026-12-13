/* Linguistic segmentation of streamed text for speech (TB5 boundary, used by
 * TB4 streaming). Independent of the language model, the synthesizer and the
 * playback policy: it only decides where text can be cut without hurting
 * prosody or intelligibility. Not a stable ABI.
 *
 * Boundaries, in order of preference: a sentence end (. ! ? followed by a
 * space), then a clause mark (, ; :) once the segment is long. A newline or a
 * template marker (<|) ends what may be spoken. Leading blanks are skipped.
 *
 * Parameters are experimental settings, not architectural limits; callers
 * may tune them per profile, and a future adaptive policy may set them from
 * measured producer speeds. */
#ifndef VOICE_SEGMENTER_H
#define VOICE_SEGMENTER_H

#include <stddef.h>

struct VoiceSegmenter {
    /* Parameters. */
    size_t first_min;    /* bytes before the first sentence end may close a segment */
    size_t clause_after; /* bytes before a clause mark may close a segment */
    /* State. */
    size_t consumed;     /* bytes of the text already given out */
    unsigned segments;
    int quiet;           /* nothing more may be spoken */
};

void voice_segmenter_init(struct VoiceSegmenter *segmenter, size_t first_min, size_t clause_after);
/* Offer the text generated so far (length bytes, the same prefix each time,
 * growing). final is 1 when no more text will come. Returns 1 with the next
 * segment in *start and *length, *last set when it is the final one; 0 when
 * no segment is ready yet. Call until it returns 0. */
int voice_segmenter_next(struct VoiceSegmenter *segmenter, const char *text, size_t length,
                         int final, const char **start, size_t *segment, int *last);

#endif
