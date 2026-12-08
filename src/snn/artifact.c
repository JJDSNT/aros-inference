#include "artifact.h"
#include <stdlib.h>
#include <string.h>

static uint32_t number(const uint8_t **p)
{
    const uint8_t *b = *p;
    *p += 4;
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 |
           (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

static double real(const uint8_t **p)
{
    uint64_t lo = number(p);
    uint64_t bits = lo | ((uint64_t)number(p) << 32);
    double value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void lif_free_model(struct LifModel *m)
{
    if (m) {
        free((void *)m->sensor);
        free((void *)m->neuron);
        free((void *)m->offset);
        free((void *)m->edge);
        free((void *)m->plastic);
        free((void *)m->pool);
        free((void *)m->pool_size);
        free(m);
    }
}

enum LifStatus lif_parse_model(const uint8_t *bytes, size_t size, struct LifModel **out)
{
    static const uint8_t magic[] = {'L','I','F','M',1,0,0,0};
    const size_t header = 84;
    *out = NULL;
    if (size < header || memcmp(bytes, magic, sizeof(magic)))
        return LIF_INVALID;
    const uint8_t *p = bytes + sizeof(magic);
    uint32_t sensors = number(&p), neurons = number(&p), channels = number(&p);
    uint32_t pools = number(&p), slots = number(&p), edges = number(&p), ref = number(&p);
    unsigned all = sensors + neurons;
    if (!sensors || !neurons || sensors > 512 || neurons > 512 ||
        !channels || channels > sensors || !pools || pools > all ||
        slots > 4096 || edges > 65536 || ref > UINT16_MAX ||
        size != header + sensors * 28u + neurons * 24u + (all + 1) * 4u +
                edges * 24u + slots * 12u + (all + pools) * 4u)
        return LIF_INVALID;
    struct LifModel *m = calloc(1, sizeof(*m));
    if (!m)
        return LIF_NO_MEMORY;
    struct LifSensor *sensor = calloc(sensors, sizeof(*sensor));
    struct LifNeuron *neuron = calloc(neurons, sizeof(*neuron));
    uint32_t *offset = calloc(all + 1, sizeof(*offset));
    struct LifEdge *edge = edges ? calloc(edges, sizeof(*edge)) : NULL;
    struct LifPlastic *plastic = slots ? calloc(slots, sizeof(*plastic)) : NULL;
    uint16_t *pool = calloc(all, sizeof(*pool));
    uint16_t *pool_size = calloc(pools, sizeof(*pool_size));
    *m = (struct LifModel){
        .sensors = sensors, .neurons = neurons, .channels = channels, .pools = pools,
        .plastic_slots = slots, .edge_count = edges, .refractory_ticks = ref,
        .sensor = sensor, .neuron = neuron, .offset = offset, .edge = edge,
        .plastic = plastic, .pool = pool, .pool_size = pool_size
    };
    if (!sensor || !neuron || !offset || (edges && !edge) || (slots && !plastic) ||
        !pool || !pool_size) {
        lif_free_model(m);
        return LIF_NO_MEMORY;
    }

    uint64_t identity = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < size; ++i)
        identity = (identity ^ bytes[i]) * UINT64_C(1099511628211);
    m->identity = identity;
    m->noise_sigma = real(&p);
    m->trace_decay = real(&p);
    m->read_tau = real(&p);
    m->eligibility_tau = real(&p);
    m->learned_min = real(&p);
    m->learned_max = real(&p);

#define READ_U16(dest) do { uint32_t v = number(&p); \
    if (v > UINT16_MAX) { lif_free_model(m); return LIF_INVALID; } \
    (dest) = (uint16_t)v; } while (0)

    for (unsigned i = 0; i < sensors; ++i) {
        READ_U16(sensor[i].channel);
        sensor[i].probability_at_full_input = real(&p);
        sensor[i].depression = real(&p);
        sensor[i].recovery_per_tick = real(&p);
    }
    for (unsigned i = 0; i < neurons; ++i) {
        neuron[i].leak = real(&p);
        neuron[i].adaptation_decay = real(&p);
        neuron[i].adaptation_increment = real(&p);
    }
    for (unsigned i = 0; i <= all; ++i)
        offset[i] = number(&p);
    for (unsigned i = 0; i < edges; ++i) {
        READ_U16(edge[i].target);
        READ_U16(edge[i].plastic_slot);
        edge[i].base = real(&p);
        edge[i].modulation = real(&p);
    }
    for (unsigned i = 0; i < slots; ++i) {
        READ_U16(plastic[i].channel);
        plastic[i].sign = real(&p);
    }
    for (unsigned i = 0; i < all; ++i)
        READ_U16(pool[i]);
    for (unsigned i = 0; i < pools; ++i)
        READ_U16(pool_size[i]);
#undef READ_U16
    struct LifSession *check = NULL;
    enum LifStatus status = lif_create(m, 0, &check);
    if (status != LIF_OK) {
        lif_free_model(m);
        return status;
    }
    lif_destroy(check);
    *out = m;
    return LIF_OK;
}
