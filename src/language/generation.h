#ifndef INF_LANGUAGE_GENERATION_H
#define INF_LANGUAGE_GENERATION_H

#include <stdbool.h>
#include <stdint.h>

/* Positions in a Session's context: the prompt plus the generated tokens.
   512 keeps a few conversation turns with replies of up to 64 tokens. */
enum { INF_LANGUAGE_PROMPT_BYTES = 4096, INF_PARTIAL_BYTES = 256, INF_LANGUAGE_CONTEXT = 512 };

typedef struct {
    int32_t tokens[INF_LANGUAGE_CONTEXT];
    unsigned input_count;
    unsigned input_done;
    unsigned generated;
    unsigned max_tokens;
    bool initialized;
    bool parse_special;
} InfLanguageRun;

typedef struct {
    int32_t token;
    unsigned length;
    char data[INF_PARTIAL_BYTES];
    bool produced;
} InfLanguagePiece;

#endif
