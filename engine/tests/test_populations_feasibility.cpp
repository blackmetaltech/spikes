// Populations P1: feasibility of the two mechanisms in NEST with the cells the game has, recorded in research/populations.md.
//   (1) a pyramidal-interneuron gamma (PING) network under constant Poisson drive: a population rhythm of 30 to 80 Hz with sparse, irregular pyramidal firing;
//       the rhythm goes when the excitatory-to-inhibitory or the inhibitory-to-excitatory connection is cut.
//   (2) a coincidence detector: a leaky cell fed by N trains of the same mean rate answers synchronous input and stays silent on asynchronous input.
// The numbers are generous bounds around what was measured (the measured values are printed). This is a feasibility check, not a level's check.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "check.h"
#include "nlohmann/json.hpp"
#include "spike/engine.h"
#include "spike/populations.h"

using nlohmann::json;
using namespace spike;

namespace
{
struct Ping
{
  int ne = 800, ni = 200;
  double w_ei = 6.0, w_ie = 8.0, w_ii = 5.0;   // nS
  double drive_e = 6.0, drive_i = 3.0;         // nS per input spike
  double rate_ext = 1500.0;                    // Hz, constant, every cell has its own train
  uint64_t seed = 7;
};

json ping_circuit( const Ping& p )
{
  json cell = { { "model", "iaf_cond_exp" }, { "params", { { "C_m", 250.0 }, { "g_L", 25.0 }, { "E_L", -70.0 }, { "V_th", -50.0 }, { "V_reset", -60.0 }, { "t_ref", 2.0 }, { "E_ex", 0.0 }, { "E_in", -80.0 },
                                                          { "tau_syn_ex", 2.0 }, { "tau_syn_in", 8.0 }, { "V_m", -65.0 } } } };
  json e = cell, i = cell;
  e[ "id" ] = "E";
  e[ "n" ] = p.ne;
  i[ "id" ] = "I";
  i[ "n" ] = p.ni;
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", p.seed } };
  c[ "populations" ] = json::array( { e, i } );
  auto proj = [ & ]( const char* pre, const char* post, int indegree, double w ) {
    return json{ { "pre", pre }, { "post", post }, { "rule", "fixed_indegree" }, { "indegree", indegree }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } };
  };
  json pr = json::array();
  if ( p.w_ei != 0 )
    pr.push_back( proj( "E", "I", static_cast< int >( 0.2 * p.ne ), p.w_ei ) );
  if ( p.w_ie != 0 )
    pr.push_back( proj( "I", "E", static_cast< int >( 0.2 * p.ni ), -p.w_ie ) );
  pr.push_back( proj( "I", "I", static_cast< int >( 0.2 * p.ni ), -p.w_ii ) );
  c[ "projections" ] = pr;
  c[ "inputs" ] = json::array( { { { "name", "xe" }, { "kind", "poisson" }, { "targets", json::array( { "E" } ) }, { "weight", p.drive_e }, { "value", p.rate_ext } },
                                 { { "name", "xi" }, { "kind", "poisson" }, { "targets", json::array( { "I" } ) }, { "weight", p.drive_i }, { "value", p.rate_ext } } } );
  c[ "outputs" ] = json::array( { { { "name", "lfp" }, { "kind", "lfp_proxy" }, { "neurons", json::array( { "E" } ) } } } );
  return c;
}

struct PingResult
{
  double rate_e = 0, rate_i = 0, peak_hz = 0, prominence = 0, cv = 0, plv_e = 0, plv_i = 0, phase_e = 0, phase_i = 0, silent = 0;
  double wall_s = 0;   // wall time of the whole run (load, 4.5 s of model time, analysis)
  bool ok = false;
};

// 4.5 s; the first 0.5 s is dropped
PingResult run_ping( const Ping& p )
{
  PingResult r;
  const auto wall0 = std::chrono::steady_clock::now();
  Engine eng;
  if ( not eng.load( ping_circuit( p ).dump() ) )
  {
    std::printf( "  load error: %s\n", eng.error().c_str() );
    return r;
  }
  const double T = 4500.0, t0 = 500.0;
  eng.step( T );
  if ( not eng.last_step_ok() )
  {
    std::printf( "  step error: %s\n", eng.error().c_str() );
    return r;
  }
  std::vector< double > te, ti;
  std::vector< std::vector< double > > per( static_cast< size_t >( p.ne ) );
  for ( const Spike& s : eng.drain_spikes() )
  {
    if ( s.t_ms < t0 )
      continue;
    if ( s.neuron < p.ne )
    {
      te.push_back( s.t_ms );
      per[ static_cast< size_t >( s.neuron ) ].push_back( s.t_ms );
    }
    else
      ti.push_back( s.t_ms );
  }
  const double dur = ( T - t0 ) / 1000.0;
  r.rate_e = static_cast< double >( te.size() ) / ( p.ne * dur );
  r.rate_i = static_cast< double >( ti.size() ) / ( p.ni * dur );
  auto rate = populations::population_rate( te, p.ne, t0, T, 1.0 );
  auto spec = populations::welch_spectrum( rate, 1000.0, 512 );
  r.peak_hz = populations::peak_frequency( spec, 15, 150 );
  std::vector< double > pw;
  double pk = 0;
  for ( size_t k = 0; k < spec.freq_hz.size(); ++k )
  {
    if ( spec.freq_hz[ k ] >= 2 and spec.freq_hz[ k ] <= 150 )
      pw.push_back( spec.power[ k ] );
    if ( spec.freq_hz[ k ] == r.peak_hz )
      pk = spec.power[ k ];
  }
  std::sort( pw.begin(), pw.end() );
  r.prominence = pw.empty() ? 0 : pk / pw[ pw.size() / 2 ];   // peak power over the median power of 2 to 150 Hz
  double cvs = 0;
  int nc = 0;
  for ( size_t c = 0; c < per.size(); ++c )
  {
    const auto& v = per[ c ];
    if ( v.empty() )
      r.silent += 1;
    if ( v.size() < 6 )
      continue;
    double m = 0, var = 0;
    for ( size_t i = 1; i < v.size(); ++i )
      m += v[ i ] - v[ i - 1 ];
    m /= static_cast< double >( v.size() - 1 );
    for ( size_t i = 1; i < v.size(); ++i )
      var += ( v[ i ] - v[ i - 1 ] - m ) * ( v[ i ] - v[ i - 1 ] - m );
    var /= static_cast< double >( v.size() - 1 );
    cvs += std::sqrt( var ) / m;
    ++nc;
  }
  r.cv = nc ? cvs / nc : -1;
  // phase of the rhythm from the engine's lfp_proxy rate, zero-lag (offline), against the spikes of each population
  auto tr = eng.drain_lfp( "lfp" );
  auto ph = populations::analytic_phase( tr.rate, 1000.0, 30.0, 80.0 );
  std::vector< double > ph2( ph.begin() + 500, ph.end() - 100 );
  auto he = populations::spike_phase_histogram( te, ph2, t0, 1.0, 12 );
  auto hi = populations::spike_phase_histogram( ti, ph2, t0, 1.0, 12 );
  r.plv_e = he.plv;
  r.plv_i = hi.plv;
  r.phase_e = he.mean_phase;
  r.phase_i = hi.mean_phase;
  r.wall_s = std::chrono::duration< double >( std::chrono::steady_clock::now() - wall0 ).count();
  r.ok = true;
  return r;
}

void test_ping()
{
  Ping base;
  std::vector< PingResult > runs;
  for ( uint64_t seed : { 7, 11, 12, 13, 14 } )
  {
    Ping p = base;
    p.seed = seed;
    PingResult r = run_ping( p );
    CHECK( r.ok );
    std::printf( "  PING seed %2d: E %.2f Hz, I %.1f Hz, peak %.1f Hz, prominence %.0f, CV %.2f, silent E cells %.0f, spike-phase PLV E %.2f (mean phase %.2f) I %.2f (%.2f), wall %.1f s\n", static_cast< int >( seed ), r.rate_e,
                 r.rate_i, r.peak_hz, r.prominence, r.cv, r.silent, r.plv_e, r.phase_e, r.plv_i, r.phase_i, r.wall_s );
    runs.push_back( r );
  }
  for ( const PingResult& r : runs )
  {
    CHECK( r.peak_hz >= 30.0 and r.peak_hz <= 80.0 );    // a rhythm in the gamma band under constant drive
    CHECK( r.prominence > 30.0 );                         // and a clear one
    CHECK( r.rate_e >= 1.0 and r.rate_e <= 10.0 );        // sparse: a few spikes a second per pyramidal cell
    CHECK( r.peak_hz / r.rate_e >= 3.0 );                 // the rhythm is several times faster than a cell fires
    CHECK( r.cv > 0.6 );                                  // irregular
    CHECK( r.silent < 0.02 * base.ne );                   // almost every cell takes part
    CHECK( r.plv_e > 0.5 and std::fabs( r.phase_e ) < std::fabs( r.phase_i ) + 1e-9 );   // pyramidal spikes at the peak, interneuron spikes after them
  }
  // lesions: without the excitatory drive of the interneurons, or without their inhibition of the pyramidal cells, the rhythm is gone and the pyramidal cells fire fast and tonically
  {
    Ping p = base;
    p.w_ei = 0;
    PingResult r = run_ping( p );
    std::printf( "  lesion E->I cut: E %.1f Hz, I %.1f Hz, peak %.1f Hz, prominence %.1f\n", r.rate_e, r.rate_i, r.peak_hz, r.prominence );
    CHECK( r.prominence < 8.0 and r.rate_e > 20.0 );
  }
  {
    Ping p = base;
    p.w_ie = 0;
    PingResult r = run_ping( p );
    std::printf( "  lesion I->E cut: E %.1f Hz, I %.1f Hz, peak %.1f Hz, prominence %.1f\n", r.rate_e, r.rate_i, r.peak_hz, r.prominence );
    CHECK( r.prominence < 8.0 and r.rate_e > 20.0 );
  }
}

// ---- coincidence detector -------------------------------------------------------------------------------------------------------------------------------
// N parrot neurons relay the trains of a sync_poisson input onto one iaf_psc_exp cell. The weight is set so that the mean input depolarises the cell by `depol` mV
// whatever its membrane time constant (the threshold is 15 mV above rest): the mean drive is the same for every synchrony, only the arrival pattern differs.
double detector_rate( double tau_m, double depol, double eps, double jitter, uint64_t seed, double T, double* rate_in )
{
  const int N = 100;
  const double r = 20.0, tsyn = 2.0, cm = 250.0;
  const double w = depol * cm * 1000.0 / ( N * r * tsyn * tau_m );
  json cell = { { "id", "D" }, { "model", "iaf_psc_exp" }, { "n", 1 }, { "params", { { "C_m", cm }, { "tau_m", tau_m }, { "tau_syn_ex", tsyn }, { "E_L", -70.0 }, { "V_th", -55.0 }, { "V_reset", -70.0 }, { "t_ref", 2.0 }, { "V_m", -70.0 } } } };
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", seed } };
  c[ "populations" ] = json::array( { { { "id", "S" }, { "model", "parrot_neuron" }, { "n", N } }, cell } );
  c[ "projections" ] = json::array( { { { "pre", "S" }, { "post", "D" }, { "rule", "all_to_all" }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } } } );
  json in = { { "name", "sy" }, { "kind", "sync_poisson" }, { "targets", json::array( { "S" } ) }, { "weight", 1.0 }, { "base_hz", r }, { "value", eps } };
  if ( jitter > 0 )
    in[ "jitter_ms" ] = jitter;
  c[ "inputs" ] = json::array( { in } );
  c[ "outputs" ] = json::array( { { { "name", "d" }, { "kind", "rate" }, { "neurons", json::array( { "D" } ) } }, { { "name", "s" }, { "kind", "rate" }, { "neurons", json::array( { "S" } ) } } } );
  Engine e;
  if ( not e.load( c.dump() ) )
  {
    std::printf( "  load error: %s\n", e.error().c_str() );
    return -1;
  }
  e.step( T );
  CHECK_MSG( e.last_step_ok(), e.error() );
  *rate_in = e.output_count( "s" ) * 1000.0 / ( N * T );
  return e.output_count( "d" ) * 1000.0 / T;
}

double mean_detector( double tau_m, double depol, double eps, double jitter, double* in_rate )
{
  double sum = 0, in = 0;
  const int seeds = 3;
  for ( int k = 0; k < seeds; ++k )
  {
    double rin = 0;
    sum += detector_rate( tau_m, depol, eps, jitter, 20 + k, 10000.0, &rin );
    in += rin;
  }
  *in_rate = in / seeds;
  return sum / seeds;
}

void test_detector()
{
  double in_a = 0, in_s = 0, in_j = 0;
  const double asy = mean_detector( 10.0, 8.0, 0.0, 0.0, &in_a );
  const double syn = mean_detector( 10.0, 8.0, 0.1, 0.0, &in_s );
  const double jit = mean_detector( 10.0, 8.0, 0.1, 2.0, &in_j );
  std::printf( "  detector tau_m 10 ms, mean depolarisation 8 mV of 15: async %.2f Hz (input %.1f Hz/train), synchrony 0.1 %.2f Hz (input %.1f), same with a 2 ms jitter %.2f Hz\n", asy, in_a, syn, in_s, jit );
  CHECK( std::fabs( in_a - in_s ) < 0.05 * in_a and std::fabs( in_a - in_j ) < 0.05 * in_a );   // matched mean input rate
  CHECK( asy < 0.2 );                                                                            // silent on asynchronous input
  CHECK( syn > 3.0 );                                                                            // answers synchronous input
  CHECK( jit < syn );                                                                            // the answer needs the spikes to be close in time
  // the same input pair for slower cells (the mean depolarisation is kept at 8 mV): the answer to synchrony falls with the membrane time constant
  double prev = 1e9;
  for ( double tm : { 5.0, 10.0, 20.0, 50.0, 100.0 } )
  {
    double ia = 0, is = 0;
    const double a = mean_detector( tm, 8.0, 0.0, 0.0, &ia ), s = mean_detector( tm, 8.0, 0.1, 0.0, &is );
    std::printf( "  tau_m %5.0f ms: async %.2f Hz, synchrony 0.1: %.2f Hz\n", tm, a, s );
    CHECK( s <= prev + 0.5 );
    prev = s;
  }
  // a cell whose mean drive alone is near threshold (14 mV of 15) fires on asynchronous input too: the answer to synchrony is only a factor of about two
  double ia = 0, is = 0;
  const double a14 = mean_detector( 10.0, 14.0, 0.0, 0.0, &ia ), s14 = mean_detector( 10.0, 14.0, 0.1, 0.0, &is );
  std::printf( "  mean-driven cell (tau_m 10 ms, 14 mV): async %.1f Hz, synchrony 0.1: %.1f Hz, ratio %.1f\n", a14, s14, a14 > 0 ? s14 / a14 : 0.0 );
  CHECK( a14 > 5.0 and s14 / a14 < 3.0 );
}
} // namespace

int main()
{
  test_ping();
  test_detector();
  return chk::finish( "test_populations_feasibility" );
}
