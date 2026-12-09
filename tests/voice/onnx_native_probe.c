/* Isolated little-endian operator controls using trained ONNX constants. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *read_words(FILE *file, size_t count, size_t bytes)
{
    void *values = malloc(count * bytes);
    if (values && fread(values, bytes, count, file) == count)
        return values;
    free(values);
    return NULL;
}

static int gather(const float *table, unsigned rows, unsigned width, const int64_t *ids,
                  unsigned tokens, float *output, size_t capacity)
{
    if (capacity < (size_t)tokens * width)
        return 0;
    for (unsigned i = 0; i < tokens; ++i)
        if (ids[i] < -(int64_t)rows || ids[i] >= rows)
            return 0;
    for (unsigned i = 0; i < tokens; ++i) {
        size_t row = ids[i] < 0 ? (size_t)(rows + ids[i]) : (size_t)ids[i];
        memcpy(output + (size_t)i * width, table + row * width, width * sizeof(*output));
    }
    return 1;
}

static int probe_gather(FILE *file, unsigned rows, unsigned width, unsigned tokens)
{
    size_t values = (size_t)tokens * width;
    float *table = read_words(file, (size_t)rows * width, sizeof(float));
    int64_t *ids = read_words(file, tokens, sizeof(*ids));
    float *expected = read_words(file, values, sizeof(*expected));
    float *output = calloc(values, sizeof(*output));
    int pass = table && ids && expected && output &&
        !gather(table, rows, width, ids, tokens, output, values - 1) && output[0] == 0 &&
        gather(table, rows, width, ids, tokens, output, values) &&
        !memcmp(output, expected, values * sizeof(*output));
    if (pass) {
        ids[tokens - 1] = rows;
        pass = !gather(table, rows, width, ids, tokens, output, values) &&
               !memcmp(output, expected, values * sizeof(*output));
    }
    free(output);
    free(expected);
    free(ids);
    free(table);
    if (pass)
        printf("gather INT64 tokens=%u actual_values=%zu exact invalid-id and capacity checks passed\n", tokens, values);
    return pass;
}

static int matmul(const uint8_t *input, const int8_t *weights, unsigned frames,
                  unsigned inner, unsigned width, const int32_t *zeros,
                  int32_t *output, size_t capacity)
{
    if (capacity < (size_t)frames * width)
        return 0;
    for (unsigned frame = 0; frame < frames; ++frame)
        for (unsigned col = 0; col < width; ++col) {
            int32_t sum = 0;
            for (unsigned k = 0; k < inner; ++k)
                sum += ((int)input[frame * inner + k] - zeros[0]) *
                       ((int)weights[k * width + col] - zeros[1]);
            output[frame * width + col] = sum;
        }
    return 1;
}

static int probe_matmul(FILE *file, unsigned frames, unsigned inner, unsigned width)
{
    int32_t zeros[2];
    if (fread(zeros, sizeof(*zeros), 2, file) != 2 ||
        zeros[0] < 0 || zeros[0] > 255 || zeros[1] < -128 || zeros[1] > 127)
        return 0;
    size_t values = (size_t)frames * width;
    uint8_t *input = read_words(file, (size_t)frames * inner, 1);
    int8_t *weight = read_words(file, (size_t)inner * width, 1);
    int32_t *expected = read_words(file, values, sizeof(*expected));
    int32_t *output = calloc(values, sizeof(*output));
    int pass = input && weight && expected && output &&
        !matmul(input, weight, frames, inner, width, zeros, output, values - 1) && output[0] == 0 &&
        matmul(input, weight, frames, inner, width, zeros, output, values) &&
        !memcmp(output, expected, values * sizeof(*output));
    free(output);
    free(expected);
    free(weight);
    free(input);
    if (pass)
        printf("matmul U8xI8 -> I32 frames=%u values=%zu exact capacity check passed\n", frames, values);
    return pass;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    int is_gather = strcmp(argv[1], "gather") == 0;
    if (!is_gather && strcmp(argv[1], "matmul") != 0)
        return 2;
    FILE *file = fopen(argv[2], "rb");
    if (!file)
        return 1;
    uint32_t dims[3];
    int pass = fread(dims, sizeof(*dims), 3, file) == 3;
    for (unsigned i = 0; pass && i < 3; ++i)
        pass = dims[i] > 0 && dims[i] <= 512;
    if (pass)
        pass = is_gather ? probe_gather(file, dims[0], dims[1], dims[2])
                         : probe_matmul(file, dims[0], dims[1], dims[2]);
    pass = pass && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return !pass;
}
