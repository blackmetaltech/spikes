// Populations P2: feasibility of a spiking decision network in NEST with the cells the game has, recorded in research/populations.md section 6.3.
// Two pools of excitatory cells that excite themselves, one pool of interneurons that both pools drive and that inhibits both, an `evidence_poisson` input
// (pool A gets stream A, pool B stream B, nothing crosses). Trials: an inhibitory reset, a silent gap, then the evidence for a fixed time; the pool that holds above a bound
// first has committed. The program prints the psychometric curve (accuracy and the share of trials that commit), the reaction time at each coherence and the wall time.
//   test_decision_feasibility                 the documented configuration, with bounds (the CTest)
//   test_decision_feasibility key=value ...   exploration (no bounds): any field of Net / Trial below
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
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
struct Net
{
  int n = 40, ni = 20;                 // cells per decision pool, interneurons
  double w_self = 0.0, p_self = 0.5;   // self-excitation: nS, connection probability inside a pool
  double w_ei = 0.0, w_ie = 0.0;       // pool -> interneurons (nS), interneurons -> pools (nS, magnitude)
  double p_ei = 0.5, p_ie = 0.5;
  double w_in = 0.0, base_hz = 40;     // evidence weight (nS) and base rate
  double tau_ex = 20.0;                // excitatory synaptic time constant (ms)
  double w_cross = 0.0;                // a direct inhibitory A <-> B connection (a comparator the level must refuse); not used by the reference
  double seed = 7;
};

json circuit( const Net& p )
{
  auto cell = [ & ]( const char* id, int n, double tau_ex ) {
    return json{ { "id", id }, { "n", n }, { "model", "iaf_cond_exp" },
      { "params", { { "C_m", 250.0 }, { "g_L", 25.0 }, { "E_L", -70.0 }, { "V_th", -50.0 }, { "V_reset", -60.0 }, { "t_ref", 2.0 }, { "E_ex", 0.0 }, { "E_in", -80.0 }, { "tau_syn_ex", tau_ex }, { "tau_syn_in", 8.0 }, { "V_m", -70.0 } } } };
  };
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", static_cast< uint64_t >( p.seed ) } };
  c[ "populations" ] = json::array( { cell( "A", p.n, p.tau_ex ), cell( "B", p.n, p.tau_ex ), cell( "I", p.ni, 5.0 ) } );
  auto proj = [ & ]( const char* pre, const char* post, double prob, double w ) {
    return json{ { "pre", pre }, { "post", post }, { "rule", "pairwise_bernoulli" }, { "p", prob }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } };
  };
  json pr = json::array();
  if ( p.w_self != 0 ) { pr.push_back( proj( "A", "A", p.p_self, p.w_self ) ); pr.push_back( proj( "B", "B", p.p_self, p.w_self ) ); }
  if ( p.w_ei != 0 ) { pr.push_back( proj( "A", "I", p.p_ei, p.w_ei ) ); pr.push_back( proj( "B", "I", p.p_ei, p.w_ei ) ); }
  if ( p.w_ie != 0 ) { pr.push_back( proj( "I", "A", p.p_ie, -p.w_ie ) ); pr.push_back( proj( "I", "B", p.p_ie, -p.w_ie ) ); }
  if ( p.w_cross != 0 ) { pr.push_back( proj( "A", "B", p.p_ie, -p.w_cross ) ); pr.push_back( proj( "B", "A", p.p_ie, -p.w_cross ) ); }
  c[ "projections" ] = pr;
  c[ "inputs" ] = json::array( { { { "name", "evidence" }, { "kind", "evidence_poisson" }, { "targets", json::array( { "A" } ) }, { "targets_b", json::array( { "B" } ) }, { "weight", p.w_in }, { "value", 0.0 }, { "base_hz", p.base_hz } } } );
  c[ "outputs" ] = json::array( { { { "name", "a" }, { "kind", "rate" }, { "neurons", json::array( { "A" } ) } }, { { "name", "b" }, { "kind", "rate" }, { "neurons", json::array( { "B" } ) } } } );
  return c;
}

struct Trial
{
  double reset_ms = 80, reset_i = -800, gap_ms = 70, stim_ms = 600;
  double bin_ms = 20, bound_hz = 20, hold_ms = 60;
  int reps = 12;                         // trials per coherence
  std::vector< double > coh = { 0.0, 0.04, 0.12, 0.3, 0.7 };
};

struct Row
{
  double c = 0;
  int n = 0, commits = 0, correct = 0;
  double rt_sum = 0;
};

std::map< std::string, double* > g_fields;

}  // namespace

int main( int argc, char** argv )
{
  Net net;
  Trial tr;
  const std::map< std::string, double* > f = { { "n", nullptr }, { "w_self", &net.w_self }, { "p_self", &net.p_self }, { "w_ei", &net.w_ei }, { "w_ie", &net.w_ie }, { "p_ei", &net.p_ei }, { "p_ie", &net.p_ie }, { "w_in", &net.w_in },
    { "base_hz", &net.base_hz }, { "tau_ex", &net.tau_ex }, { "w_cross", &net.w_cross }, { "seed", &net.seed }, { "reset_ms", &tr.reset_ms }, { "reset_i", &tr.reset_i }, { "gap_ms", &tr.gap_ms }, { "stim_ms", &tr.stim_ms },
    { "bin_ms", &tr.bin_ms }, { "bound_hz", &tr.bound_hz }, { "hold_ms", &tr.hold_ms } };
  bool explore = false;
  for ( int k = 1; k < argc; ++k )
  {
    const std::string a = argv[ k ];
    const size_t eq = a.find( '=' );
    if ( eq == std::string::npos ) continue;
    explore = true;
    const std::string key = a.substr( 0, eq ), val = a.substr( eq + 1 );
    if ( key == "n" ) net.n = std::atoi( val.c_str() );
    else if ( key == "ni" ) net.ni = std::atoi( val.c_str() );
    else if ( key == "reps" ) tr.reps = std::atoi( val.c_str() );
    else if ( key == "coh" ) { tr.coh.clear(); size_t s = 0; while ( s < val.size() ) { size_t e = val.find( ',', s ); if ( e == std::string::npos ) e = val.size(); tr.coh.push_back( std::atof( val.substr( s, e - s ).c_str() ) ); s = e + 1; } }
    else if ( f.count( key ) && f.at( key ) ) *f.at( key ) = std::atof( val.c_str() );
    else { std::printf( "unknown key %s\n", key.c_str() ); return 2; }
  }
  if ( not explore )   // the documented configuration (research/populations.md 6.3)
  {
    net.w_self = 0.3; net.w_ei = 1.5; net.w_ie = 4.0; net.w_in = 3.0; net.tau_ex = 40.0;
  }

  const auto wall0 = std::chrono::steady_clock::now();
  Engine eng;
  if ( not eng.load( circuit( net ).dump() ) )
  {
    std::printf( "load error: %s\n", eng.error().c_str() );
    return 1;
  }
  const int ncell = 2 * net.n + net.ni;
  // trial order: every coherence `reps` times, with the sign alternating, in a seeded shuffle
  struct T { double c; int sign; };
  std::vector< T > order;
  for ( double c : tr.coh )
    for ( int r = 0; r < tr.reps; ++r ) order.push_back( { c, r % 2 == 0 ? 1 : -1 } );
  uint64_t x = 0x9E3779B97F4A7C15ULL ^ static_cast< uint64_t >( net.seed );
  for ( size_t i = order.size(); i > 1; --i ) { x ^= x << 13; x ^= x >> 7; x ^= x << 17; std::swap( order[ i - 1 ], order[ x % i ] ); }

  std::map< double, Row > rows;
  std::map< double, std::vector< double > > ramp_a, ramp_l;   // mean rate of the pool that gets the stronger stream, and of the other, per bin, per coherence
  double t_ms = 0;
  const int nb = static_cast< int >( tr.stim_ms / tr.bin_ms );
  int ties = 0, bothhigh = 0;
  for ( const T& t : order )
  {
    // reset: a hyperpolarising current on every cell, evidence off
    eng.set_input_param( "evidence", "base_hz", 0.0 );
    for ( int k = 0; k < ncell; ++k ) eng.set_neuron_param( k, "I_e", tr.reset_i );
    eng.step( tr.reset_ms );
    for ( int k = 0; k < ncell; ++k ) eng.set_neuron_param( k, "I_e", 0.0 );
    eng.step( tr.gap_ms );
    eng.drain_spikes();
    t_ms += tr.reset_ms + tr.gap_ms;
    eng.set_input_param( "evidence", "base_hz", net.base_hz );
    eng.set_input_param( "evidence", "sign", t.sign );
    eng.set_input_param( "evidence", "coherence", t.c );
    eng.step( tr.stim_ms );
    if ( not eng.last_step_ok() ) { std::printf( "step error %s\n", eng.error().c_str() ); return 1; }
    std::vector< double > sa, sb;
    for ( const Spike& s : eng.drain_spikes() )
    {
      if ( s.neuron < net.n ) sa.push_back( s.t_ms - t_ms );
      else if ( s.neuron < 2 * net.n ) sb.push_back( s.t_ms - t_ms );
    }
    t_ms += tr.stim_ms;
    const auto ra = populations::population_rate( sa, net.n, 0, tr.stim_ms, tr.bin_ms ), rb = populations::population_rate( sb, net.n, 0, tr.stim_ms, tr.bin_ms );
    const double ca = populations::commit_time( ra, tr.bin_ms, tr.bound_hz, tr.hold_ms ), cb = populations::commit_time( rb, tr.bin_ms, tr.bound_hz, tr.hold_ms );
    Row& row = rows[ t.c ];
    row.c = t.c;
    ++row.n;
    if ( ca >= 0 or cb >= 0 )
    {
      ++row.commits;
      const bool a_first = ca >= 0 and ( cb < 0 or ca < cb );
      if ( ca >= 0 and cb >= 0 and ca == cb ) ++ties;
      if ( ca >= 0 and cb >= 0 ) ++bothhigh;
      const double rt = a_first ? ca : cb;
      row.rt_sum += rt;
      const bool a_right = t.sign > 0;   // stream A is the stronger one when sign > 0
      if ( t.c > 0 and a_first == a_right ) ++row.correct;
      if ( t.c == 0 and a_first ) ++row.correct;   // for c = 0: the count of A choices
    }
    auto& v = ramp_a[ t.c ];
    if ( v.empty() ) v.assign( static_cast< size_t >( nb ), 0.0 );
    const bool a_right = t.sign > 0 or t.c == 0;
    auto& vl = ramp_l[ t.c ];
    if ( vl.empty() ) vl.assign( static_cast< size_t >( nb ), 0.0 );
    for ( int b = 0; b < nb; ++b )
    {
      v[ static_cast< size_t >( b ) ] += ( a_right ? ra : rb )[ static_cast< size_t >( b ) ];
      vl[ static_cast< size_t >( b ) ] += ( a_right ? rb : ra )[ static_cast< size_t >( b ) ];
    }
  }
  const double wall = std::chrono::duration< double >( std::chrono::steady_clock::now() - wall0 ).count();
  std::printf( "trials %zu, model time %.1f s, wall %.2f s (%d cells); both pools above the bound at once in %d trials\n", order.size(), t_ms / 1000.0, wall, ncell, bothhigh );
  std::printf( "%6s %4s %8s %10s %9s\n", "coh", "n", "commit", "correct", "rt_ms" );
  for ( auto& [ c, r ] : rows )
    std::printf( "%6.2f %4d %8.2f %10.2f %9.0f%s\n", c, r.n, static_cast< double >( r.commits ) / r.n, r.commits ? static_cast< double >( r.correct ) / r.commits : 0.0, r.commits ? r.rt_sum / r.commits : -1.0, c == 0 ? "   (share of A choices)" : "" );
  std::printf( "pool rate of the pool that gets the stronger stream (Hz, per %g ms bin), by coherence:\n", tr.bin_ms );
  for ( auto& [ c, v ] : ramp_a )
  {
    std::printf( "%5.2f:", c );
    for ( size_t b = 0; b < v.size(); b += 2 ) std::printf( " %4.1f", v[ b ] / rows[ c ].n );
    std::printf( "\n  oth:" );
    for ( size_t b = 0; b < v.size(); b += 2 ) std::printf( " %4.1f", ramp_l[ c ][ b ] / rows[ c ].n );
    std::printf( "\n" );
  }
  if ( explore ) return 0;
  // bounds around what was measured (research/populations.md 6.3)
  const Row &hi = rows.at( 0.7 ), &lo = rows.at( 0.04 ), &mid = rows.at( 0.3 );
  CHECK_MSG( hi.commits >= hi.n - 1, "strong evidence: the pools commit" );
  CHECK_MSG( hi.commits > 0 && static_cast< double >( hi.correct ) / hi.commits >= 0.9, "strong evidence: accuracy" );
  CHECK_MSG( mid.commits >= mid.n - 1 && static_cast< double >( mid.correct ) / std::max( 1, mid.commits ) >= 0.9, "clear evidence: commit and accuracy" );
  CHECK_MSG( lo.commits >= 2 && hi.commits >= 2 && lo.rt_sum / lo.commits >= 2.0 * hi.rt_sum / hi.commits, "weak evidence takes at least twice as long as strong evidence" );
  CHECK_MSG( rows.at( 0.0 ).commits >= rows.at( 0.0 ).n / 2, "no evidence: the pools still commit in at least half of the trials" );
  CHECK_MSG( wall < 30.0, "wall time" );
  return chk::finish( "test_decision_feasibility" );
}
