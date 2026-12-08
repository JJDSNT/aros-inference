/* Private C engine. This header is not part of the native SDK. */
#ifndef INFERENCE_LIF_H
#define INFERENCE_LIF_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum LifStatus { LIF_OK, LIF_INVALID, LIF_NO_MEMORY, LIF_LIMIT };

#define LIF_MAX_TICKS 400u
#define LIF_FIXED_TICK_SECONDS 0.001

struct LifSensor {
    uint16_t channel;
    double probability_at_full_input;
    double depression;
    double recovery_per_tick;
};

struct LifNeuron {
    double leak;
    double adaptation_decay;
    double adaptation_increment;
};

struct LifEdge {
    uint16_t target;
    uint16_t plastic_slot; /* UINT16_MAX for a fixed edge. */
    double base;
    double modulation;
};

struct LifPlastic {
    uint16_t channel;
    double sign;
};

/* Immutable validated descriptor, borrowed by sessions through their lifetime. */
struct LifModel {
    uint64_t identity;
    uint16_t sensors, neurons, channels, pools, plastic_slots;
    uint32_t edge_count;
    const struct LifSensor *sensor;
    const struct LifNeuron *neuron;
    const uint32_t *offset;
    const struct LifEdge *edge;
    const struct LifPlastic *plastic;
    const uint16_t *pool;
    const uint16_t *pool_size;
    double noise_sigma, trace_decay, read_tau, eligibility_tau;
    double learned_min, learned_max;
    uint16_t refractory_ticks;
};

struct LifSession;

struct LifView {
    const uint8_t *spikes;
    const uint16_t *refractory;
    const double *potential, *adaptation, *efficacy, *trace;
    const double *rates, *eligibility, *learned;
    uint64_t tick;
};

enum LifStatus lif_create(const struct LifModel *, uint64_t seed, struct LifSession **);
void lif_destroy(struct LifSession *);
size_t lif_session_bytes(const struct LifSession *);
enum LifStatus lif_set_input(struct LifSession *, const double *levels, size_t count);
/* Supply both draw arrays with model-defined lengths, or neither for session RNG. */
enum LifStatus lif_tick(struct LifSession *, const double *normal, const double *uniform);
enum LifStatus lif_publish_rates(struct LifSession *);
enum LifStatus lif_reward(struct LifSession *, double reward, double seconds, double rate);
void lif_reset(struct LifSession *, uint64_t seed, int keep_learning);
void lif_view(const struct LifSession *, struct LifView *);
/* Experimental internal learned-state blob, distinct from a session checkpoint. */
size_t lif_learning_size(const struct LifSession *);
enum LifStatus lif_save_learning(const struct LifSession *, uint8_t *bytes, size_t size);
enum LifStatus lif_load_learning(struct LifSession *, const uint8_t *bytes, size_t size);

#ifdef __cplusplus
}
#endif

#endif
