#ifndef INF_LANGUAGE_GENERATION_H
#define INF_LANGUAGE_GENERATION_H

#include <stdbool.h>
#include <stdint.h>

enum { INF_LANGUAGE_PROMPT_BYTES = 4096, INF_PARTIAL_BYTES = 256 };

typedef struct {
    int32_t tokens[256];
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
