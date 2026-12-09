// spike::Engine on the NEST C++ API. Single instance per process: NEST's kernel is a process-wide singleton, so
// a second live Engine throws std::logic_error. load() may be called any number of times (ResetKernel each time).
#include "spike/engine.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <random>
#include <stdexcept>
#include <gsl/gsl_errno.h>

#include "circuit.h"
#include "ring_backend.h"
#include "modules/nestml_models.h" // NESTML custom cell models (models/nestml)

#include "connection_id.h"
#include <tuple>
#include <algorithm>
#include "dictionary.h"
#include "kernel_manager.h"
#include "nest.h"
#include "node_collection.h"

namespace spike
{
namespace
{
std::atomic< bool > g_alive{ false };
bool g_nest_ready = false;
int g_threads = 1;
using clk = std::chrono::steady_clock;
double us_since( clk::time_point t ) { return std::chrono::duration< double, std::micro >( clk::now() - t ).count(); }

constexpr uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr uint64_t kFnvPrime = 1099511628211ULL;
constexpr size_t kPendingCap = size_t( 1 ) << 22;
constexpr size_t kVoltageCap = 4096;
constexpr double kDaVtHzPerUnit = 100.0;  // DA concentration 1.0 = 100 Hz of dopamine "spikes" onto every volume_transmitter

int modulator_index( const std::string& n ) { return n == "NE" ? 0 : n == "ACh" ? 1 : n == "DA" ? 2 : -1; }

inline uint64_t fnv_bytes( uint64_t h, uint64_t v, int nbytes )
{
  for ( int i = 0; i < nbytes; ++i )
  {
    h ^= ( v >> ( 8 * i ) ) & 0xff;
    h *= kFnvPrime;
  }
  return h;
}

Dictionary to_dict( const nlohmann::json& o );

#ifdef _WIN32
// NEST dictionaries hold `long`, which is 32 bits on Windows: an integer parameter that does not fit is refused, not silently wrapped.
void check_long( const nlohmann::json& e, const std::string& key )
{
  const bool ok = e.is_number_unsigned() ? e.get< unsigned long long >() <= static_cast< unsigned long long >( LONG_MAX )
                                         : ( e.get< long long >() >= LONG_MIN and e.get< long long >() <= LONG_MAX );
  if ( not ok )
    throw std::runtime_error( "'" + key + "': integer out of range for NEST on Windows (32-bit long)" );
}
#endif

void put( Dictionary& d, const std::string& key, const nlohmann::json& v )
{
  using J = nlohmann::json;
  switch ( v.type() )
  {
  case J::value_t::boolean:
    d[ key ] = v.get< bool >();
    break;
  case J::value_t::number_integer:
  case J::value_t::number_unsigned:
#ifdef _WIN32
    check_long( v, key );
#endif
    d[ key ] = v.get< long >();
    break;
  case J::value_t::number_float:
    d[ key ] = v.get< double >();
    break;
  case J::value_t::string:
    d[ key ] = v.get< std::string >();
    break;
  case J::value_t::object:
    d[ key ] = to_dict( v );
    break;
  case J::value_t::array:
  {
    bool all_int = true;
    for ( const auto& e : v )
    {
      if ( not e.is_number() )
        throw std::runtime_error( "'" + key + "': arrays must hold numbers" );
      all_int = all_int and e.is_number_integer();
    }
    if ( v.empty() )
      throw std::runtime_error( "'" + key + "': empty arrays are not supported" );
    if ( all_int )
    {
#ifdef _WIN32
      for ( const auto& e : v )
        check_long( e, key );
#endif
      d[ key ] = v.get< std::vector< long > >();
    }
    else
      d[ key ] = v.get< std::vector< double > >();
    break;
  }
  default:
    throw std::runtime_error( "'" + key + "': null is not a valid value" );
  }
}

Dictionary to_dict( const nlohmann::json& o )
{
  Dictionary d;
  for ( auto it = o.begin(); it != o.end(); ++it )
    put( d, it.key(), it.value() );
  return d;
}

// Rate drives (mean / mu of rate neurons) are clamped: siegert_neuron's integral fails for a mean below about -1000 (the references drive it at 6000..10000 Hz), and a
// failed GSL integral must not be reachable by a player.
constexpr double kDriveMin = -500.0, kDriveMax = 1.0e6;
double clamp_drive( double x )
{
  if ( not std::isfinite( x ) )
    return 0.0;
  return std::max( kDriveMin, std::min( kDriveMax, x ) );
}

// Watchdog thresholds: wall clock per ms of model time of one slice (<= 100 ms), and the minimum wall time before it trips.
constexpr double kWatchdogUsPerModelMs = 250000.0;  // 0.25 s per model ms = 4000x slower than real time is never a legitimate circuit (the largest budgeted one runs ~50x real time)
constexpr double kWatchdogMinUs = 5e6;

std::vector< size_t > node_ids( const std::vector< int32_t >& neurons )
{
  std::vector< size_t > ids( neurons.size() );
  for ( size_t i = 0; i < neurons.size(); ++i )
    ids[ i ] = static_cast< size_t >( neurons[ i ] ) + 1;
  return ids;
}
} // namespace

struct Engine::Impl
{
  std::string error;
  CircuitSpec spec;
  bool loaded = false, prepared = false;
  bool faulted = false;  // a NEST update failed: the kernel is inconsistent, only load() recovers (a further run() would hit an assert and abort the process)

  std::vector< std::string > neuron_pop;
  std::vector< nest::NodeCollectionPTR > pop_nc;
  struct Dev
  {
    std::string param;
    size_t node_id;
    double value;
    bool dirty;
    // v0.5 (add-only)
    int kind = 0;                       // 0 dc / poisson (value in `param`), 1 spike_generator, 2 sinusoidal_poisson
    std::vector< double > times;        // spike_generator: every spike time queued so far (absolute ms, ascending)
    bool times_dirty = false;
    double amplitude = 0, freq_hz = 0, phase = 0;  // sinusoidal_poisson (value = rate); Hz, Hz, degrees
    bool extra_dirty = false;
    // 0.6 (add-only): kind 3 "rate_drive" (no device: `param` = mu | mean written to every target), kind 4 "tuned_poisson" (one poisson_generator per target, in `gens`)
    std::vector< size_t > gens, targets;   // kind 4: generator node ids and the (1-based) target node ids; kind 3: the target node ids
    double weight = 1.0;                   // kinds 3: drive = weight * value
    double vmax = 1e300;                   // kinds 0 / 2: the largest |value| set_input accepts (rate: kMaxRateHz; dc: the current cap / |weight|)
    double rate_max = 50, rate_base = 0, kappa = 2, period_deg = 360;
    // Populations (P1, add-only): kind 5 "evidence_poisson" (gens = {generator of stream A, generator of stream B}; `targets` / `targets_b` the 1-based node ids of the two streams;
    // value = signed coherence = ev_sign * ev_coh) and kind 6 "sync_poisson" (gens = one spike_generator per train, train k feeds targets[k]; value = synchrony; the spike times of
    // each step are generated here, before the step, from `rng`: a multiple interaction process, see generate_sync()).
    std::vector< size_t > targets_b;
    double base_hz = 0, jitter_ms = 0, ev_coh = 0, ev_sign = 1;
    std::mt19937_64 rng;
    bool gen_started = false;
    double mother_edge = 0;                       // kind 6: the mother process has been generated up to here (ms, model time)
    std::vector< std::vector< double > > carry;   // kind 6: per train, events already generated that fall after the current step
    double u01() { return static_cast< double >( rng() >> 11 ) * ( 1.0 / 9007199254740992.0 ); }   // [0, 1); mt19937_64 is specified exactly, so the numbers do not depend on the C++ library
    double expo( double rate_per_ms ) { return -std::log( 1.0 - u01() ) / rate_per_ms; }
    double trunc_normal()                           // standard normal limited to +-4
    {
      for ( ;; )
      {
        const double z = std::sqrt( -2.0 * std::log( 1.0 - u01() ) ) * std::cos( 2.0 * 3.14159265358979323846 * u01() );
        if ( std::fabs( z ) <= 4.0 )
          return z;
      }
    }
    /// kind 5: the two streams fire at base_hz (1 + c) and base_hz (1 - c), c = value
    void apply_evidence() const
    {
      for ( int k = 0; k < 2; ++k )
      {
        Dictionary v;
        v[ "rate" ] = std::max( 0.0, base_hz * ( 1.0 + ( k == 0 ? 1.0 : -1.0 ) * ev_sign * ev_coh ) );
        nest::set_node_status( gens[ k ], v );
      }
    }
    /// kind 6: generate the spike times of (now, now + ms] for every train and hand them to the spike generators.
    /// Multiple interaction process (Kuhn, Aertsen and Rotter 2003): a mother Poisson process at base_hz / eps; each mother event is copied into each train with probability eps
    /// (independently per train). Every train is Poisson at base_hz whatever eps is, and two trains share a fraction eps of their events: the pairwise correlation of their counts is eps.
    /// With jitter_ms > 0 every copy is displaced by a normal deviate (limited to +-4 sd); the mother window then runs 4 sd ahead of the step, so a displaced copy is never in the past
    /// (the first 4 sd of a run have fewer events). Below eps = 0.001 the trains are independent Poisson trains (the mother rate would be above 1000 x base_hz).
    void generate_sync( double now, double ms, double res )
    {
      const size_t n = gens.size();
      carry.resize( n );
      const double eps = value, end_t = now + ms;
      const bool shared = eps >= 0.001;
      const double pad = ( shared and jitter_ms > 0 ) ? 4.0 * jitter_ms : 0.0;
      if ( not gen_started )
      {
        mother_edge = now + pad;
        gen_started = true;
      }
      const double win_hi = end_t + pad;
      auto grid = [ & ]( double t ) { return std::max( now + res, std::ceil( t / res - 1e-9 ) * res ); };
      if ( base_hz > 0 and win_hi > mother_edge and n > 0 )
      {
        if ( not shared )
        {
          for ( size_t k = 0; k < n; ++k )
            for ( double t = mother_edge + expo( base_hz / 1000.0 ); t <= win_hi; t += expo( base_hz / 1000.0 ) )
              carry[ k ].push_back( grid( t ) );
        }
        else
        {
          const double lam = base_hz / eps / 1000.0;
          double budget = 5.0e7;   // random draws per step
          for ( double t = mother_edge + expo( lam ); t <= win_hi; t += expo( lam ) )
          {
            budget -= static_cast< double >( n );
            if ( budget < 0 )
              throw std::runtime_error( "sync_poisson: this step needs too many random events (a very short synchrony with many trains over a long step): use shorter steps or a larger synchrony" );
            for ( size_t k = 0; k < n; ++k )
              if ( u01() < eps )
                carry[ k ].push_back( grid( jitter_ms > 0 ? t + jitter_ms * trunc_normal() : t ) );
          }
        }
      }
      mother_edge = std::max( mother_edge, win_hi );
      for ( size_t k = 0; k < n; ++k )
      {
        auto& c = carry[ k ];
        std::sort( c.begin(), c.end() );
        const auto cut = std::upper_bound( c.begin(), c.end(), end_t + 0.5 * res );
        std::vector< double > now_times( c.begin(), cut );
        c.erase( c.begin(), cut );
        Dictionary v;
        v[ "spike_times" ] = now_times;
        nest::set_node_status( gens[ k ], v );
      }
    }
    /// kind 4: set every generator's rate for a stimulus angle (degrees): von Mises tuning around the preferred angle period_deg * k / N of target k
    void apply_tuning( double angle_deg ) const
    {
      const size_t n = gens.size();
      for ( size_t k = 0; k < n; ++k )
      {
        const double pref = period_deg * static_cast< double >( k ) / static_cast< double >( n );
        const double c = std::cos( 2.0 * 3.14159265358979323846 * ( angle_deg - pref ) / period_deg );
        Dictionary v;
        v[ "rate" ] = rate_base + ( rate_max - rate_base ) * std::exp( kappa * ( c - 1.0 ) );
        nest::set_node_status( gens[ k ], v );
      }
    }
  };
  std::vector< Dev > devs;
  std::map< std::string, size_t > in_idx, out_idx;
  std::vector< double > out_count;
  std::vector< std::vector< int32_t > > out_spiked;  // v0.5: per output, the circuit-level neurons that spiked in the last step (output_spiked)
  std::vector< std::vector< int > > out_of_neuron;
  // population_vector outputs (v0.5): per neuron, the unit vector (cos, sin) of its ring angle for each output it belongs to (parallel to out_of_neuron),
  // and the running vector sum and spike count of the current step per output.
  std::vector< std::vector< std::array< double, 2 > > > out_vec_of_neuron;
  std::vector< double > pv_x, pv_y;
  struct Proj
  {
    nest::NodeCollectionPTR src, tgt;
    std::string model;  // the NEST synapse model the connections use: a private copy "<base>__p<i>" for a plastic projection and for projections that share (pre, post, model)
    std::string base;   // the synapse model as the circuit names it
  };
  std::vector< Proj > projs;

  // neuromodulation (v0.2)
  struct Pool  // release pool of one "modulator" output: spikes -> concentration with first-order decay
  {
    double c = 0, t = 0;
  };
  std::vector< Pool > pools;                 // per output (used by kind "modulator")

  // Populations (P1): "lfp_proxy" outputs. One Lfp per output (inactive for the other kinds). Bins are counted from the spikes in collect(); a finished bin goes through
  // the filters and into the trace. Band-pass: second-order Butterworth high-pass at lo and low-pass at hi (RBJ cookbook, bilinear transform). Phase: the band signal goes
  // through two chains of four first-order allpass sections in z^-2 (Niemitalo's half-band Hilbert pair); chain B and chain A delayed by one sample are 90 degrees apart
  // (+-1 degree between 2 Hz and 498 Hz at fs = 1 kHz, checked in test_lfp_proxy), so u + i v is an analytic signal of the band signal as reported (u).
  struct Biquad
  {
    double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // normalised by a0
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double run( double x )
    {
      const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
      x2 = x1;
      x1 = x;
      y2 = y1;
      y1 = y;
      return y;
    }
    void set( bool high, double fc, double fs )
    {
      const double w0 = 2.0 * 3.14159265358979323846 * fc / fs, c = std::cos( w0 ), alpha = std::sin( w0 ) / ( 2.0 * 0.70710678118654752 );
      const double a0 = 1.0 + alpha;
      b0 = ( high ? 1.0 + c : 1.0 - c ) / 2.0 / a0;
      b1 = ( high ? -( 1.0 + c ) : 1.0 - c ) / a0;
      b2 = b0;
      a1 = -2.0 * c / a0;
      a2 = ( 1.0 - alpha ) / a0;
    }
  };
  struct Allpass4
  {
    double a2[ 4 ];                       // squared coefficients
    double x1[ 4 ] = { 0, 0, 0, 0 }, x2[ 4 ] = { 0, 0, 0, 0 }, y1[ 4 ] = { 0, 0, 0, 0 }, y2[ 4 ] = { 0, 0, 0, 0 };   // x[n-1], x[n-2], y[n-1], y[n-2] of each section
    explicit Allpass4( const double ( &c )[ 4 ] ) { for ( int i = 0; i < 4; ++i ) a2[ i ] = c[ i ] * c[ i ]; }
    double run( double x )
    {
      for ( int i = 0; i < 4; ++i )
      {
        const double y = a2[ i ] * ( x + y2[ i ] ) - x2[ i ];   // y[n] = a^2 (x[n] + y[n-2]) - x[n-2]
        x2[ i ] = x1[ i ];
        x1[ i ] = x;
        y2[ i ] = y1[ i ];
        y1[ i ] = y;
        x = y;
      }
      return x;
    }
  };
  struct Lfp
  {
    bool active = false;
    int64_t steps_per_bin = 10;
    double bin_ms = 1.0, fs = 1000.0, lo = 30.0, hi = 80.0, scale = 0.0;   // scale: counts -> Hz per neuron
    int64_t next_bin = 0;                  // index of the bin being counted (bin b holds the steps b * steps_per_bin + 1 .. (b + 1) * steps_per_bin)
    double count = 0;
    bool started = false;
    Biquad hp, lp;
    Allpass4 chain_a, chain_b;
    double a_delay = 0;                    // chain A's last output (the one-sample delay)
    LfpTrace trace;
    double last_band = 0, last_amp = 0, last_phase = 0;
    Lfp()
      : chain_a( { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737 } ), chain_b( { 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 } )
    {
    }
    void set_band() { hp.set( true, lo, fs ); lp.set( false, hi, fs ); }
    void flush_bin()
    {
      const double rate = count * scale;
      count = 0;
      if ( not started )
      {
        started = true;       // the high-pass starts from the first bin's value, so a constant rate does not ring
        hp.x1 = hp.x2 = rate;
      }
      const double band = lp.run( hp.run( rate ) );
      const double u = chain_b.run( band );
      const double va = chain_a.run( band );
      const double v = a_delay;
      a_delay = va;
      last_band = u;
      last_amp = std::hypot( u, v );
      last_phase = std::atan2( v, u );
      trace.rate.push_back( rate );
      trace.band.push_back( last_band );
      trace.amplitude.push_back( last_amp );
      trace.phase.push_back( last_phase );
      if ( trace.rate.size() > 200000 )
        for ( auto* vec : { &trace.rate, &trace.band, &trace.amplitude, &trace.phase } )
          vec->erase( vec->begin(), vec->begin() + 100000 );
      ++next_bin;
    }
    /// add one spike at step `step` (the spike lies in the interval ((step - 1) res, step res])
    void add( int64_t step )
    {
      const int64_t b = std::max< int64_t >( 0, ( step - 1 ) / steps_per_bin );
      while ( next_bin < b )
        flush_bin();
      count += 1.0;
    }
    /// finish every bin that ends at or before `steps_done`
    void finish( int64_t steps_done )
    {
      while ( ( next_bin + 1 ) * steps_per_bin <= steps_done )
        flush_bin();
    }
  };
  std::vector< Lfp > lfp;                    // per output
  double mod_ext[ 3 ] = { 0, 0, 0 };         // set_modulator()
  double mod_pool[ 3 ] = { 0, 0, 0 };        // sum of release pools at the end of the last step
  struct ModTarget                           // one (population, parameter) written by the modulation table
  {
    int pop;
    std::string param;
    double base;
    double applied;
    bool is_long;
    std::vector< size_t > rows;              // indices into spec.modulation, file order
  };
  std::vector< ModTarget > mod_targets;
  struct ProjModTarget                       // v0.5: one (projection, parameter) written by the modulation table, per connection
  {
    int proj;
    std::string param;
    bool is_long = false;
    double limit = 0;                        // |weight| ceiling of the postsynaptic model (param "weight"), 0 = none
    std::deque< nest::ConnectionID > conns;
    std::vector< double > base, applied;     // per connection: value after the projection was built, value last written
    std::vector< size_t > rows;              // indices into spec.modulation, file order
    std::vector< double > last;              // modulator levels of `rows` at the last write
  };
  std::vector< ProjModTarget > pmod_targets;
  bool pmod_first = true;
  int da_dev = -1;                           // index into devs: poisson_generator feeding the volume_transmitters
  double mod_total( int m ) const { return mod_ext[ m ] + mod_pool[ m ]; }

  std::vector< Spike > pending;
  std::vector< RingSpike > scratch;
  uint64_t spikes = 0, checksum = kFnvOffset, overflow = 0;
  int64_t steps_done = 0;
  bool step_ok = true;
  double last_step_ms = 0, last_run_us = 0;
  std::map< int32_t, std::deque< double > > watched;

  // structure() cache (v0.4): valid while steps_done and weight_edits are unchanged
  Structure st;
  int64_t st_steps = -1;
  uint64_t st_edits = 0, weight_edits = 0;
  std::map< int32_t, std::vector< double > > proj_orig;   // scale_projection(): the weights a projection had at its first scaling, in find_conns() order

  void clear_state()
  {
    error.clear();
    spec = CircuitSpec();
    loaded = prepared = false;
    faulted = false;
    neuron_pop.clear();
    pop_nc.clear();
    devs.clear();
    in_idx.clear();
    out_idx.clear();
    out_count.clear();
    out_spiked.clear();
    out_of_neuron.clear();
    out_vec_of_neuron.clear();
    pv_x.clear();
    pv_y.clear();
    pmod_targets.clear();
    pmod_first = true;
    projs.clear();
    pools.clear();
    lfp.clear();
    for ( int m = 0; m < 3; ++m )
      mod_ext[ m ] = mod_pool[ m ] = 0;
    mod_targets.clear();
    da_dev = -1;
    pending.clear();
    scratch.clear();
    spikes = overflow = 0;
    checksum = kFnvOffset;
    steps_done = 0;
    step_ok = true;
    last_step_ms = last_run_us = 0;
    watched.clear();
    st = Structure();
    st_steps = -1;
    weight_edits = 0;
    proj_orig.clear();
  }

  bool fail( const std::string& m )
  {
    error = m;
    loaded = false;
    return false;
  }

  void do_stop()
  {
    if ( prepared )
    {
      try
      {
        nest::cleanup();
      }
      catch ( ... )
      {
      }
      prepared = false;
    }
  }

  const Structure& structure_of();
  void build();
  void collect();
  void apply_modulation();
  void apply_projection_modulation();
  void build_projection_modulation();
  void decay_pools();
  double read_vm( int32_t neuron ) const;
  bool finite_ok() const;  // spot check: V_m / rate of the first neuron of each population is finite
  std::deque< nest::ConnectionID > find_conns( const Proj& p, int32_t pre_neuron, int32_t post_neuron ) const;
};

void Engine::Impl::build()
{
  nest::reset_kernel();
  register_spike_ring();

  Dictionary k;
  k[ "resolution" ] = spec.resolution_ms;
  k[ "rng_seed" ] = static_cast< long >( spec.seed );
  k[ "print_time" ] = false;
  k[ "verbosity" ] = nest::VerbosityLevel::ERROR;
  if ( g_threads > 1 )
    k[ "local_num_threads" ] = static_cast< long >( g_threads );
  nest::set_kernel_status( k );
  // NESTML models: must follow set_kernel_status (a thread-count change drops every registered model) and ResetKernel
  register_nestml_models();

  // (1) populations
  for ( size_t i = 0; i < spec.pops.size(); ++i )
  {
    const PopSpec& p = spec.pops[ i ];
    std::string path = "populations[" + std::to_string( i ) + "]";
    nest::NodeCollectionPTR nc;
    try
    {
      nc = nest::create( p.model, static_cast< size_t >( p.n ) );
    }
    catch ( const std::exception& e )
    {
      throw std::runtime_error( path + ".model: " + e.what() );
    }
    if ( not p.params.empty() )
    {
      try
      {
        std::vector< Dictionary > ds{ to_dict( p.params ) };
        nest::set_nc_status( nc, ds );
      }
      catch ( const std::exception& e )
      {
        throw std::runtime_error( path + ".params: " + e.what() );
      }
    }
    // Seeded random initial V_m (docs/CIRCUIT-FORMAT.md "Initial membrane potential"): only when the
    // population's params give no V_m and the model has V_m, E_L and V_th. Mirrored in python/spike/circuit.py.
    if ( not p.params.contains( "V_m" ) )
    {
      try
      {
        Dictionary d0 = nest::get_node_status( ( *nc )[ 0 ] );
        if ( d0.known( "V_m" ) and d0.known( "E_L" ) and d0.known( "V_th" ) )
        {
          const double e_l = d0.get< double >( "E_L" ), v_th = d0.get< double >( "V_th" );
          double lo = 0, hi = 0;
          if ( vm_init_range( p.model, e_l, v_th, lo, hi ) )
            for ( int32_t j = 0; j < p.n; ++j )
            {
              uint64_t z = spec.seed + static_cast< uint64_t >( p.first + j + 1 ) * 0x9E3779B97F4A7C15ULL;
              z = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
              z = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBULL;
              z ^= z >> 31;
              const double u = static_cast< double >( z >> 11 ) * ( 1.0 / 9007199254740992.0 );
              Dictionary v;
              v[ "V_m" ] = lo + u * ( hi - lo );
              nest::set_node_status( ( *nc )[ j ], v );
            }
        }
      }
      catch ( const std::exception& e )
      {
        throw std::runtime_error( path + ": initial V_m: " + e.what() );
      }
    }
    pop_nc.push_back( nc );
    for ( int32_t j = 0; j < p.n; ++j )
      neuron_pop.push_back( p.id );
  }

  // default modulation (docs/CIRCUIT-FORMAT.md "Default modulation"): a population whose model has an `ne` / `ach` parameter follows the
  // NE / ACh level (gain 1, floor 0) unless the circuit's modulation table already has a row for that (population, parameter).
  for ( size_t i = 0; i < spec.pops.size(); ++i )
  {
    Dictionary d0 = nest::get_node_status( ( *pop_nc[ i ] )[ 0 ] );
    for ( const char* pr : { "NE:ne", "ACh:ach" } )
    {
      const std::string s( pr ), mod = s.substr( 0, s.find( ':' ) ), par = s.substr( s.find( ':' ) + 1 );
      if ( not d0.known( par ) )
        continue;
      bool has = false;
      for ( const ModulationSpec& m : spec.modulation )
        has = has or ( m.proj_index < 0 and m.pop_index == static_cast< int >( i ) and m.param == par );
      if ( has )
        continue;
      ModulationSpec m;
      m.modulator = mod;
      m.pop = spec.pops[ i ].id;
      m.param = par;
      m.pop_index = static_cast< int >( i );
      m.amount = 1.0;
      m.has_min = true;
      m.vmin = 0.0;
      spec.modulation.push_back( m );
    }
  }

  // modulation table: remember each target parameter's base value (after the population's params were applied)
  for ( size_t i = 0; i < spec.modulation.size(); ++i )
  {
    const ModulationSpec& m = spec.modulation[ i ];
    const std::string path = "modulation[" + std::to_string( i ) + "]";
    if ( m.proj_index >= 0 )
      continue;  // projection rows are resolved after the connections exist (build_projection_modulation)
    ModTarget* mt = nullptr;
    for ( auto& t : mod_targets )
      if ( t.pop == m.pop_index and t.param == m.param )
        mt = &t;
    if ( not mt )
    {
      ModTarget t{ m.pop_index, m.param, 0.0, std::numeric_limits< double >::quiet_NaN(), false, {} };
      Dictionary d0 = nest::get_node_status( ( *pop_nc[ m.pop_index ] )[ 0 ] );
      if ( not d0.known( m.param ) )
        throw std::runtime_error( path + ".param: model " + spec.pops[ m.pop_index ].model + " has no parameter '" + m.param + "'" );
      try
      {
        t.base = d0.get< double >( m.param );
      }
      catch ( const std::exception& )
      {
        try
        {
          t.base = static_cast< double >( d0.get< long >( m.param ) );
          t.is_long = true;
        }
        catch ( const std::exception& )
        {
          throw std::runtime_error( path + ".param: '" + m.param + "' of " + spec.pops[ m.pop_index ].model + " is not a scalar number" );
        }
      }
      mod_targets.push_back( t );
      mt = &mod_targets.back();
    }
    mt->rows.push_back( i );
  }

  // (2) input devices
  for ( size_t i = 0; i < spec.inputs.size(); ++i )
  {
    const InputSpec& in = spec.inputs[ i ];
    std::string path = "inputs[" + std::to_string( i ) + "]";
    try
    {
      if ( in.kind == "evidence_poisson" or in.kind == "sync_poisson" )
      {
        // Populations (P1): evidence_poisson = two poisson_generators (one per stream, independent train per target); sync_poisson = one spike_generator per target, filled before each step
        Dev d{ "", 0, in.value, false };
        d.weight = in.weight;
        d.base_hz = in.base_hz;
        d.jitter_ms = in.jitter_ms;
        d.rng.seed( ( static_cast< uint64_t >( spec.seed ) * 2654435761ULL + 40503ULL * ( i + 1 ) ) ^ 0x9E3779B97F4A7C15ULL );
        for ( int32_t t : in.targets )
          d.targets.push_back( static_cast< size_t >( t ) + 1 );
        for ( int32_t t : in.targets_b )
          d.targets_b.push_back( static_cast< size_t >( t ) + 1 );
        if ( in.kind == "evidence_poisson" )
        {
          d.kind = 5;
          d.ev_sign = in.value < 0 ? -1.0 : 1.0;
          d.ev_coh = std::fabs( in.value );
          auto gc = nest::create( "poisson_generator", 2 );
          d.gens = { ( *gc )[ 0 ], ( *gc )[ 1 ] };
          d.apply_evidence();
        }
        else
        {
          d.kind = 6;
          if ( not d.targets.empty() )
          {
            auto gc = nest::create( "spike_generator", d.targets.size() );
            for ( size_t k = 0; k < d.targets.size(); ++k )
              d.gens.push_back( ( *gc )[ k ] );
          }
        }
        in_idx[ in.name ] = devs.size();
        devs.push_back( d );
        continue;
      }
      if ( in.kind == "rate_drive" or in.kind == "tuned_poisson" )
      {
        // 0.6: no single device. rate_drive writes `mu` / `mean` of the targets between steps; tuned_poisson is one poisson_generator per target
        Dev d{ "", 0, in.value, false };
        d.weight = in.weight;
        for ( int32_t t : in.targets )
          d.targets.push_back( static_cast< size_t >( t ) + 1 );
        if ( in.kind == "rate_drive" )
        {
          d.kind = 3;
          d.param = "mu";
          for ( const auto& q : spec.pops )
            if ( not in.targets.empty() and in.targets.front() >= q.first and in.targets.front() < q.first + q.n and q.model == "siegert_neuron" )
              d.param = "mean";
          for ( size_t id : d.targets )
          {
            Dictionary v;
            v[ d.param ] = clamp_drive( in.weight * in.value );
            nest::set_node_status( id, v );
          }
        }
        else
        {
          d.kind = 4;
          d.rate_max = in.rate_max;
          d.rate_base = in.rate_base;
          d.kappa = in.kappa;
          d.period_deg = in.period_deg;
          if ( not d.targets.empty() )
          {
            auto gc = nest::create( "poisson_generator", d.targets.size() );
            for ( size_t k = 0; k < d.targets.size(); ++k )
              d.gens.push_back( ( *gc )[ k ] );
            d.apply_tuning( d.value );
          }
        }
        in_idx[ in.name ] = devs.size();
        devs.push_back( d );
        continue;
      }
      const char* model = in.kind == "dc" ? "dc_generator" : in.kind == "spike_generator" ? "spike_generator" : in.kind == "sinusoidal_poisson" ? "sinusoidal_poisson_generator" : "poisson_generator";
      auto nc = nest::create( model, 1 );
      Dev d{ in.kind == "dc" ? "amplitude" : "rate", ( *nc )[ 0 ], in.value, false };
      if ( in.kind == "dc" )
      {
        double cap = kMaxDcPa;
        for ( int32_t t : in.targets )
          for ( const auto& q : spec.pops )
            if ( t >= q.first and t < q.first + q.n and is_nestml_model( q.model ) )
              cap = std::min( cap, kMaxNestmlInputPa );
        d.vmax = in.weight != 0.0 ? cap / std::fabs( in.weight ) : 1e300;
      }
      else
        d.vmax = kMaxRateHz;
      Dictionary v;
      if ( in.kind == "spike_generator" )
      {
        d.kind = 1;
        d.param.clear();
        d.times = in.spike_times;
        if ( not d.times.empty() )
          v[ "spike_times" ] = d.times;
      }
      else
      {
        v[ d.param ] = in.value;
        if ( in.kind == "sinusoidal_poisson" )
        {
          d.kind = 2;
          d.amplitude = in.amplitude;
          d.freq_hz = in.freq_hz;
          d.phase = in.phase;
          v[ "amplitude" ] = in.amplitude;
          v[ "frequency" ] = in.freq_hz;
          v[ "phase" ] = in.phase;
        }
      }
      if ( not v.empty() )
        nest::set_node_status( d.node_id, v );
      in_idx[ in.name ] = devs.size();
      devs.push_back( d );
    }
    catch ( const std::exception& e )
    {
      throw std::runtime_error( path + ": " + e.what() );
    }
  }

  // (3) spike recorder
  auto rec = nest::create( "spike_recorder", 1 );
  {
    Dictionary r;
    r[ "record_to" ] = std::string( "spike_ring" );
    std::vector< Dictionary > ds{ r };
    nest::set_nc_status( rec, ds );
  }

  // (4) dopamine plumbing, only if a stdp_dopamine_synapse projection exists: one volume_transmitter per distinct
  // "dopamine_source" (in order of first use), then one poisson_generator -> parrot_neuron chain (the engine's DA
  // concentration: kDaVtHzPerUnit Hz per unit) that feeds all of them (a device cannot connect to a volume_transmitter directly).
  std::map< int, nest::NodeCollectionPTR > vt_of;
  std::vector< int > vt_order;
  for ( const ProjSpec& p : spec.projs )
    if ( p.dopamine and not vt_of.count( p.dopamine_pop ) )
    {
      try
      {
        vt_of[ p.dopamine_pop ] = nest::create( "volume_transmitter", 1 );
        vt_order.push_back( p.dopamine_pop );
      }
      catch ( const std::exception& e )
      {
        throw std::runtime_error( std::string( "volume_transmitter: " ) + e.what() );
      }
    }
  if ( not vt_order.empty() )
  {
    auto connect_static = [ & ]( nest::NodeCollectionPTR a, nest::NodeCollectionPTR b ) {
      Dictionary rule, syn;
      rule[ "rule" ] = std::string( "all_to_all" );
      syn[ "synapse_model" ] = std::string( "static_synapse" );
      syn[ "weight" ] = 1.0;
      syn[ "delay" ] = spec.resolution_ms;
      nest::connect( a, b, rule, { syn } );
    };
    auto gen = nest::create( "poisson_generator", 1 );
    auto relay = nest::create( "parrot_neuron", 1 );
    da_dev = static_cast< int >( devs.size() );
    {
      Dictionary v;
      v[ "rate" ] = 0.0;
      nest::set_node_status( ( *gen )[ 0 ], v );
    }
    devs.push_back( Dev{ "rate", ( *gen )[ 0 ], 0.0, false } );
    for ( int pp : vt_order )
      connect_static( pop_nc[ pp ], vt_of[ pp ] );
    connect_static( gen, relay );
    for ( int pp : vt_order )
      connect_static( relay, vt_of[ pp ] );
  }

  // connections: projections
  for ( size_t i = 0; i < spec.projs.size(); ++i )
  {
    const ProjSpec& p = spec.projs[ i ];
    std::string path = "projections[" + std::to_string( i ) + "]";
    Proj pr{ pop_nc[ p.pre_pop ], pop_nc[ p.post_pop ], p.synapse[ "synapse_model" ].get< std::string >(), p.synapse[ "synapse_model" ].get< std::string >() };
    bool shares = false;  // another projection joins the same populations with the same synapse model: give each its own model copy so find_conns() tells them apart
    for ( size_t j = 0; j < spec.projs.size(); ++j )
      if ( j != i and spec.projs[ j ].pre_pop == p.pre_pop and spec.projs[ j ].post_pop == p.post_pop and spec.projs[ j ].synapse[ "synapse_model" ] == p.synapse[ "synapse_model" ] )
        shares = true;
    try
    {
      if ( p.dopamine )
      {
        // stdp_dopamine_synapse keeps A_plus, Wmax, ... and its volume_transmitter as common properties: set them on a model copy
        pr.model = "stdp_dopamine_synapse__p" + std::to_string( i );
        Dictionary cm = to_dict( p.common );
        cm[ "volume_transmitter" ] = vt_of[ p.dopamine_pop ];
        nest::copy_model( "stdp_dopamine_synapse", pr.model, cm );
      }
      else if ( shares )
      {
        pr.model = pr.base + "__p" + std::to_string( i );
        nest::copy_model( pr.base, pr.model, Dictionary() );
      }
      if ( not p.has_edges )
      {
        Dictionary rule = to_dict( p.rule );
        Dictionary syn = to_dict( p.synapse );
        syn[ "synapse_model" ] = pr.model;
        nest::connect( pr.src, pr.tgt, rule, { syn } );
        if ( p.spread )
        {
          // weight spread (docs/CIRCUIT-FORMAT.md): per connection, in canonical (source, target, port) order so it does not depend on thread layout
          Dictionary q;
          q[ "source" ] = pr.src;
          q[ "target" ] = pr.tgt;
          q[ "synapse_model" ] = pr.model;
          std::vector< nest::ConnectionID > all;
          for ( auto& dq : nest::get_connections( q ) )
            all.insert( all.end(), dq.begin(), dq.end() );
          std::sort( all.begin(), all.end(), []( const nest::ConnectionID& x, const nest::ConnectionID& y ) {
            return std::make_tuple( x.get_source_node_id(), x.get_target_node_id(), x.get_port() ) <
                   std::make_tuple( y.get_source_node_id(), y.get_target_node_id(), y.get_port() );
          } );
          for ( size_t k = 0; k < all.size(); ++k )
          {
            std::deque< nest::ConnectionID > one{ all[ k ] };
            const double w = nest::get_connection_status( one ).at( 0 ).get< double >( "weight" );
            Dictionary d;
            d[ "weight" ] = spread_weight( w, p.spread, p.spread_amount, spec.seed, i, k );
            nest::set_connection_status( one, d );
          }
        }
      }
      else if ( not p.edges.empty() )
      {
        const PopSpec& a = spec.pops[ p.pre_pop ];
        const PopSpec& b = spec.pops[ p.post_pop ];
        size_t n = p.edges.size();
        if ( p.gap )
          n *= 2;  // gap junctions are symmetric: every edge also gets its mirror (post -> pre)
        std::vector< long > src( n ), tgt( n );
        std::vector< double > w( n ), d( n );
        const size_t ne = p.edges.size();
        for ( size_t e = 0; e < ne; ++e )
        {
          src[ e ] = a.first + p.edges[ e ].first + 1;
          tgt[ e ] = b.first + p.edges[ e ].second + 1;
          w[ e ] = p.edge_wd[ e ][ 0 ];
          d[ e ] = p.edge_wd[ e ][ 1 ];
          if ( p.gap )
          {
            src[ ne + e ] = tgt[ e ];
            tgt[ ne + e ] = src[ e ];
            w[ ne + e ] = w[ e ];
            d[ ne + e ] = d[ e ];
          }
        }
        // extra constant synapse parameters (e.g. tau_plus) are passed as per-edge columns
        std::vector< std::string > keys;
        std::vector< double > vals;
        for ( auto it = p.synapse.begin(); it != p.synapse.end(); ++it )
          if ( it.key() != "synapse_model" and it.key() != "weight" and it.key() != "delay" )
          {
            if ( not it.value().is_number() )
              throw std::runtime_error( "synapse." + it.key() + ": must be a number for 'edges' projections" );
            keys.push_back( it.key() );
          }
        vals.resize( keys.size() * n );
        for ( size_t kx = 0; kx < keys.size(); ++kx )
          for ( size_t e = 0; e < n; ++e )
            vals[ e * keys.size() + kx ] = p.synapse[ keys[ kx ] ].get< double >();
        nest::connect_arrays( src.data(), tgt.data(), w.data(), ( p.gap or pr.base == "rate_connection_instantaneous" ) ? nullptr : d.data(), keys, vals.empty() ? nullptr : vals.data(), n, pr.model );
      }
      projs.push_back( pr );
    }
    catch ( const std::exception& e )
    {
      throw std::runtime_error( path + ": " + e.what() );
    }
  }

  // connections: inputs
  for ( size_t i = 0; i < spec.inputs.size(); ++i )
  {
    const InputSpec& in = spec.inputs[ i ];
    Dictionary rule, syn;
    rule[ "rule" ] = std::string( "all_to_all" );
    syn[ "synapse_model" ] = std::string( "static_synapse" );
    syn[ "weight" ] = in.weight;
    syn[ "delay" ] = in.delay > 0 ? in.delay : spec.resolution_ms;
    if ( in.targets.empty() or devs[ i ].kind == 3 )
      continue;  // unwired channel: the device exists, nothing is connected (rate_drive writes a parameter instead)
    try
    {
      if ( devs[ i ].kind == 5 )
      {
        nest::connect( nest::make_nodecollection( { devs[ i ].gens[ 0 ] } ), nest::make_nodecollection( devs[ i ].targets ), rule, { syn } );
        if ( not devs[ i ].targets_b.empty() )
          nest::connect( nest::make_nodecollection( { devs[ i ].gens[ 1 ] } ), nest::make_nodecollection( devs[ i ].targets_b ), rule, { syn } );
        continue;
      }
      if ( devs[ i ].kind == 6 )
      {
        rule[ "rule" ] = std::string( "one_to_one" );
        nest::connect( nest::make_nodecollection( devs[ i ].gens ), nest::make_nodecollection( devs[ i ].targets ), rule, { syn } );
        continue;
      }
      if ( devs[ i ].kind == 4 )
      {
        rule[ "rule" ] = std::string( "one_to_one" );
        nest::connect( nest::make_nodecollection( devs[ i ].gens ), nest::make_nodecollection( devs[ i ].targets ), rule, { syn } );
        continue;
      }
      nest::connect( nest::make_nodecollection( { devs[ i ].node_id } ), nest::make_nodecollection( node_ids( in.targets ) ), rule, { syn } );
    }
    catch ( const std::exception& e )
    {
      throw std::runtime_error( "inputs[" + std::to_string( i ) + "]: " + e.what() );
    }
  }

  // connections: recorder
  {
    std::vector< int32_t > ids;
    if ( spec.record_all )
      for ( int32_t i = 0; i < spec.n_neurons; ++i )
        ids.push_back( i );
    else
      ids = spec.record_neurons;
    {  // rate neurons do not spike: they cannot be connected to the spike recorder
      std::vector< int32_t > keep;
      for ( int32_t n : ids )
      {
        bool rate = false;
        for ( const auto& q : spec.pops )
          if ( n >= q.first and n < q.first + q.n )
            rate = is_rate_model( q.model );
        if ( not rate )
          keep.push_back( n );
      }
      ids.swap( keep );
    }
    if ( not ids.empty() )
    {
      Dictionary rule, syn;
      rule[ "rule" ] = std::string( "all_to_all" );
      syn[ "synapse_model" ] = std::string( "static_synapse" );
      syn[ "weight" ] = 1.0;
      syn[ "delay" ] = spec.resolution_ms;
      nest::connect( nest::make_nodecollection( node_ids( ids ) ), rec, rule, { syn } );
    }
  }

  // outputs
  out_count.assign( spec.outputs.size(), 0.0 );
  out_spiked.assign( spec.outputs.size(), {} );
  out_of_neuron.assign( spec.n_neurons, {} );
  out_vec_of_neuron.assign( spec.n_neurons, {} );
  pv_x.assign( spec.outputs.size(), 0.0 );
  pv_y.assign( spec.outputs.size(), 0.0 );
  for ( size_t o = 0; o < spec.outputs.size(); ++o )
  {
    out_idx[ spec.outputs[ o ].name ] = o;
    const OutputSpec& os = spec.outputs[ o ];
    for ( size_t k = 0; k < os.neurons.size(); ++k )
    {
      const int32_t n = os.neurons[ k ];
      out_of_neuron[ n ].push_back( static_cast< int >( o ) );
      // ring position: neuron k of N sits at angle 2 pi k / N
      const double a = 2.0 * 3.14159265358979323846 * static_cast< double >( k ) / static_cast< double >( os.neurons.size() );
      out_vec_of_neuron[ n ].push_back( { std::cos( a ), std::sin( a ) } );
    }
  }
  pools.assign( spec.outputs.size(), Pool{} );
  lfp.assign( spec.outputs.size(), Lfp{} );
  for ( size_t o = 0; o < spec.outputs.size(); ++o )
    if ( spec.outputs[ o ].kind == "lfp_proxy" )
    {
      Lfp& l = lfp[ o ];
      l.active = true;
      l.steps_per_bin = std::max< int64_t >( 1, std::llround( 1.0 / spec.resolution_ms ) );
      l.bin_ms = static_cast< double >( l.steps_per_bin ) * spec.resolution_ms;
      l.fs = 1000.0 / l.bin_ms;
      l.lo = spec.outputs[ o ].band_lo_hz;
      l.hi = std::min( spec.outputs[ o ].band_hi_hz, 0.45 * l.fs );
      l.scale = spec.outputs[ o ].neurons.empty() ? 0.0 : 1000.0 / ( l.bin_ms * static_cast< double >( spec.outputs[ o ].neurons.size() ) );
      l.trace.bin_ms = l.bin_ms;
      l.set_band();
    }
  for ( int32_t n : spec.record_voltage )
    watched[ n ];
  build_projection_modulation();
}

// Modulation rows that target a projection: remember each connection's base value of the parameter (after the projection was built, spread and all).
void Engine::Impl::build_projection_modulation()
{
  for ( size_t i = 0; i < spec.modulation.size(); ++i )
  {
    const ModulationSpec& m = spec.modulation[ i ];
    if ( m.proj_index < 0 )
      continue;
    const std::string path = "modulation[" + std::to_string( i ) + "]";
    ProjModTarget* mt = nullptr;
    for ( auto& t : pmod_targets )
      if ( t.proj == m.proj_index and t.param == m.param )
        mt = &t;
    if ( not mt )
    {
      ProjModTarget t;
      t.proj = m.proj_index;
      t.param = m.param;
      const ProjSpec& ps = spec.projs[ m.proj_index ];
      t.conns = find_conns( projs[ m.proj_index ], -1, -1 );
      if ( not t.conns.empty() )
      {
        std::vector< Dictionary > st = nest::get_connection_status( t.conns );
        if ( not st[ 0 ].known( m.param ) )
          throw std::runtime_error( path + ".param: synapse model " + projs[ m.proj_index ].base + " has no parameter '" + m.param + "'" );
        for ( const Dictionary& d : st )
        {
          try
          {
            t.base.push_back( d.get< double >( m.param ) );
          }
          catch ( const std::exception& )
          {
            try
            {
              t.base.push_back( static_cast< double >( d.get< long >( m.param ) ) );
              t.is_long = true;
            }
            catch ( const std::exception& )
            {
              throw std::runtime_error( path + ".param: '" + m.param + "' of " + projs[ m.proj_index ].base + " is not a scalar number" );
            }
          }
        }
        t.applied = t.base;
      }
      if ( m.param == "weight" )
        t.limit = weight_limit( spec.pops[ ps.post_pop ].model );
      pmod_targets.push_back( std::move( t ) );
      mt = &pmod_targets.back();
    }
    mt->rows.push_back( i );
  }
  pmod_first = true;
}

// Neuromodulation, applied between steps: write every (population, parameter) of the modulation table whose value changed.
void Engine::Impl::apply_modulation()
{
  for ( ModTarget& t : mod_targets )
  {
    double v = t.base;
    for ( size_t r : t.rows )
    {
      const ModulationSpec& m = spec.modulation[ r ];
      const double conc = mod_total( modulator_index( m.modulator ) );
      v = m.scale ? v * ( 1.0 + m.amount * conc ) : v + m.amount * conc;
      if ( m.has_min )
        v = std::max( v, m.vmin );
      if ( m.has_max )
        v = std::min( v, m.vmax );
    }
    if ( v == t.applied or ( t.applied != t.applied and v == t.base ) )
      continue;  // unchanged (initially NaN: nothing to write while the value equals the base)
    Dictionary d;
    if ( t.is_long )
      d[ t.param ] = static_cast< long >( std::llround( v ) );
    else
      d[ t.param ] = v;
    std::vector< Dictionary > ds{ d };
    nest::set_nc_status( pop_nc[ t.pop ], ds );
    t.applied = v;
  }
  apply_projection_modulation();
  if ( da_dev >= 0 )
  {
    Dev& d = devs[ da_dev ];
    const double rate = std::max( 0.0, mod_total( 2 ) ) * kDaVtHzPerUnit;
    if ( std::fabs( rate - d.value ) > 0.05 or ( rate == 0.0 and d.value != 0.0 ) )
    {
      d.value = rate;
      d.dirty = true;
    }
  }
}

// Synapse modulation (v0.5): the same law as for neurons, per connection of the projection, from each connection's own base value.
void Engine::Impl::apply_projection_modulation()
{
  for ( ProjModTarget& t : pmod_targets )
  {
    if ( t.conns.empty() )
      continue;
    std::vector< double > cur;
    for ( size_t r : t.rows )
      cur.push_back( mod_total( modulator_index( spec.modulation[ r ].modulator ) ) );
    if ( not pmod_first and cur == t.last )
      continue;
    t.last = cur;
    std::deque< nest::ConnectionID > changed;
    std::vector< Dictionary > ds;
    for ( size_t c = 0; c < t.conns.size(); ++c )
    {
      double v = t.base[ c ];
      for ( size_t k = 0; k < t.rows.size(); ++k )
      {
        const ModulationSpec& m = spec.modulation[ t.rows[ k ] ];
        v = m.scale ? v * ( 1.0 + m.amount * cur[ k ] ) : v + m.amount * cur[ k ];
        if ( m.has_min )
          v = std::max( v, m.vmin );
        if ( m.has_max )
          v = std::min( v, m.vmax );
      }
      if ( t.limit > 0 )
        v = std::max( -t.limit, std::min( t.limit, v ) );  // never past the weight ceiling (a huge conductance makes the integrator diverge)
      if ( v == t.applied[ c ] )
        continue;
      Dictionary d;
      if ( t.is_long )
        d[ t.param ] = static_cast< long >( std::llround( v ) );
      else
        d[ t.param ] = v;
      changed.push_back( t.conns[ c ] );
      ds.push_back( d );
      t.applied[ c ] = v;
    }
    if ( not changed.empty() )
      nest::set_connection_status( changed, ds );
  }
  pmod_first = false;
}

// Decay every release pool to the end of the step and refresh the per-modulator sums.
void Engine::Impl::decay_pools()
{
  const double now = steps_done * spec.resolution_ms;
  for ( int m = 0; m < 3; ++m )
    mod_pool[ m ] = 0;
  for ( size_t o = 0; o < spec.outputs.size(); ++o )
  {
    const OutputSpec& os = spec.outputs[ o ];
    if ( os.kind != "modulator" )
      continue;
    Pool& pl = pools[ o ];
    pl.c *= std::exp( -std::max( 0.0, now - pl.t ) / os.tau_ms );
    pl.t = std::max( pl.t, now );
    mod_pool[ modulator_index( os.modulator ) ] += pl.c;
  }
}

void Engine::Impl::collect()
{
  RingBackend* ring = RingBackend::instance();
  scratch.clear();
  if ( not ring )
    return;
  ring->pop_all( [ this ]( const RingSpike& s ) { scratch.push_back( s ); } );
  std::sort( scratch.begin(), scratch.end(), []( const RingSpike& a, const RingSpike& b ) {
    return a.step != b.step ? a.step < b.step : a.node_id < b.node_id;
  } );
  const double res = spec.resolution_ms;
  for ( const RingSpike& s : scratch )
  {
    const int32_t n = s.node_id - 1;
    if ( n < 0 or n >= spec.n_neurons )
      continue;
    checksum = fnv_bytes( checksum, static_cast< uint32_t >( n ), 4 );
    checksum = fnv_bytes( checksum, static_cast< uint64_t >( s.step ), 8 );
    ++spikes;
    const double t_spike = static_cast< double >( s.step ) * res - s.offset;
    for ( size_t oi = 0; oi < out_of_neuron[ n ].size(); ++oi )
    {
      const int o = out_of_neuron[ n ][ oi ];
      out_count[ o ] += 1.0;
      out_spiked[ o ].push_back( n );
      const OutputSpec& os = spec.outputs[ o ];
      if ( os.kind == "population_vector" )
      {
        pv_x[ o ] += out_vec_of_neuron[ n ][ oi ][ 0 ];
        pv_y[ o ] += out_vec_of_neuron[ n ][ oi ][ 1 ];
      }
      if ( lfp[ o ].active )
        lfp[ o ].add( s.step );
      if ( os.kind == "modulator" )
      {
        Pool& pl = pools[ o ];
        pl.c = pl.c * std::exp( -std::max( 0.0, t_spike - pl.t ) / os.tau_ms ) + os.gain;
        pl.t = std::max( pl.t, t_spike );
      }
    }
    if ( pending.size() < kPendingCap )
      pending.push_back( Spike{ n, t_spike } );
    else
      ++overflow;
  }
  for ( Lfp& l : lfp )
    if ( l.active )
      l.finish( steps_done );
}

bool Engine::Impl::finite_ok() const
{
  // spot check after a step: the first neuron of every population (V_m, or the rate of rate models) must be finite
  try
  {
    for ( const auto& q : spec.pops )
    {
      Dictionary d = nest::get_node_status( static_cast< size_t >( q.first ) + 1 );
      for ( const char* key : { "V_m", "rate" } )
        if ( d.known( key ) and not std::isfinite( d.get< double >( key ) ) )
          return false;
    }
  }
  catch ( ... )
  {
  }
  return true;
}

double Engine::Impl::read_vm( int32_t neuron ) const
{
  try
  {
    Dictionary d = nest::get_node_status( static_cast< size_t >( neuron ) + 1 );
    if ( d.known( "V_m" ) )
      return d.get< double >( "V_m" );
  }
  catch ( ... )
  {
  }
  return std::numeric_limits< double >::quiet_NaN();
}

std::deque< nest::ConnectionID > Engine::Impl::find_conns( const Proj& p, int32_t pre_neuron, int32_t post_neuron ) const
{
  Dictionary q;
  q[ "source" ] = pre_neuron < 0 ? p.src : nest::make_nodecollection( { static_cast< size_t >( pre_neuron ) + 1 } );
  q[ "target" ] = post_neuron < 0 ? p.tgt : nest::make_nodecollection( { static_cast< size_t >( post_neuron ) + 1 } );
  q[ "synapse_model" ] = p.model;
  std::deque< nest::ConnectionID > flat;
  for ( auto& dq : nest::get_connections( q ) )
    flat.insert( flat.end(), dq.begin(), dq.end() );
  return flat;
}

// ---------------------------------------------------------------------------------------------------------------

Engine::Engine() : impl_( nullptr )
{
  bool expected = false;
  if ( not g_alive.compare_exchange_strong( expected, true ) )
    throw std::logic_error( "spike::Engine: only one Engine may exist per process (the NEST kernel is a singleton)" );
  try
  {
    if ( not g_nest_ready )
    {
      gsl_set_error_handler_off();  // a failed GSL integral returns a status NEST turns into an exception (a clean "faulted" error) instead of abort()
      static char arg0[] = "spike";
      static char* argv[] = { arg0, nullptr };
      char** pargv = argv;
      int argc = 1;
      nest::init_nest( &argc, &pargv );
      gsl_set_error_handler_off();
      g_nest_ready = true;
    }
    impl_ = new Impl();
  }
  catch ( ... )
  {
    g_alive = false;
    throw;
  }
}

Engine::~Engine()
{
  impl_->do_stop();
  delete impl_;
  g_alive = false;
}

bool Engine::load( const std::string& circuit_json )
{
  Impl& m = *impl_;
  m.do_stop();
  m.clear_state();
  if ( not parse_circuit( circuit_json, m.spec, m.error ) )
    return false;
  try
  {
    m.build();
  }
  catch ( const std::exception& e )
  {
    m.error = e.what();
    return false;
  }
  m.loaded = true;
  return true;
}

const std::string& Engine::error() const { return impl_->error; }
bool Engine::last_step_ok() const { return impl_->step_ok; }
int32_t Engine::neuron_count() const { return impl_->loaded ? impl_->spec.n_neurons : 0; }

std::string Engine::neuron_population( int32_t n ) const
{
  return ( n >= 0 and static_cast< size_t >( n ) < impl_->neuron_pop.size() ) ? impl_->neuron_pop[ n ] : std::string();
}

std::vector< ChannelInfo > Engine::inputs() const
{
  std::vector< ChannelInfo > v;
  for ( const auto& in : impl_->spec.inputs )
  {
    std::vector< int32_t > all = in.targets;
    all.insert( all.end(), in.targets_b.begin(), in.targets_b.end() );   // evidence_poisson: both streams (A first, then B)
    v.push_back( { in.name, in.kind, all } );
  }
  return v;
}

std::vector< ChannelInfo > Engine::outputs() const
{
  std::vector< ChannelInfo > v;
  for ( const auto& o : impl_->spec.outputs )
    v.push_back( { o.name, o.kind, o.neurons } );
  return v;
}

void Engine::set_input( const std::string& channel, double value )
{
  Impl& m = *impl_;
  auto it = m.in_idx.find( channel );
  if ( it == m.in_idx.end() )
  {
    m.error = "set_input: unknown input channel '" + channel + "'";
    return;
  }
  Impl::Dev& d = m.devs[ it->second ];
  if ( d.kind == 1 )
  {
    m.error = "set_input: '" + channel + "' is a spike_generator: use queue_spikes()";
    return;
  }
  if ( not std::isfinite( value ) )
  {
    m.error = "set_input: '" + channel + "' must be a finite number";
    return;
  }
  // input ranges (parse-time budgets mirror these): rates 0..kMaxRateHz, currents |I| <= kMaxDcPa; rate drives are clamped where they are written
  if ( d.kind == 5 )   // evidence_poisson: the signed coherence, -1..1 (the sign alone is kept when the coherence is 0)
  {
    value = std::max( -1.0, std::min( 1.0, value ) );
    d.ev_coh = std::fabs( value );
    if ( value != 0.0 )
      d.ev_sign = value < 0 ? -1.0 : 1.0;
    value = d.ev_sign * d.ev_coh;
    if ( d.value != value )
      d.dirty = true;
    d.value = value;
    return;
  }
  if ( d.kind == 6 )   // sync_poisson: the pairwise synchrony, 0..1; read when the next step's spike times are generated
  {
    d.value = std::max( 0.0, std::min( 1.0, value ) );
    return;
  }
  if ( d.kind == 0 or d.kind == 2 )
    value = d.param == "amplitude" ? std::max( -d.vmax, std::min( d.vmax, value ) ) : std::max( 0.0, std::min( d.vmax, value ) );
  if ( d.value != value )
  {
    d.value = value;
    d.dirty = true;
  }
}

bool Engine::set_input_param( const std::string& channel, const std::string& key, double value )
{
  Impl& m = *impl_;
  auto it = m.in_idx.find( channel );
  if ( it == m.in_idx.end() )
  {
    m.error = "set_input_param: unknown input channel '" + channel + "'";
    return false;
  }
  Impl::Dev& d = m.devs[ it->second ];
  // add-only (tasks own their stimuli): the tuning curve of a "tuned_poisson" input (kappa, rate_max, rate_base, period_deg) can be set between steps, so that a task can overwrite what the circuit file says
  if ( d.kind == 4 and ( key == "kappa" or key == "rate_max" or key == "rate_base" or key == "period_deg" ) )
  {
    if ( not std::isfinite( value ) or value < 0.0 or ( key == "period_deg" and not( value > 0.0 ) ) )
    {
      m.error = "set_input_param: " + key + " must be a finite number >= 0 (period_deg > 0)";
      return false;
    }
    double& slot = key == "kappa" ? d.kappa : key == "rate_max" ? d.rate_max : key == "rate_base" ? d.rate_base : d.period_deg;
    slot = value;
    d.dirty = true;
    return true;
  }
  if ( d.kind == 5 or d.kind == 6 )
  {
    // Populations (P1): evidence_poisson: coherence (0..1), sign (+1 / -1), base_hz; sync_poisson: synchrony (0..1), base_hz, jitter_ms. Take effect from the next step.
    const bool ev = d.kind == 5;
    const char* kind_name = ev ? "evidence_poisson" : "sync_poisson";
    if ( not std::isfinite( value ) )
    {
      m.error = "set_input_param: " + key + " must be a finite number";
      return false;
    }
    if ( key == "base_hz" )
    {
      const double lim = ev ? kMaxRateHz / 2.0 : kMaxSyncRateHz;
      if ( not( value >= 0.0 and value <= lim ) )
      {
        m.error = "set_input_param: base_hz must be between 0 and " + std::to_string( static_cast< long >( lim ) ) + " Hz";
        return false;
      }
      d.base_hz = value;
      d.dirty = ev;
      return true;
    }
    if ( ev and key == "coherence" )
    {
      if ( not( value >= 0.0 and value <= 1.0 ) )
      {
        m.error = "set_input_param: coherence must be between 0 and 1 (the sign is a separate key)";
        return false;
      }
      d.ev_coh = value;
      d.value = d.ev_sign * d.ev_coh;
      d.dirty = true;
      return true;
    }
    if ( ev and key == "sign" )
    {
      if ( value != 1.0 and value != -1.0 )
      {
        m.error = "set_input_param: sign must be +1 or -1";
        return false;
      }
      d.ev_sign = value;
      d.value = d.ev_sign * d.ev_coh;
      d.dirty = true;
      return true;
    }
    if ( not ev and key == "synchrony" )
    {
      if ( not( value >= 0.0 and value <= 1.0 ) )
      {
        m.error = "set_input_param: synchrony must be between 0 and 1";
        return false;
      }
      d.value = value;
      return true;
    }
    if ( not ev and key == "jitter_ms" )
    {
      if ( not( value >= 0.0 and value <= kMaxJitterMs ) )
      {
        m.error = "set_input_param: jitter_ms must be between 0 and " + std::to_string( static_cast< long >( kMaxJitterMs ) ) + " ms";
        return false;
      }
      d.jitter_ms = value;
      return true;
    }
    m.error = std::string( "set_input_param: unknown parameter '" ) + key + "' for " + kind_name + " (" + ( ev ? "coherence, sign, base_hz" : "synchrony, base_hz, jitter_ms" ) + ")";
    return false;
  }
  if ( d.kind != 2 )
  {
    m.error = "set_input_param: '" + channel + "' is not a sinusoidal_poisson input";
    return false;
  }
  if ( key != "rate" and key != "amplitude" and key != "freq_hz" and key != "phase" )
  {
    m.error = "set_input_param: unknown parameter '" + key + "' (rate, amplitude, freq_hz, phase)";
    return false;
  }
  if ( not std::isfinite( value ) or ( value < 0.0 and key != "phase" ) )
  {
    m.error = "set_input_param: " + key + " must be a finite number >= 0";
    return false;
  }
  if ( key == "freq_hz" and not( value * m.spec.resolution_ms / 1000.0 < 0.5 ) )
  {
    m.error = "set_input_param: freq_hz is above the Nyquist limit of the resolution";
    return false;
  }
  if ( key == "rate" )
  {
    set_input( channel, value );
    return true;
  }
  double& slot = key == "amplitude" ? d.amplitude : key == "freq_hz" ? d.freq_hz : d.phase;
  if ( slot != value )
  {
    slot = value;
    d.extra_dirty = true;
  }
  return true;
}

bool Engine::queue_spikes( const std::string& channel, const std::vector< double >& times_ms )
{
  Impl& m = *impl_;
  auto it = m.in_idx.find( channel );
  if ( it == m.in_idx.end() )
  {
    m.error = "queue_spikes: unknown input channel '" + channel + "'";
    return false;
  }
  Impl::Dev& d = m.devs[ it->second ];
  if ( d.kind != 1 )
  {
    m.error = "queue_spikes: '" + channel + "' is not a spike_generator input";
    return false;
  }
  const double res = m.spec.resolution_ms;
  const double now = static_cast< double >( m.steps_done ) * res;
  std::vector< double > add;
  for ( double t : times_ms )
  {
    const double steps = t / res;
    if ( not std::isfinite( t ) or std::fabs( steps - std::round( steps ) ) > 1e-6 )
    {
      m.error = "queue_spikes: spike time " + std::to_string( t ) + " ms is not a multiple of the resolution (" + std::to_string( res ) + " ms)";
      return false;
    }
    if ( not( t > now + 0.5 * res ) )
    {
      m.error = "queue_spikes: spike time " + std::to_string( t ) + " ms is not after the model time reached (" + std::to_string( now ) + " ms)";
      return false;
    }
    add.push_back( std::round( steps ) * res );
  }
  if ( add.empty() )
    return true;
  d.times.insert( d.times.end(), add.begin(), add.end() );
  std::sort( d.times.begin(), d.times.end() );
  d.times_dirty = true;
  return true;
}

void Engine::step( double ms )
{
  Impl& m = *impl_;
  m.step_ok = false;
  if ( not m.loaded )
  {
    m.error = "step: no circuit loaded";
    return;
  }
  if ( m.faulted )
  {
    m.error = "step: the simulation failed earlier and cannot continue (numerical divergence, e.g. an out-of-range conductance weight); reload the circuit";
    return;
  }
  const double res = m.spec.resolution_ms;
  const double n = ms / res;
  if ( not( n >= 1.0 ) or std::fabs( n - std::round( n ) ) > 1e-6 )
  {
    m.error = "step: ms must be a positive multiple of the resolution (" + std::to_string( res ) + " ms)";
    return;
  }
  try
  {
    if ( not m.prepared )
    {
      nest::prepare();
      m.prepared = true;
    }
    m.apply_modulation();
    bool reprep = false;
    const double now_ms = static_cast< double >( m.steps_done ) * res;
    for ( auto& d : m.devs )
    {
      if ( d.dirty and d.kind == 3 )
      {
        for ( size_t id : d.targets )
        {
          Dictionary v;
          v[ d.param ] = clamp_drive( d.weight * d.value );
          nest::set_node_status( id, v );
        }
        d.dirty = false;
      }
      else if ( d.dirty and d.kind == 4 )
      {
        d.apply_tuning( d.value );
        d.dirty = false;
        reprep = true;
      }
      else if ( d.dirty and d.kind == 5 )
      {
        d.apply_evidence();
        d.dirty = false;
        reprep = true;
      }
      if ( d.kind == 6 )
      {
        d.generate_sync( now_ms, ms, res );
        continue;
      }
      if ( d.kind == 5 )
        continue;
      if ( d.dirty and d.kind != 1 )
      {
        Dictionary v;
        v[ d.param ] = d.value;
        nest::set_node_status( d.node_id, v );
        d.dirty = false;
        reprep = reprep or d.param == "rate";
      }
      if ( d.extra_dirty )
      {
        // sinusoidal_poisson: the oscillator state is derived from amplitude / frequency / phase in prepare(), so they need a re-prepare
        Dictionary v;
        v[ "amplitude" ] = d.amplitude;
        v[ "frequency" ] = d.freq_hz;
        v[ "phase" ] = d.phase;
        nest::set_node_status( d.node_id, v );
        d.extra_dirty = false;
        reprep = true;
      }
      if ( d.times_dirty )
      {
        // spike_generator: only the spikes still ahead (strictly after the model time reached) are handed to NEST
        d.times.erase( d.times.begin(), std::upper_bound( d.times.begin(), d.times.end(), now_ms + 0.5 * res ) );
        Dictionary v;
        v[ "spike_times" ] = d.times;
        nest::set_node_status( d.node_id, v );
        d.times_dirty = false;
      }
    }
    if ( reprep )
    {
      nest::cleanup();
      nest::prepare();
    }
    std::fill( m.out_count.begin(), m.out_count.end(), 0.0 );
    for ( auto& v : m.out_spiked )
      v.clear();
    std::fill( m.pv_x.begin(), m.pv_x.end(), 0.0 );
    std::fill( m.pv_y.begin(), m.pv_y.end(), 0.0 );
    // Long steps run in slices of <= 100 ms (identical spikes) so the spike ring cannot overflow.
    const int64_t total = static_cast< int64_t >( std::llround( n ) );
    const int64_t chunk = std::max< int64_t >( 1, static_cast< int64_t >( std::llround( 100.0 / res ) ) );
    m.last_run_us = 0;
    for ( int64_t done = 0; done < total; )
    {
      const int64_t k = std::min( chunk, total - done );
      auto t0 = clk::now();
      nest::run( k == total ? ms : static_cast< double >( k ) * res );
      m.last_run_us += us_since( t0 );
      m.steps_done += k;
      m.collect();
      done += k;
      // watchdog: a chunk that costs seconds of wall clock per ms of model time is a stalled integrator (strong input on a stiff cell); nest::run cannot be
      // interrupted, so this is checked between slices. Cells generated by NESTML also carry their own step-count guard (scripts/nestml_generate.py).
      const double model_ms = static_cast< double >( k ) * res;
      if ( us_since( t0 ) > kWatchdogMinUs and us_since( t0 ) > kWatchdogUsPerModelMs * model_ms )
        throw std::runtime_error( "the simulation is not keeping up (" + std::to_string( static_cast< long >( us_since( t0 ) / 1e6 ) ) + " s of computing for " + std::to_string( static_cast< long >( model_ms ) ) +
                                  " ms of model time): a cell is stalling, usually from a very strong input" );
    }
    if ( not m.finite_ok() )
      throw std::runtime_error( "a membrane potential became NaN or infinite" );
    m.last_step_ms = ms;
    m.decay_pools();
    for ( auto& w : m.watched )
    {
      w.second.push_back( m.read_vm( w.first ) );
      if ( w.second.size() > kVoltageCap )
        w.second.pop_front();
    }
    m.step_ok = true;
    m.error.clear();  // a stale set_input / set_weight message must not fail a run whose steps all succeeded (the live run ignores them too)
  }
  catch ( const std::exception& e )
  {
    m.faulted = true;
    m.error = std::string( "step: " ) + e.what() + " (simulation diverged; reload the circuit)";
  }
  catch ( ... )
  {
    m.faulted = true;
    m.error = "step: unknown NEST failure (simulation diverged; reload the circuit)";
  }
}

std::vector< Spike > Engine::drain_spikes()
{
  std::vector< Spike > out;
  out.swap( impl_->pending );
  return out;
}

uint64_t Engine::dropped() const
{
  RingBackend* r = RingBackend::instance();
  return impl_->overflow + ( r ? r->dropped() : 0 );
}

double Engine::output_count( const std::string& channel ) const
{
  auto it = impl_->out_idx.find( channel );
  return it == impl_->out_idx.end() ? 0.0 : impl_->out_count[ it->second ];
}

const std::vector< int32_t >& Engine::output_spiked( const std::string& channel ) const
{
  static const std::vector< int32_t > none;
  auto it = impl_->out_idx.find( channel );
  return it == impl_->out_idx.end() ? none : impl_->out_spiked[ it->second ];
}

LfpTrace Engine::drain_lfp( const std::string& name )
{
  Impl& m = *impl_;
  auto it = m.out_idx.find( name );
  if ( it == m.out_idx.end() or it->second >= m.lfp.size() or not m.lfp[ it->second ].active )
    return LfpTrace{};
  Impl::Lfp& l = m.lfp[ it->second ];
  LfpTrace t = std::move( l.trace );
  l.trace = LfpTrace{};
  l.trace.bin_ms = l.bin_ms;
  t.bin_ms = l.bin_ms;
  return t;
}

double Engine::output_lfp( const std::string& name ) const
{
  auto it = impl_->out_idx.find( name );
  return ( it == impl_->out_idx.end() or it->second >= impl_->lfp.size() or not impl_->lfp[ it->second ].active ) ? 0.0 : impl_->lfp[ it->second ].last_band;
}
double Engine::output_lfp_amplitude( const std::string& name ) const
{
  auto it = impl_->out_idx.find( name );
  return ( it == impl_->out_idx.end() or it->second >= impl_->lfp.size() or not impl_->lfp[ it->second ].active ) ? 0.0 : impl_->lfp[ it->second ].last_amp;
}
double Engine::output_lfp_phase( const std::string& name ) const
{
  auto it = impl_->out_idx.find( name );
  return ( it == impl_->out_idx.end() or it->second >= impl_->lfp.size() or not impl_->lfp[ it->second ].active ) ? 0.0 : impl_->lfp[ it->second ].last_phase;
}

bool Engine::set_output_param( const std::string& name, const std::string& key, double value )
{
  Impl& m = *impl_;
  auto it = m.out_idx.find( name );
  if ( it == m.out_idx.end() or it->second >= m.lfp.size() or not m.lfp[ it->second ].active )
  {
    m.error = "set_output_param: '" + name + "' is not an lfp_proxy output";
    return false;
  }
  Impl::Lfp& l = m.lfp[ it->second ];
  const double top = std::min( kMaxLfpBandHz, 0.45 * l.fs );
  if ( key == "band_lo_hz" )
  {
    if ( not( value > 0.0 and value < l.hi ) )
    {
      m.error = "set_output_param: band_lo_hz must be above 0 and below band_hi_hz (" + std::to_string( l.hi ) + " Hz)";
      return false;
    }
    l.lo = value;
  }
  else if ( key == "band_hi_hz" )
  {
    if ( not( value > l.lo and value <= top ) )
    {
      m.error = "set_output_param: band_hi_hz must be above band_lo_hz (" + std::to_string( l.lo ) + " Hz) and at most " + std::to_string( top ) + " Hz";
      return false;
    }
    l.hi = value;
  }
  else
  {
    m.error = "set_output_param: unknown parameter '" + key + "' (band_lo_hz, band_hi_hz)";
    return false;
  }
  l.set_band();
  return true;
}

double Engine::output_angle( const std::string& channel ) const
{
  auto it = impl_->out_idx.find( channel );
  if ( it == impl_->out_idx.end() or impl_->spec.outputs[ it->second ].kind != "population_vector" )
    return 0.0;
  const double x = impl_->pv_x[ it->second ], y = impl_->pv_y[ it->second ];
  if ( x == 0.0 and y == 0.0 )
    return 0.0;
  double a = std::atan2( y, x );
  if ( a < 0.0 )
    a += 2.0 * 3.14159265358979323846;
  return a >= 2.0 * 3.14159265358979323846 ? 0.0 : a;  // a tiny negative angle rounds up to exactly 2 pi: that is angle 0
}

double Engine::output_strength( const std::string& channel ) const
{
  auto it = impl_->out_idx.find( channel );
  if ( it == impl_->out_idx.end() or impl_->spec.outputs[ it->second ].kind != "population_vector" )
    return 0.0;
  const double n = impl_->out_count[ it->second ];
  return n > 0 ? std::min( 1.0, std::hypot( impl_->pv_x[ it->second ], impl_->pv_y[ it->second ] ) / n ) : 0.0;
}

double Engine::output_value( const std::string& channel ) const
{
  Impl& m = *impl_;
  auto it = m.out_idx.find( channel );
  if ( not m.loaded or it == m.out_idx.end() or m.spec.outputs[ it->second ].kind != "rate_value" or m.spec.outputs[ it->second ].neurons.empty() )
    return 0.0;
  double sum = 0;
  for ( int32_t n : m.spec.outputs[ it->second ].neurons )
  {
    const double r = neuron_state( n, "rate" );
    sum += std::isfinite( r ) ? r : 0.0;
  }
  return sum / static_cast< double >( m.spec.outputs[ it->second ].neurons.size() );
}

double Engine::input_value( const std::string& channel ) const
{
  auto it = impl_->in_idx.find( channel );
  return it == impl_->in_idx.end() ? 0.0 : impl_->devs[ it->second ].value;
}

double Engine::input_param( const std::string& channel, const std::string& key ) const
{
  auto it = impl_->in_idx.find( channel );
  if ( it == impl_->in_idx.end() ) return std::numeric_limits< double >::quiet_NaN();
  const auto& d = impl_->devs[ it->second ];
  if ( d.kind != 2 ) return std::numeric_limits< double >::quiet_NaN();
  if ( key == "rate" ) return d.value;
  if ( key == "amplitude" ) return d.amplitude;
  if ( key == "freq_hz" ) return d.freq_hz;
  if ( key == "phase" ) return d.phase;
  return std::numeric_limits< double >::quiet_NaN();
}

double Engine::input_weight( const std::string& channel ) const
{
  for ( const auto& in : impl_->spec.inputs )
    if ( in.name == channel )
      return in.weight;
  return 0.0;
}

double Engine::neuron_state( int32_t neuron, const std::string& key ) const
{
  const Impl& m = *impl_;
  if ( not m.loaded or neuron < 0 or neuron >= m.spec.n_neurons )
    return std::numeric_limits< double >::quiet_NaN();
  try
  {
    Dictionary d = nest::get_node_status( static_cast< size_t >( neuron ) + 1 );
    if ( not d.known( key ) )
      return std::numeric_limits< double >::quiet_NaN();
    try
    {
      return d.get< double >( key );
    }
    catch ( ... )
    {
      return static_cast< double >( d.get< long >( key ) );
    }
  }
  catch ( ... )
  {
  }
  return std::numeric_limits< double >::quiet_NaN();
}

double Engine::output_rate( const std::string& channel ) const
{
  return impl_->last_step_ms > 0 ? output_count( channel ) * 1000.0 / impl_->last_step_ms : 0.0;
}

void Engine::watch( int32_t neuron )
{
  if ( neuron >= 0 and neuron < neuron_count() )
    impl_->watched[ neuron ];
}

double Engine::voltage( int32_t neuron ) const
{
  Impl& m = *impl_;
  if ( not m.loaded or neuron < 0 or neuron >= m.spec.n_neurons )
    return std::numeric_limits< double >::quiet_NaN();
  auto it = m.watched.find( neuron );
  if ( it != m.watched.end() and not it->second.empty() )
    return it->second.back();
  return m.read_vm( neuron );
}

std::vector< double > Engine::drain_voltage( int32_t neuron )
{
  std::vector< double > v;
  auto it = impl_->watched.find( neuron );
  if ( it != impl_->watched.end() )
  {
    v.assign( it->second.begin(), it->second.end() );
    it->second.clear();
  }
  return v;
}

double Engine::resolution_ms() const { return impl_->loaded ? impl_->spec.resolution_ms : 0.0; }
double Engine::last_run_us() const { return impl_->last_run_us; }

bool Engine::scale_projection( int32_t projection, double factor )
{
  Impl& m = *impl_;
  if ( not m.loaded or projection < 0 or static_cast< size_t >( projection ) >= m.projs.size() or not std::isfinite( factor ) or factor < 0.0 )
  {
    m.error = "scale_projection: bad projection or factor";
    return false;
  }
  try
  {
    const ProjSpec& ps = m.spec.projs[ projection ];
    const Impl::Proj& pr = m.projs[ projection ];
    if ( ps.gap or pr.base == "diffusion_connection" )
    {
      m.error = "scale_projection: not for gap junctions or mean-field projections";
      return false;
    }
    const std::deque< nest::ConnectionID > conns = m.find_conns( pr, -1, -1 );
    auto& orig = m.proj_orig[ projection ];
    if ( orig.empty() )
      for ( const auto& c : conns )
        orig.push_back( nest::get_connection_status( std::deque< nest::ConnectionID >{ c } ).at( 0 ).get< double >( "weight" ) );
    if ( orig.size() != conns.size() )
    {
      m.error = "scale_projection: the projection changed since its first scaling";
      return false;
    }
    std::vector< Dictionary > ds( conns.size() );
    for ( size_t k = 0; k < conns.size(); ++k )
      ds[ k ][ "weight" ] = orig[ k ] * factor;
    ++m.weight_edits;
    nest::set_connection_status( conns, ds );
    return true;
  }
  catch ( const std::exception& e )
  {
    m.error = std::string( "scale_projection: " ) + e.what();
    return false;
  }
}

bool Engine::set_weight( int32_t projection, int32_t edge, double weight )
{
  Impl& m = *impl_;
  if ( not m.loaded or projection < 0 or static_cast< size_t >( projection ) >= m.projs.size() or edge < 0 )
  {
    m.error = "set_weight: bad projection or edge index";
    return false;
  }
  try
  {
    const ProjSpec& ps = m.spec.projs[ projection ];
    const Impl::Proj& pr = m.projs[ projection ];
    {
      const char* unit = nullptr;
      const double lim = ps.gap ? 0.0 : weight_limit( m.spec.pops[ ps.post_pop ].model, &unit );
      if ( lim > 0 and ( not std::isfinite( weight ) or std::fabs( weight ) > lim ) )
      {
        m.error = "set_weight: weight " + std::to_string( weight ) + " is outside the allowed range |w| <= " + std::to_string( static_cast< long >( lim ) ) + " " + unit;
        return false;
      }
    }
    std::deque< nest::ConnectionID > conns;
    size_t pick = static_cast< size_t >( edge );
    if ( ps.has_edges )
    {
      if ( static_cast< size_t >( edge ) >= ps.edges.size() )
      {
        m.error = "set_weight: edge index out of range";
        return false;
      }
      const auto& e = ps.edges[ edge ];
      pick = 0;  // duplicates of the same (pre, post) pair: the k-th one in file order
      for ( int32_t j = 0; j < edge; ++j )
        if ( ps.edges[ j ] == e )
          ++pick;
      conns = m.find_conns( pr, m.spec.pops[ ps.pre_pop ].first + e.first, m.spec.pops[ ps.post_pop ].first + e.second );
    }
    else
      conns = m.find_conns( pr, -1, -1 );
    if ( pick >= conns.size() )
    {
      m.error = "set_weight: edge index out of range";
      return false;
    }
    Dictionary d;
    if ( pr.base == "diffusion_connection" )
    {
      // 0.6: the weight of a mean-field projection is J (mV); NEST wants drift_factor = tau_m K J / 1000 and diffusion_factor = tau_m K J^2 / 1000
      const double K = ps.common.value( "K", 1.0 ), tau = ps.common.value( "tau_m", 10.0 );
      d[ "drift_factor" ] = tau * 1e-3 * K * weight;
      d[ "diffusion_factor" ] = tau * 1e-3 * K * weight * weight;
    }
    else
      d[ "weight" ] = weight;
    ++m.weight_edits;
    nest::set_connection_status( std::deque< nest::ConnectionID >{ conns[ pick ] }, d );
    if ( ps.gap )
    {
      // gap junctions stay symmetric: set the mirror connection (target -> source) too
      Dictionary q;
      q[ "source" ] = nest::make_nodecollection( { static_cast< size_t >( conns[ pick ].get_target_node_id() ) } );
      q[ "target" ] = nest::make_nodecollection( { static_cast< size_t >( conns[ pick ].get_source_node_id() ) } );
      q[ "synapse_model" ] = pr.model;
      for ( auto& dq : nest::get_connections( q ) )
        if ( not dq.empty() )
          nest::set_connection_status( dq, d );
    }
    return true;
  }
  catch ( const std::exception& e )
  {
    m.error = std::string( "set_weight: " ) + e.what();
    return false;
  }
}

bool Engine::set_neuron_param( int32_t neuron, const std::string& key, double value )
{
  Impl& m = *impl_;
  if ( not m.loaded or neuron < 0 or neuron >= m.spec.n_neurons )
  {
    m.error = "set_neuron_param: bad neuron index";
    return false;
  }
  try
  {
    Dictionary d;
    d[ key ] = value;
    nest::set_node_status( static_cast< size_t >( neuron ) + 1, d );
    return true;
  }
  catch ( const std::exception& e )
  {
    m.error = std::string( "set_neuron_param: " ) + e.what();
    return false;
  }
}

bool Engine::set_modulator( const std::string& name, double conc )
{
  Impl& m = *impl_;
  const int k = modulator_index( name );
  if ( k < 0 )
  {
    m.error = "set_modulator: unknown modulator '" + name + "' (NE, ACh or DA)";
    return false;
  }
  m.mod_ext[ k ] = conc > 0.0 ? conc : 0.0;
  return true;
}

double Engine::modulator( const std::string& name ) const
{
  const int k = modulator_index( name );
  if ( k < 0 )
  {
    impl_->error = "modulator: unknown modulator '" + name + "' (NE, ACh or DA)";
    return 0.0;
  }
  return impl_->mod_total( k );
}

// ---- structure (v0.4) ------------------------------------------------------------------------------------------

int Structure::population_index( const std::string& id ) const
{
  for ( size_t i = 0; i < populations.size(); ++i )
    if ( populations[ i ].id == id )
      return static_cast< int >( i );
  return -1;
}

const PopulationInfo* Structure::population( const std::string& id ) const
{
  const int i = population_index( id );
  return i < 0 ? nullptr : &populations[ i ];
}

const GroupInfo* Structure::group( const std::string& id ) const
{
  for ( const auto& g : groups )
    if ( g.id == id )
      return &g;
  return nullptr;
}

const GroupInfo* Structure::group_of( const std::string& pop_id ) const
{
  const PopulationInfo* p = population( pop_id );
  return p == nullptr or p->group.empty() ? nullptr : group( p->group );
}

LockedDigest Engine::locked_digest() const { return impl_->loaded ? impl_->spec.digest : LockedDigest(); }

Structure Engine::structure() const { return impl_->structure_of(); }

std::vector< Engine::Connection > Engine::connections() const { return connections( 0.0 ); }

std::vector< Engine::Connection > Engine::connections( double min_abs_weight ) const
{
  std::vector< Connection > out;
  Impl& m = *impl_;
  if ( not m.loaded )
    return out;
  for ( size_t k = 0; k < m.spec.projs.size(); ++k )
  {
    try
    {
      for ( const auto& c : m.find_conns( m.projs[ k ], -1, -1 ) )
      {
        const Dictionary cs = nest::get_connection_status( std::deque< nest::ConnectionID >{ c } ).at( 0 );
        const double w = ( m.projs[ k ].base == "diffusion_connection" or not cs.known( "weight" ) ) ? cs.get< double >( "drift_factor" ) : cs.get< double >( "weight" );
        if ( w == 0.0 or std::fabs( w ) < min_abs_weight )
          continue;
        Connection x{ static_cast< int32_t >( c.get_source_node_id() ) - 1, static_cast< int32_t >( c.get_target_node_id() ) - 1, w, static_cast< int32_t >( k ), 0.0, 0.0 };
        if ( m.projs[ k ].base == "diffusion_connection" and w != 0.0 and cs.known( "diffusion_factor" ) )
        {
          x.j = cs.get< double >( "diffusion_factor" ) / w;   // drift = tau K J, diffusion = tau K J^2
          x.k = m.spec.projs[ k ].common.value( "K", 1.0 );
        }
        out.push_back( x );
      }
    }
    catch ( const std::exception& )
    {
    }
  }
  return out;
}

const Structure& Engine::Impl::structure_of()
{
  Impl& m = *this;
  static const Structure empty;
  if ( not m.loaded )
    return empty;
  if ( m.st_steps == m.steps_done and m.st_edits == m.weight_edits and not m.st.populations.empty() )
    return m.st;
  Structure s;
  const CircuitSpec& sp = m.spec;
  for ( const auto& p : sp.pops )
  {
    PopulationInfo pi;
    pi.id = p.id;
    pi.model = p.model;
    pi.n = p.n;
    pi.first_index = p.first;
    pi.locked = p.locked;
    if ( p.group >= 0 )
      pi.group = sp.groups[ p.group ].id;
    if ( p.params.is_object() )
      for ( auto it = p.params.begin(); it != p.params.end(); ++it )
        if ( it.value().is_number() )
          pi.params[ it.key() ] = it.value().get< double >();
    s.populations.push_back( pi );
  }
  std::vector< double > out_sum( sp.pops.size(), 0.0 );
  std::vector< int64_t > out_n( sp.pops.size(), 0 );
  for ( size_t k = 0; k < sp.projs.size(); ++k )
  {
    const ProjSpec& ps = sp.projs[ k ];
    ProjectionInfo pi;
    pi.index = static_cast< int32_t >( k );
    pi.pre_pop = ps.pre;
    pi.post_pop = ps.post;
    pi.pre_index = ps.pre_pop;
    pi.post_index = ps.post_pop;
    pi.locked = ps.locked;
    pi.rule = ps.has_edges ? std::string( "edges" ) : ps.rule.value( "rule", std::string( "all_to_all" ) );
    pi.synapse_model = m.projs[ k ].base;
    if ( ps.dopamine && ps.dopamine_pop >= 0 )
    {
      pi.dopamine_index = ps.dopamine_pop;
      pi.dopamine_source = sp.pops[ ps.dopamine_pop ].id;
    }
    std::map< size_t, int > indeg;
    double sum = 0;
    int n = 0, n_stored = 0;
    int n_self = 0, n_ring = 0;
    double self_w = 0, ring_w = -1e30;
    const bool same_pop = ps.pre_pop >= 0 && ps.pre_pop == ps.post_pop;
    try
    {
      for ( const auto& c : m.find_conns( m.projs[ k ], -1, -1 ) )
      {
        const Dictionary cs = nest::get_connection_status( std::deque< nest::ConnectionID >{ c } ).at( 0 );
        const double w = ( m.projs[ k ].base == "diffusion_connection" or not cs.known( "weight" ) ) ? cs.get< double >( "drift_factor" ) : cs.get< double >( "weight" );  // 0.6: a diffusion_connection has no weight: its sign is the drift's
        ++n_stored;
        if ( w == 0.0 )
          continue;  // a zero-weight connection is not a connection (connections() drops it too)
        pi.w_abs_max = std::max( pi.w_abs_max, std::fabs( w ) );
        if ( n == 0 )
          pi.w_min = pi.w_max = w;
        pi.w_min = std::min( pi.w_min, w );
        pi.w_max = std::max( pi.w_max, w );
        sum += w;
        ++n;
        if ( c.get_source_node_id() == c.get_target_node_id() )
          { ++n_self; self_w = std::max( self_w, std::fabs( w ) ); }
        else if ( same_pop )
        {
          const long np = sp.pops[ ps.pre_pop ].n, d = std::labs( static_cast< long >( c.get_source_node_id() ) - static_cast< long >( c.get_target_node_id() ) );
          if ( np > 2 && ( d == 1 || d == np - 1 ) )
            { ++n_ring; ring_w = std::max( ring_w, w ); }
        }
        else
          { ++n_ring; ring_w = std::max( ring_w, w ); }   // a ring spread over several populations: the engine cannot know the ring order, every connection between two different cells counts
        ++indeg[ c.get_target_node_id() ];
      }
    }
    catch ( const std::exception& )
    {
    }
    pi.n_edges = n;
    pi.n_stored_edges = n_stored;
    pi.n_self_edges = n_self;
    pi.n_ring_edges = n_ring;
    pi.self_w_max = self_w;
    pi.ring_w_max = n_ring ? ring_w : 0.0;
    pi.w_mean = n ? sum / n : 0.0;
    pi.sign = pi.w_mean > 0 ? 1 : ( pi.w_mean < 0 ? -1 : 0 );
    int mx = 0;
    for ( const auto& [ t, c ] : indeg )
      mx = std::max( mx, c );
    pi.indegree_max = mx;
    const int npost = ps.post_pop >= 0 ? sp.pops[ ps.post_pop ].n : 0;
    pi.indegree_mean = npost > 0 ? double( n ) / npost : 0.0;
    if ( ps.pre_pop >= 0 )
    {
      out_sum[ ps.pre_pop ] += sum;
      out_n[ ps.pre_pop ] += n;
    }
    s.projections.push_back( pi );
  }
  for ( size_t i = 0; i < s.populations.size(); ++i )
    s.populations[ i ].sign = out_n[ i ] == 0 ? 0 : ( out_sum[ i ] > 0 ? 1 : ( out_sum[ i ] < 0 ? -1 : 0 ) );
  auto pops_of = [ & ]( const std::vector< int32_t >& neurons ) {
    std::vector< std::string > v;
    for ( const auto& p : sp.pops )
      for ( int32_t n : neurons )
        if ( n >= p.first and n < p.first + p.n )
        {
          v.push_back( p.id );
          break;
        }
    return v;
  };
  for ( const auto& g : sp.groups )
  {
    GroupInfo gi;
    gi.id = g.id;
    gi.pops = g.pops;
    gi.sign = g.sign;
    gi.scale = g.scale;
    gi.free = g.free;
    gi.free_sign = g.free_sign;
    gi.free_scale = g.free_scale;
    gi.scale_min = g.scale_min;
    gi.scale_max = g.scale_max;
    gi.scale_in_range = not g.free_scale or ( g.scale >= g.scale_min * ( 1 - 1e-9 ) and g.scale <= g.scale_max * ( 1 + 1e-9 ) );
    s.groups.push_back( std::move( gi ) );
  }
  for ( const auto& in : sp.inputs )
  {
    std::vector< int32_t > all = in.targets;
    all.insert( all.end(), in.targets_b.begin(), in.targets_b.end() );
    std::sort( all.begin(), all.end() );
    ChannelStructure cs{ in.name, in.kind, pops_of( all ), all, std::string() };
    if ( not in.targets_b.empty() )
    {
      cs.neurons_b = in.targets_b;
      cs.pops_b = pops_of( in.targets_b );
    }
    s.inputs.push_back( std::move( cs ) );
  }
  for ( const auto& o : sp.outputs )
    s.outputs.push_back( { o.name, o.kind, pops_of( o.neurons ), o.neurons, o.kind == "modulator" ? o.modulator : std::string() } );
  for ( const auto& r : sp.modulation )
  {
    ModulationInfo mi;
    mi.modulator = r.modulator;
    mi.pop = r.pop;
    mi.param = r.param;
    mi.pop_index = r.proj_index >= 0 ? -1 : r.pop_index;
    mi.proj_index = r.proj_index;
    mi.amount = r.amount;
    mi.scale = r.scale;
    s.modulation.push_back( mi );
  }
  m.st = std::move( s );
  m.st_steps = m.steps_done;
  m.st_edits = m.weight_edits;
  return m.st;
}

// Shortest hop counts over the usable projections (non-zero mean weight, at least one connection, sign filter), from population `src`.
// dist[src] = 0; unreachable = -1.
static std::vector< int > hop_dist( const Structure& s, int src, int sign_filter, double min_w = 0.0 )
{
  std::vector< int > d( s.populations.size(), -1 );
  if ( src < 0 )
    return d;
  d[ src ] = 0;
  std::vector< int > q{ src };
  for ( size_t h = 0; h < q.size(); ++h )
    for ( const auto& p : s.projections )
      if ( p.pre_index == q[ h ] and p.post_index >= 0 and p.n_edges > 0 and p.sign != 0 and p.w_abs_max >= min_w and ( sign_filter == 0 or p.sign == sign_filter ) and d[ p.post_index ] < 0 )
      {
        d[ p.post_index ] = d[ q[ h ] ] + 1;
        q.push_back( p.post_index );
      }
  return d;
}

bool Engine::has_path( const std::string& from, const std::string& to, int max_hops, int sign_filter ) const { return has_path( from, to, max_hops, sign_filter, 0.0 ); }

bool Engine::has_path( const std::string& from, const std::string& to, int max_hops, int sign_filter, double min_weight ) const
{
  const Structure& s = impl_->structure_of();
  const int a = s.population_index( from ), b = s.population_index( to );
  if ( a < 0 or b < 0 )
    return false;
  if ( a != b )
  {
    const int d = hop_dist( s, a, sign_filter, min_weight )[ b ];
    return d > 0 and ( max_hops <= 0 or d <= max_hops );
  }
  // a cycle: one projection out, then the shortest way back
  for ( const auto& p : s.projections )
    if ( p.pre_index == a and p.n_edges > 0 and p.sign != 0 and p.w_abs_max >= min_weight and ( sign_filter == 0 or p.sign == sign_filter ) )
    {
      const int back = p.post_index == a ? 0 : hop_dist( s, p.post_index, sign_filter, min_weight )[ a ];
      if ( back >= 0 and ( max_hops <= 0 or 1 + back <= max_hops ) )
        return true;
    }
  return false;
}

bool Engine::has_loop( const std::string& pop, int max_hops, int via_sign ) const { return has_loop( pop, max_hops, via_sign, 0.0 ); }

bool Engine::has_loop( const std::string& pop, int max_hops, int via_sign, double min_weight ) const
{
  const Structure& s = impl_->structure_of();
  const int a = s.population_index( pop );
  if ( a < 0 )
    return false;
  const auto from_a = hop_dist( s, a, 0, min_weight );
  for ( const auto& p : s.projections )
  {
    if ( p.n_edges == 0 or p.sign == 0 or p.w_abs_max < min_weight or ( via_sign != 0 and p.sign != via_sign ) or p.pre_index < 0 or p.post_index < 0 )
      continue;
    const int to_u = from_a[ p.pre_index ];
    if ( to_u < 0 )
      continue;
    const int back = p.post_index == a ? 0 : hop_dist( s, p.post_index, 0, min_weight )[ a ];
    if ( back >= 0 and ( max_hops <= 0 or to_u + 1 + back <= max_hops ) )
      return true;
  }
  return false;
}

bool Engine::has_loop_via( const std::string& pop, const std::string& via, int max_hops, int sign_filter ) const { return has_loop_via( pop, via, max_hops, sign_filter, 0.0 ); }

bool Engine::has_loop_via( const std::string& pop, const std::string& via, int max_hops, int sign_filter, double min_weight ) const
{
  const Structure& s = impl_->structure_of();
  const int a = s.population_index( pop ), v = s.population_index( via );
  if ( a < 0 or v < 0 )
    return false;
  if ( a == v )
    return has_path( pop, pop, max_hops, sign_filter, min_weight );
  const int out = hop_dist( s, a, sign_filter, min_weight )[ v ], back = hop_dist( s, v, sign_filter, min_weight )[ a ];
  return out > 0 and back > 0 and ( max_hops <= 0 or out + back <= max_hops );
}

RunStats Engine::stats() const
{
  RunStats s;
  s.t_ms = impl_->steps_done * impl_->spec.resolution_ms;
  s.spikes = impl_->spikes;
  s.checksum = impl_->checksum;
  return s;
}

void Engine::stop() { impl_->do_stop(); }

const std::vector< std::string >& modulator_names()
{
  static const std::vector< std::string > n{ "NE", "ACh", "DA" };
  return n;
}

void set_threads( int n ) { g_threads = n < 1 ? 1 : n; }

} // namespace spike
