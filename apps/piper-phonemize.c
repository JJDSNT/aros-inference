// SPDX-License-Identifier: GPL-3.0-or-later
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <espeak-ng/speak_lib.h>
#include <utf8proc.h>

enum { MAX_TEXT = 16384, MAX_SYMBOLS = 512, MAX_IDS = 8, MAX_TOKENS = 256 };

struct symbol {
    uint32_t codepoint, count, ids[MAX_IDS];
};

static struct symbol symbols[MAX_SYMBOLS];
static char text[MAX_TEXT + 1], voice[32];
static unsigned symbol_count, token_count, unknown;
static int64_t tokens[MAX_TOKENS];

static const struct symbol *lookup(uint32_t codepoint)
{
    for (unsigned i = 0; i < symbol_count; ++i)
        if (symbols[i].codepoint == codepoint)
            return &symbols[i];
    return NULL;
}

static int load_map(FILE *map)
{
    if (fscanf(map, "FPM1 %31s %u", voice, &symbol_count) != 2 ||
        !symbol_count || symbol_count > MAX_SYMBOLS)
        return 0;
    for (unsigned i = 0; i < symbol_count; ++i) {
        struct symbol *symbol = &symbols[i];
        unsigned codepoint, count;
        if (fscanf(map, "%u %u", &codepoint, &count) != 2 ||
            codepoint > 0x10ffff || !count || count > MAX_IDS ||
            (i && codepoint <= symbols[i - 1].codepoint))
            return 0;
        symbol->codepoint = codepoint;
        symbol->count = count;
        for (unsigned j = 0; j < count; ++j) {
            unsigned id;
            if (fscanf(map, "%u", &id) != 1 || id > INT32_MAX)
                return 0;
            symbol->ids[j] = id;
        }
    }
    return lookup(94) && lookup(95) && lookup(36);
}

static int load_text(FILE *input)
{
    size_t size = fread(text, 1, MAX_TEXT, input);
    if (fgetc(input) != EOF || ferror(input))
        return 0;
    for (size_t offset = 0; offset < size;) {
        utf8proc_int32_t codepoint;
        utf8proc_ssize_t width = utf8proc_iterate((const uint8_t *)text + offset,
                                                  size - offset, &codepoint);
        if (width <= 0 || !codepoint)
            return 0;
        offset += width;
    }
    text[size] = 0;
    return size > 0;
}

static int append_ids(const struct symbol *symbol)
{
    if (symbol->count > MAX_TOKENS - token_count)
        return 0;
    for (unsigned i = 0; i < symbol->count; ++i)
        tokens[token_count++] = symbol->ids[i];
    return 1;
}

static int append_codepoint(uint32_t codepoint)
{
    const struct symbol *symbol = lookup(codepoint);
    if (!symbol) {
        ++unknown;
        return 1;
    }
    return append_ids(symbol) && append_ids(lookup(95));
}

static int append_ipa(const char *ipa)
{
    size_t length = strlen(ipa);
    char *filtered = malloc(length + 1);
    if (!filtered)
        return 0;
    char *end = filtered;
    for (const char *p = ipa; *p;) {
        const char *close = *p == 40 ? strchr(p + 1, 41) : NULL;
        if (close && close != p + 1)
            p = close + 1;
        else
            *end++ = *p++;
    }
    *end = 0;
    uint8_t *nfd = utf8proc_NFD((const uint8_t *)filtered);
    free(filtered);
    if (!nfd)
        return 0;
    int ok = 1;
    for (uint8_t *p = nfd; *p && ok;) {
        utf8proc_int32_t codepoint;
        utf8proc_ssize_t width = utf8proc_iterate(p, -1, &codepoint);
        ok = width > 0 && append_codepoint(codepoint);
        if (width > 0)
            p += width;
    }
    free(nfd);
    return ok;
}

static int write_binding(const char *stem, unsigned sentence)
{
    char path[256];
    int length = snprintf(path, sizeof(path), "%s-%u.in", stem, sentence);
    if (length < 0 || length >= (int)sizeof(path) || !append_ids(lookup(36)))
        return 0;
    FILE *file = fopen(path, "wb");
    if (!file)
        return 0;
    const float scales[] = {0, 1, 0};
    int ok = fwrite(scales, sizeof(scales), 1, file) == 1 &&
             fwrite(tokens, sizeof(tokens[0]), token_count, file) == token_count;
    ok = fclose(file) == 0 && ok;
    if (!ok)
        remove(path);
    else
        printf("binding=%s tokens=%u\n", path, token_count);
    return ok;
}

/* eSpeak clause flags from the pinned revision. Match Piper 1.3.0. */
static unsigned punctuation(int terminator)
{
    switch (terminator) {
    case 0x80028: return 46; /* period */
    case 0x82028: return 63; /* question */
    case 0x8302d: return 33; /* exclamation */
    case 0x41014: return 44; /* comma */
    case 0x4001e: return 58; /* colon */
    case 0x4101e: return 59; /* semicolon */
    default: return 0;
    }
}

static int phonemize(const char *stem)
{
    unsigned sentences = 0;
    const void *cursor = text;
    const struct symbol *bos = lookup(94), *pad = lookup(95);
    unsigned prefix = bos->count + pad->count;
    if (!append_ids(bos) || !append_ids(pad))
        return 0;
    while (cursor) {
        int terminator = 0;
        const char *ipa = espeak_TextToPhonemesWithTerminator(
            &cursor, espeakCHARS_UTF8, espeakPHONEMES_IPA, &terminator);
        terminator &= 0xfffff;
        unsigned mark = punctuation(terminator);
        if (!ipa || !append_ipa(ipa) || (mark && !append_codepoint(mark)) ||
            ((mark == 44 || mark == 58 || mark == 59) && !append_codepoint(32)))
            return 0;
        if ((terminator & 0x80000) && token_count > prefix) {
            if (!write_binding(stem, ++sentences))
                return 0;
            token_count = prefix;
        }
    }
    if (token_count > prefix && !write_binding(stem, ++sentences))
        return 0;
    if (!sentences)
        return 0;
    char path[256];
    int length = snprintf(path, sizeof(path), "%s.count", stem);
    if (length < 0 || length >= (int)sizeof(path))
        return 0;
    FILE *manifest = fopen(path, "w");
    if (!manifest)
        return 0;
    int ok = fprintf(manifest, "%u\n", sentences) > 0;
    if (fclose(manifest) || !ok) {
        remove(path);
        return 0;
    }
    printf("sentences=%u unknown_codepoints=%u\n", sentences, unknown);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "Usage: piper-phonemize espeak-data map UTF8-file output-stem\n");
        return 20;
    }
    char manifest[256];
    int length = snprintf(manifest, sizeof(manifest), "%s.count", argv[4]);
    if (length < 0 || length >= (int)sizeof(manifest))
        return 20;
    /* Invalidate an older job before writing any numbered bindings. */
    FILE *stale = fopen(manifest, "r");
    if (stale) {
        fclose(stale);
        if (remove(manifest))
            return 20;
    }
    FILE *map = fopen(argv[2], "r"), *input = fopen(argv[3], "rb");
    int ready = map && input && load_map(map) && load_text(input);
    if (map)
        fclose(map);
    if (input)
        fclose(input);
    if (!ready) {
        fprintf(stderr, "Invalid phoneme map or UTF-8 text (limit: %d bytes)\n", MAX_TEXT);
        return 20;
    }
    if (espeak_Initialize(AUDIO_OUTPUT_SYNCHRONOUS, 0, argv[1], 0) <= 0) {
        fprintf(stderr, "Cannot initialize eSpeak NG data\n");
        return 20;
    }
    int ok = espeak_SetVoiceByName(voice) == EE_OK && phonemize(argv[4]);
    espeak_Terminate();
    if (!ok)
        fprintf(stderr, "Cannot produce bindings (limit: %d IDs per sentence)\n", MAX_TOKENS);
    return ok ? 0 : 20;
}
