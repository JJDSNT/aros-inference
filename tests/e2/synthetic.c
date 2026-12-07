#include "../../src/snn/lif.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    const struct LifSensor sensor[] = {{0, 1, 0.25, 0.125}};
    const struct LifNeuron neurons[] = {{0, 0.5, 0}, {0, 0.5, 0}};
    const uint32_t offsets[] = {0, 1, 2, 3};
    const struct LifEdge edges[] = {
        {0, 0, 2, 0.5}, {1, UINT16_MAX, 2, 0}, {0, UINT16_MAX, -1, 0}
    };
    const struct LifPlastic plastic[] = {{0, 1}};
    const uint16_t pools[] = {0, 1, 2}, pool_size[] = {1, 1, 1};
    struct LifModel model = {1, 1, 2, 1, 3, 1, 3, sensor, neurons, offsets, edges,
                            plastic, pools, pool_size, 0.025, 0.99, 0.5, 4, -0.05, 0.08, 2};
    struct LifSession *a, *b;
    assert(lif_create(&model, 123, &a) == LIF_OK);
    assert(lif_create(&model, 123, &b) == LIF_OK);
    struct LifView v, other;
    double input = 1, normal[] = {0, 0}, uniform = 0;
    assert(lif_set_input(a, &input, 1) == LIF_OK);
    assert(lif_tick(a, normal, &uniform) == LIF_OK);
    lif_view(a, &v);
    assert(v.tick == 1 && v.spikes[0] && !v.spikes[1] && v.efficacy[0] == 0.78125);
    assert(lif_tick(a, normal, &uniform) == LIF_OK);
    lif_view(a, &v);
    assert(v.spikes[1] && v.refractory[0] == 2 && !v.spikes[2]);
    assert(lif_tick(a, normal, &uniform) == LIF_OK);
    lif_view(a, &v);
    assert(!v.spikes[1] && v.refractory[0] == 1 && v.spikes[2]);
    assert(lif_publish_rates(a) == LIF_OK);
    assert(lif_reward(a, 1, 1, 1) == LIF_OK && v.learned[0] == 0.08);
    lif_view(b, &other);
    assert(other.tick == 0 && other.efficacy[0] == 1 && other.learned[0] == 0);
    double learned[] = {v.efficacy[0], v.learned[0]};
    uint8_t blob[32], invalid[32];
    assert(lif_learning_size(a) == sizeof(blob));
    assert(lif_save_learning(a, blob, sizeof(blob)) == LIF_OK);
    assert(memcmp(blob, "LIFL\x01\0\0\0\x01\0\0\0\0\0\0\0", 16) == 0);
    assert(lif_load_learning(b, blob, sizeof(blob) - 1) == LIF_INVALID);
    memcpy(invalid, blob, sizeof(blob));
    invalid[8] = 2;
    assert(lif_load_learning(b, invalid, sizeof(invalid)) == LIF_INVALID);
    memcpy(invalid, blob, sizeof(blob));
    memcpy(invalid + 24, "\0\0\0\0\0\0\xf8\x7f", 8);
    assert(lif_load_learning(b, invalid, sizeof(invalid)) == LIF_INVALID && other.efficacy[0] == 1);
    assert(lif_load_learning(b, blob, sizeof(blob)) == LIF_OK);
    lif_view(b, &other);
    assert(other.tick == 0 && other.efficacy[0] == learned[0] && other.learned[0] == learned[1]);
    lif_reset(a, 123, 1);
    lif_view(a, &v);
    assert(v.tick == 0 && v.efficacy[0] == learned[0] && v.learned[0] == learned[1]);
    lif_reset(a, 123, 0);
    lif_reset(b, 123, 0);
    assert(lif_set_input(a, &input, 1) == LIF_OK && lif_set_input(b, &input, 1) == LIF_OK);
    for (unsigned i = 0; i < LIF_MAX_TICKS; ++i) {
        assert(lif_tick(a, NULL, NULL) == LIF_OK && lif_tick(b, NULL, NULL) == LIF_OK);
        for (unsigned j = 0; j < 2; ++j)
            assert(v.spikes[j + 1] == other.spikes[j + 1] && v.potential[j] == other.potential[j]);
    }
    assert(lif_tick(a, NULL, NULL) == LIF_LIMIT);
    assert(lif_publish_rates(a) == LIF_OK);
    assert(lif_reward(a, -1, 1, 1) == LIF_OK && v.learned[0] == -0.05);
    printf("synthetic OK ticks=%u session_bytes=%zu\n", LIF_MAX_TICKS, lif_session_bytes(a));
    lif_destroy(a);
    lif_destroy(b);

    /* Disable refractory blocking to isolate the inhibitory feedback edge. */
    model.refractory_ticks = 0;
    assert(lif_create(&model, 123, &a) == LIF_OK);
    assert(lif_set_input(a, &input, 1) == LIF_OK);
    assert(lif_tick(a, normal, &uniform) == LIF_OK);
    input = 0;
    assert(lif_set_input(a, &input, 1) == LIF_OK);
    for (unsigned i = 0; i < 3; ++i)
        assert(lif_tick(a, normal, &uniform) == LIF_OK);
    lif_view(a, &v);
    assert(v.tick == 4 && v.potential[0] == -0.5 && !v.spikes[1]);
    printf("signed recurrence OK tick=%llu\n", (unsigned long long)v.tick);
    lif_destroy(a);
    return 0;
}
