#include <string.h>

#include "voice-segmenter.h"

void voice_segmenter_init(struct VoiceSegmenter *segmenter, size_t first_min, size_t clause_after)
{
    memset(segmenter, 0, sizeof(*segmenter));
    segmenter->first_min = first_min;
    segmenter->clause_after = clause_after;
}

int voice_segmenter_next(struct VoiceSegmenter *segmenter, const char *text, size_t length,
                         int final, const char **start, size_t *segment, int *last)
{
    /* Leading blank lines are not the reply's first line. */
    while (segmenter->consumed < length && strchr(" \t\r\n", text[segmenter->consumed]))
        ++segmenter->consumed;
    if (segmenter->quiet || segmenter->consumed >= length)
        return 0;
    const char *base = text + segmenter->consumed;
    size_t available = length - segmenter->consumed, end = 0;
    int stop = 0;
    for (size_t i = 0; i < available && !end && !stop; ++i) {
        char c = base[i];
        if (c == '\n' || c == '\r' || (c == '<' && i + 1 < available && base[i + 1] == '|')) {
            /* Only the first line is the reply, and markers are never spoken. */
            end = i;
            stop = 1;
        } else if (i + 1 < available && base[i + 1] == ' ') {
            size_t size = i + 1;
            int sentence = c == '.' || c == '!' || c == '?';
            int clause = c == ',' || c == ';' || c == ':';
            if ((sentence && (segmenter->segments || size >= segmenter->first_min)) ||
                (clause && size >= segmenter->clause_after))
                end = size;
        }
    }
    if (stop)
        segmenter->quiet = 1;
    if (!end) {
        if (stop || !final)
            return 0;
        end = available;
    }
    *start = base;
    *segment = end;
    *last = segmenter->quiet || (final && end == available);
    segmenter->consumed += end;
    ++segmenter->segments;
    return 1;
}
