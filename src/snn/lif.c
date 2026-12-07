#include "lif.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(double) == 8 && FLT_RADIX == 2 &&
               DBL_MANT_DIG == 53 && DBL_MAX_EXP == 1024,
               "The reference engine requires binary64");

struct LifSession {
    const struct LifModel *model;
    double *potential, *adaptation, *efficacy, *trace, *drive, *rates, *counts;
    double *input, *eligibility, *learned;
    uint16_t *refractory;
    uint8_t *spikes;
    uint64_t tick, rng;
    unsigned pending;
    size_t doubles, bytes;
};

static int unit(double value)
{
    return value >= 0 && value <= 1;
}

static int positive(double value)
{
    return isfinite(value) && value > 0;
}

static int valid_model(const struct LifModel *m)
{
    if (!m || !m->identity || !m->sensors || !m->neurons || !m->channels ||
        !m->pools || !m->sensor || !m->neuron || !m->offset || !m->pool ||
        !m->pool_size || (m->edge_count && !m->edge) ||
        (m->plastic_slots && !m->plastic) ||
        !unit(m->noise_sigma) || !unit(m->trace_decay) ||
        !positive(m->read_tau) || !positive(m->eligibility_tau) ||
        !isfinite(m->learned_min) || !isfinite(m->learned_max) ||
        m->learned_min < -1 || m->learned_min > 0 ||
        m->learned_max > 1 || m->learned_max < 0)
        return 0;

    size_t all = (size_t)m->sensors + m->neurons;
    if (m->offset[0] || m->offset[all] != m->edge_count)
        return 0;
    for (unsigned i = 0; i < m->sensors; ++i) {
        const struct LifSensor *s = &m->sensor[i];
        if (s->channel >= m->channels || !unit(s->probability_at_full_input) ||
            !unit(s->depression) || !unit(s->recovery_per_tick))
            return 0;
    }
    for (unsigned i = 0; i < m->neurons; ++i) {
        const struct LifNeuron *n = &m->neuron[i];
        if (!unit(n->leak) || !unit(n->adaptation_decay) ||
            !unit(n->adaptation_increment))
            return 0;
    }
    for (unsigned i = 0; i < m->plastic_slots; ++i)
        if (m->plastic[i].channel >= m->channels ||
            !(m->plastic[i].sign >= -1 && m->plastic[i].sign <= 1))
            return 0;
    for (size_t i = 0; i < all; ++i) {
        if (m->pool[i] >= m->pools || m->offset[i] > m->offset[i + 1] ||
            m->offset[i + 1] > m->edge_count)
            return 0;
        for (uint32_t j = m->offset[i]; j < m->offset[i + 1]; ++j) {
            const struct LifEdge *e = &m->edge[j];
            if (e->target >= m->neurons || (j > m->offset[i] && e[-1].target >= e->target) ||
                !(e->base >= -256 && e->base <= 256) ||
                !(e->modulation >= -256 && e->modulation <= 256) ||
                (e->plastic_slot != UINT16_MAX && e->plastic_slot >= m->plastic_slots))
                return 0;
        }
    }
    for (unsigned i = 0; i < m->pools; ++i)
        if (!m->pool_size[i])
            return 0;
    return 1;
}

enum LifStatus lif_create(const struct LifModel *m, uint64_t seed, struct LifSession **out)
{
    if (!out)
        return LIF_INVALID;
    *out = NULL;
    if (!valid_model(m))
        return LIF_INVALID;
    struct LifSession *s = calloc(1, sizeof(*s));
    if (!s)
        return LIF_NO_MEMORY;
    s->model = m;
    size_t all = (size_t)m->sensors + m->neurons;
    s->doubles = 3u * m->neurons + m->sensors + all +
                 2u * m->pools + 2u * m->channels + m->plastic_slots;
    s->potential = calloc(s->doubles, sizeof(double));
    s->refractory = calloc(m->neurons, sizeof(*s->refractory));
    s->spikes = calloc(all, sizeof(*s->spikes));
    if (!s->potential || !s->refractory || !s->spikes) {
        lif_destroy(s);
        return LIF_NO_MEMORY;
    }
    s->adaptation = s->potential + m->neurons;
    s->drive = s->adaptation + m->neurons;
    s->efficacy = s->drive + m->neurons;
    s->trace = s->efficacy + m->sensors;
    s->rates = s->trace + all;
    s->counts = s->rates + m->pools;
    s->input = s->counts + m->pools;
    s->eligibility = s->input + m->channels;
    s->learned = s->eligibility + m->channels;
    for (size_t i = 0; i < all; ++i)
        ++s->counts[m->pool[i]];
    for (unsigned i = 0; i < m->pools; ++i) {
        if (s->counts[i] != m->pool_size[i]) {
            lif_destroy(s);
            return LIF_INVALID;
        }
    }
    s->bytes = sizeof(*s) + s->doubles * sizeof(double) +
               m->neurons * sizeof(*s->refractory) + all * sizeof(*s->spikes);
    lif_reset(s, seed, 0);
    *out = s;
    return LIF_OK;
}

void lif_destroy(struct LifSession *s)
{
    if (s) {
        free(s->potential);
        free(s->refractory);
        free(s->spikes);
        free(s);
    }
}

size_t lif_session_bytes(const struct LifSession *s)
{
    return s->bytes;
}

enum LifStatus lif_set_input(struct LifSession *s, const double *levels, size_t count)
{
    if (!levels || count != s->model->channels)
        return LIF_INVALID;
    for (size_t i = 0; i < count; ++i)
        if (!unit(levels[i]))
            return LIF_INVALID;
    memcpy(s->input, levels, count * sizeof(double));
    return LIF_OK;
}

static double uniform_draw(struct LifSession *s)
{
    /* SplitMix64. All arithmetic is unsigned and defined modulo 2^64. */
    uint64_t z = (s->rng += UINT64_C(0x9e3779b97f4a7c15));
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return (double)((z ^ (z >> 31)) >> 11) * 0x1p-53;
}

static double normal_draw(struct LifSession *s)
{
    double radius = sqrt(-2 * log(1 - uniform_draw(s)));
    return radius * cos(6.2831853071795864769 * uniform_draw(s));
}

static void propagate(struct LifSession *s, size_t all)
{
    const struct LifModel *m = s->model;
    memset(s->drive, 0, m->neurons * sizeof(double));
    for (size_t i = 0; i < all; ++i) {
        if (!s->spikes[i])
            continue;
        double gain = i < m->sensors ? s->efficacy[i] : 1;
        for (uint32_t j = m->offset[i]; j < m->offset[i + 1]; ++j) {
            const struct LifEdge *edge = &m->edge[j];
            double weight = edge->base;
            if (edge->plastic_slot != UINT16_MAX)
                weight += s->learned[edge->plastic_slot] * edge->modulation;
            s->drive[edge->target] += gain * weight;
        }
    }
}

enum LifStatus lif_tick(struct LifSession *s, const double *normal, const double *uniform)
{
    const struct LifModel *m = s->model;
    if ((normal == NULL) != (uniform == NULL))
        return LIF_INVALID;
    if (s->pending == LIF_MAX_TICKS || s->tick == UINT64_MAX)
        return LIF_LIMIT;
    if (normal) {
        for (unsigned i = 0; i < m->neurons; ++i)
            if (!(normal[i] >= -32 && normal[i] <= 32))
                return LIF_INVALID;
        for (unsigned i = 0; i < m->sensors; ++i)
            if (!(uniform[i] >= 0 && uniform[i] < 1))
                return LIF_INVALID;
    }
    size_t all = (size_t)m->sensors + m->neurons;
    propagate(s, all);
    for (unsigned i = 0; i < m->neurons; ++i) {
        const struct LifNeuron *neuron = &m->neuron[i];
        double noise = normal ? normal[i] : normal_draw(s);
        double v = s->potential[i] * neuron->leak + s->drive[i] + m->noise_sigma * noise;
        if (s->refractory[i]) {
            --s->refractory[i];
            v = 0;
        }
        if (v < -0.5)
            v = -0.5;
        int fired = v >= 1 + s->adaptation[i];
        s->spikes[m->sensors + i] = (uint8_t)fired;
        s->potential[i] = fired ? 0 : v;
        s->adaptation[i] *= neuron->adaptation_decay;
        if (fired) {
            s->refractory[i] = m->refractory_ticks;
            s->adaptation[i] += neuron->adaptation_increment;
        }
    }
    for (unsigned i = 0; i < m->sensors; ++i) {
        const struct LifSensor *sensor = &m->sensor[i];
        double draw = uniform ? uniform[i] : uniform_draw(s);
        int fired = draw < sensor->probability_at_full_input * s->input[sensor->channel];
        s->spikes[i] = (uint8_t)fired;
        if (fired)
            s->efficacy[i] *= 1 - sensor->depression;
        s->efficacy[i] += (1 - s->efficacy[i]) * sensor->recovery_per_tick;
    }
    for (size_t i = 0; i < all; ++i) {
        s->trace[i] = s->spikes[i] ? 1 : s->trace[i] * m->trace_decay;
        s->counts[m->pool[i]] += s->spikes[i];
    }
    ++s->pending;
    ++s->tick;
    return LIF_OK;
}

enum LifStatus lif_publish_rates(struct LifSession *s)
{
    if (!s->pending)
        return LIF_INVALID;
    const struct LifModel *m = s->model;
    double seconds = s->pending * LIF_FIXED_TICK_SECONDS;
    double alpha = 1 - exp(-seconds / m->read_tau);
    for (unsigned i = 0; i < m->pools; ++i) {
        double rate = s->counts[i] / (seconds * m->pool_size[i]);
        s->rates[i] += alpha * (rate - s->rates[i]);
        s->counts[i] = 0;
    }
    s->pending = 0;
    return LIF_OK;
}

enum LifStatus lif_reward(struct LifSession *s, double reward, double seconds, double rate)
{
    if (!(reward >= -1 && reward <= 1) || !unit(rate) || !unit(seconds))
        return LIF_INVALID;
    const struct LifModel *m = s->model;
    double alpha = 1 - exp(-seconds / m->eligibility_tau);
    for (unsigned i = 0; i < m->channels; ++i)
        s->eligibility[i] += alpha * (s->input[i] - s->eligibility[i]);
    for (unsigned i = 0; i < m->plastic_slots; ++i) {
        const struct LifPlastic *slot = &m->plastic[i];
        double delta = rate * reward * seconds * s->eligibility[slot->channel] * slot->sign;
        double value = s->learned[i] + delta;
        s->learned[i] = value < m->learned_min ? m->learned_min :
                         value > m->learned_max ? m->learned_max : value;
    }
    return LIF_OK;
}

void lif_reset(struct LifSession *s, uint64_t seed, int keep_learning)
{
    const struct LifModel *m = s->model;
    memset(s->potential, 0, (size_t)(s->efficacy - s->potential) * sizeof(double));
    memset(s->trace, 0, (size_t)(s->learned - s->trace) * sizeof(double));
    memset(s->refractory, 0, m->neurons * sizeof(*s->refractory));
    memset(s->spikes, 0, (size_t)m->sensors + m->neurons);
    if (!keep_learning) {
        memset(s->learned, 0, m->plastic_slots * sizeof(double));
        for (unsigned i = 0; i < m->sensors; ++i)
            s->efficacy[i] = 1;
    }
    s->rng = seed;
    s->pending = 0;
    s->tick = 0;
}

void lif_view(const struct LifSession *s, struct LifView *view)
{
    *view = (struct LifView){s->spikes, s->refractory, s->potential, s->adaptation,
                            s->efficacy, s->trace, s->rates, s->eligibility, s->learned, s->tick};
}

static const uint8_t learning_format[8] = {'L', 'I', 'F', 'L', 1, 0, 0, 0};

static void write_u64(uint8_t *output, uint64_t value)
{
    for (unsigned i = 0; i < 8; ++i)
        output[i] = (uint8_t)(value >> (i * 8));
}

static uint64_t read_u64(const uint8_t *input)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i)
        value |= (uint64_t)input[i] << (i * 8);
    return value;
}

static void write_f64(uint8_t *output, double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    write_u64(output, bits);
}

static double read_f64(const uint8_t *input)
{
    double value;
    uint64_t bits = read_u64(input);
    memcpy(&value, &bits, sizeof(value));
    return value;
}

size_t lif_learning_size(const struct LifSession *s)
{
    return 16 + 8 * ((size_t)s->model->sensors + s->model->plastic_slots);
}

enum LifStatus lif_save_learning(const struct LifSession *s, uint8_t *bytes, size_t size)
{
    const struct LifModel *m = s->model;
    if (!bytes || size != lif_learning_size(s))
        return LIF_INVALID;
    memcpy(bytes, learning_format, sizeof(learning_format));
    write_u64(bytes + 8, m->identity);
    bytes += 16;
    for (unsigned i = 0; i < m->sensors; ++i, bytes += 8)
        write_f64(bytes, s->efficacy[i]);
    for (unsigned i = 0; i < m->plastic_slots; ++i, bytes += 8)
        write_f64(bytes, s->learned[i]);
    return LIF_OK;
}

enum LifStatus lif_load_learning(struct LifSession *s, const uint8_t *bytes, size_t size)
{
    const struct LifModel *m = s->model;
    if (!bytes || size != lif_learning_size(s) ||
        memcmp(bytes, learning_format, sizeof(learning_format)) ||
        read_u64(bytes + 8) != m->identity)
        return LIF_INVALID;
    const uint8_t *efficacy = bytes + 16;
    const uint8_t *learned = efficacy + 8u * m->sensors;
    for (unsigned i = 0; i < m->sensors; ++i)
        if (!unit(read_f64(efficacy + 8u * i)))
            return LIF_INVALID;
    for (unsigned i = 0; i < m->plastic_slots; ++i) {
        double value = read_f64(learned + 8u * i);
        if (!(value >= m->learned_min && value <= m->learned_max))
            return LIF_INVALID;
    }
    for (unsigned i = 0; i < m->sensors; ++i)
        s->efficacy[i] = read_f64(efficacy + 8u * i);
    for (unsigned i = 0; i < m->plastic_slots; ++i)
        s->learned[i] = read_f64(learned + 8u * i);
    return LIF_OK;
}
