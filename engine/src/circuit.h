// Circuit JSON (docs/CIRCUIT-FORMAT.md) parsed and validated into plain structs. No NEST dependency.
//
// Creation / connection order used by the engine (a PyNEST re-implementation must follow it to get identical
// node IDs and RNG streams): (1) populations in file order (NEST node ids 1..N, neuron i = node id i+1),
// (2) one device per input in file order, (3) one spike_recorder; then connect(): projections in file order,
// inputs in file order (weight = input.weight, delay = input.delay or resolution_ms), recorder (weight 1,
// delay = resolution_ms). With stdp_dopamine_synapse projections: after the recorder, one volume_transmitter per distinct
// dopamine_source (order of first use), then a poisson_generator and a parrot_neuron (the DA level chain); see docs/CIRCUIT-FORMAT.md.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "nlohmann/json.hpp"
#include "spike/engine.h"

namespace spike
{

struct PopSpec
{
  std::string id, model, role;
  int32_t n = 0;
  int32_t first = 0;  // circuit-level index of the population's first neuron
  nlohmann::json params = nlohmann::json::object();
  bool locked = false;  // 0.6 (Atlas): "locked": true
  int group = -1;       // 0.6 (Atlas): index into CircuitSpec::groups, -1 if none
};

struct ProjSpec
{
  std::string pre, post;
  int pre_pop = -1, post_pop = -1;
  bool has_edges = false;
  bool locked = false;               // 0.6 (Atlas): "locked": true (edges only)
  int group = -1;                    // 0.6 (Atlas): group of the presynaptic population whose sign and scale were applied to the weights, -1 if none
  nlohmann::json rule = nlohmann::json::object();     // rule + rule parameters
  nlohmann::json synapse = nlohmann::json::object();  // syn_spec
  std::vector< std::array< double, 2 > > edge_wd;     // weight, delay per edge
  std::vector< std::pair< int32_t, int32_t > > edges; // pre_idx, post_idx within the populations
  // Synapse-model handling resolved by the parser (docs/CIRCUIT-FORMAT.md "Synapse models"):
  int spread = 0;                    // weight spread on a rule projection (applied after the connect, engine.cpp): 0 none, 1 weight_sd, 2 weight_cv
  double spread_amount = 0.0;
  bool gap = false;                  // gap_junction: instantaneous, symmetric (rule: make_symmetric; edges: mirrored by the engine)
  bool dopamine = false;             // stdp_dopamine_synapse: needs a volume_transmitter fed by `dopamine_source`
  int dopamine_pop = -1;             // population index of "dopamine_source"
  nlohmann::json common = nlohmann::json::object();  // stdp_dopamine common properties (A_plus, Wmax, ...): set on a model copy, not per connection
};

struct InputSpec
{
  std::string name, kind;
  std::vector< int32_t > targets;  // circuit-level neuron indices (sorted, unique)
  double weight = 1.0, value = 0.0;
  double delay = -1.0;             // < 0: use resolution
  // v0.5 (add-only): kind "spike_generator" (spike_times, absolute model time in ms, on the resolution grid, > 0) and
  // "sinusoidal_poisson" (value = rate in Hz, amplitude in Hz, freq_hz in Hz, phase in degrees, as NEST).
  std::vector< double > spike_times;
  double amplitude = 0.0, freq_hz = 0.0, phase = 0.0;
  // 0.6 (add-only, "Theory" wing): kind "rate_drive" (value = drive, written to the targets' `mu` (rate neurons) or `mean` (siegert_neuron) as weight * value) and
  // "tuned_poisson" (value = stimulus angle in degrees; target k of N has preferred angle period_deg * k / N and fires Poisson at
  // rate_base + (rate_max - rate_base) * exp(kappa * (cos(2 pi (angle - pref) / period_deg) - 1)) Hz).
  double rate_max = 50.0, rate_base = 0.0, kappa = 2.0, period_deg = 360.0;
  // Populations (P1, add-only): kind "evidence_poisson" (targets = stream A, targets_b = stream B; value = signed coherence c in [-1, 1]; A fires at base_hz (1 + c), B at base_hz (1 - c))
  // and "sync_poisson" (one train per target, each at base_hz; value = pairwise synchrony in [0, 1], a multiple interaction process; jitter_ms spreads the copies of a shared event).
  std::vector< int32_t > targets_b;
  double base_hz = 0.0, jitter_ms = 0.0;
};

struct OutputSpec
{
  std::string name, kind;                // kind: "rate" | "modulator" | "population_vector" (v0.5: neurons are in ring order, file order of the selectors) | "rate_value" (0.6: mean `rate` of rate neurons) | "lfp_proxy" (Populations P1: band-passed population rate with phase)
  std::vector< int32_t > neurons;
  std::string modulator;                 // kind "modulator": "NE" | "ACh" | "DA"
  double gain = 0.05, tau_ms = 1000.0;   // kind "modulator": concentration added per spike (a.u.), decay time constant (ms)
  double band_lo_hz = 30.0, band_hi_hz = 80.0;  // kind "lfp_proxy": the band that is passed
};

/// One row of the modulation table: modulator concentration -> a parameter of every neuron of one population.
///   value = value + gain * conc          (additive; "gain")
///   value = value * (1 + scale_per_unit * conc)   (multiplicative; "scale_per_unit")
/// starting from the parameter's value after the population's `params` are applied; clamped to [min, max] if given.
struct ModulationSpec
{
  std::string modulator, pop, param;
  int pop_index = -1;
  int proj_index = -1;                   // v0.5: >= 0 targets parameter `param` of every connection of projection `proj_index` (instead of a population)
  bool scale = false;                    // true: scale_per_unit, false: gain
  double amount = 0.0;
  bool has_min = false, has_max = false;
  double vmin = 0.0, vmax = 0.0;
};

/// Seeded random initial V_m range of a model (docs/CIRCUIT-FORMAT.md "Initial membrane potential"): the table entry for the model if it has one
/// (sa_node_pacemaker: [-74, -45] mV, the cell's diastolic-to-take-off range, so clones start at different phases), else [e_l, v_th].
/// Returns false when there is no range (no table entry and v_th <= e_l).
bool vm_init_range( const std::string& model, double e_l, double v_th, double& lo, double& hi );

/// Spread weight of the edge with index `edge` (projection `proj`): w + sd*z (kind 1) or w*(1+cv*z) (kind 2), sign kept, |w'| >= 1e-3 |w|.
double spread_weight( double w, int kind, double amount, unsigned long long seed, size_t proj, size_t edge );

/// Weight ceilings (add-only): |weight| of a synapse onto a conductance-based cell ("_cond_" in the model name) is limited to kMaxConductanceNs (nS), onto a
/// current-based cell ("_psc_" / "_curr_") to kMaxCurrentPa (pA). Larger values make the GSL integrator diverge and NEST abort (docs/CIRCUIT-FORMAT.md).
constexpr double kMaxConductanceNs = 500.0;
constexpr double kMaxCurrentPa = 10000.0;
/// NESTML cells (models/nestml: butera_burster, stg_cell, sa_node_pacemaker, icc_slow_wave): their adaptive integrator can stall on huge inputs, so synaptic weights are capped
/// at kMaxNestmlWeightNs (nS; the references use up to 400, a test circuit 1000) and constant currents at kMaxNestmlDcPa (pA; references up to 1500); the step guard of the generated cell catches the rest. True for those model names.
constexpr double kMaxNestmlWeightNs = 2000.0;
constexpr double kMaxNestmlDcPa = 2000.0;       // I_e of a NESTML cell
constexpr double kMaxNestmlInputPa = 1000.0;    // a dc input's effective current (weight x value) onto a NESTML cell
bool is_nestml_model( const std::string& model );

/// Parse-time budgets (add-only): a circuit that exceeds one is refused with a plain message rather than hanging or exhausting memory.
constexpr long kMaxNeurons = 20000;           // total over all populations
constexpr double kMaxConnections = 2.0e6;     // estimated total number of synapses
constexpr double kMaxDelayMs = 1000.0;
constexpr double kMaxRateHz = 1.0e5;          // poisson / sinusoidal / tuned rates
constexpr double kMaxSyncRateHz = 1000.0;     // sync_poisson: per-train rate (its mother process runs at rate / synchrony)
constexpr double kMaxJitterMs = 100.0;
constexpr double kMaxLfpBandHz = 400.0;       // lfp_proxy: the population rate is binned at 1 ms (Nyquist 500 Hz)        // sync_poisson: spread of the copies of a shared event
constexpr double kMaxDcPa = 1.0e5;            // constant current (inputs, I_e)
constexpr double kMaxGapNs = 100.0;           // gap-junction conductance
constexpr int kMaxJsonDepth = 32;
constexpr unsigned long long kMaxSeed = 4294967295ULL;  // NEST's RNG seed range is [1, 2^32 - 1]

/// The limit for synapses onto `neuron_model` and its unit ("nS" / "pA"); 0 (unit null) when the model has no limit.
double weight_limit( const std::string& neuron_model, const char** unit = nullptr );

/// 0.6: NEST rate-based models (lin_rate_ipn, tanh_rate_ipn, sigmoid_rate_gg_1998_ipn, threshold_lin_rate_ipn, gauss_rate_ipn, the _opn forms, rate_transformer_node, siegert_neuron):
/// they do not spike, take rate_connection_* (siegert: diffusion_connection) and are driven by `mu` / `mean`, not by currents or spikes.
bool is_rate_model( const std::string& model );

/// Modulator names the engine knows (Engine::set_modulator).
bool is_modulator_name( const std::string& s );

/// 0.6 (Atlas): a cell-type group (docs/CIRCUIT-FORMAT.md "Groups"). `sign` and `scale` are applied at load to the weights of every projection out of its populations.
/// `free` lists what the player may change; kFreeParams is the table of names the loader knows, so a later free parameter is one more row there.
struct GroupSpec
{
  std::string id;
  std::vector< std::string > pops;
  std::vector< int > pop_idx;
  int sign = 1;
  double scale = 1.0;
  std::vector< std::string > free;
  bool free_sign = false, free_scale = false;
  double scale_min = 0.0, scale_max = 0.0;
  bool off = false;   // add-only: "off": true lets the scale (and the lower end of its range) be 0, a cell type that can be switched off
};

struct CircuitSpec
{
  std::string name;
  double resolution_ms = 0.1;
  uint64_t seed = 0;
  std::vector< PopSpec > pops;
  std::vector< ProjSpec > projs;
  std::vector< InputSpec > inputs;
  std::vector< OutputSpec > outputs;
  std::vector< ModulationSpec > modulation;
  std::vector< GroupSpec > groups;  // 0.6 (Atlas)
  LockedDigest digest;              // 0.6 (Atlas): see LockedDigest in spike/engine.h
  bool record_all = true;
  std::vector< int32_t > record_neurons;  // when !record_all
  std::vector< int32_t > record_voltage;
  int32_t n_neurons = 0;
  double n_connections = 0;  // estimated synapses over all projections (parse-time budget)
};

/// Parse and validate. On failure returns false and sets `error` to "path.to.field: message".
bool parse_circuit( const std::string& text, CircuitSpec& out, std::string& error );

} // namespace spike
