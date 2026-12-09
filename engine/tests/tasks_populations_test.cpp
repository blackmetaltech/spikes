// The Populations chapter (docs/superpowers/specs/2026-12-09-populations-design.md, research/populations.md): p_accumulate, p_decide, p_gamma, p_coincide, p_gate and the cases dx_p_decide and dx_p_gamma.
//
//   tasks_populations_test                       the CTest
//   tasks_populations_test run <task> <circuit.json> [seeds=1,2,3] [mode=standard] [quick]   tuning aid: score one circuit, print parts and verdict
//
// Per level: the v0.3 contract (level kind, chapter, concepts that exist in the game's glossary, three hint tiers, a notebook entry with a DOI, a default model, a recipe, a quick episode no longer than
// the full one), the honesty contract (no digit in any verdict or hint of tiers 1-3), the reference passes seeds 1-5 and 101-105 in guided, standard and researcher mode (p_decide: the quick episode on
// every seed, the full one on some, the whole 35 seeds x 3 modes are in tasks_heldout_test and tasks_quick_full_test; p_gamma likewise: its full episode is 3.5 s of a thousand-cell-class network), the quick and the full episode agree, it is deterministic, a circuit with every
// weight 0 and the empty bench fail. The reference leaves nothing between trials: no spike in the last 30 ms of every silent gap. The cheap circuits that must fail are in cheap_rows_p.inc.
#include <chrono>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include <tuple>
#include "check.h"
#include "nlohmann/json.hpp"
#include "spike/populations.h"
#include "spike/task.h"

using nlohmann::json;
using namespace spike;

namespace
{
struct Result
{
  Score score;
  bool loaded = false;
  std::string error;
  double wall_s = 0;
};
std::set< std::string > g_text;

Result run_circuit( const std::string& id, const json& circuit_in, uint64_t seed, const std::string& mode = "standard", bool quick = false )
{
  Result r;
  const auto t0 = std::chrono::steady_clock::now();
  Engine e;
  json c = circuit_in;
  c[ "seed" ] = 1000 * seed + circuit_in.value( "seed", 1 );
  r.loaded = e.load( c.dump() );
  if ( !r.loaded )
  {
    r.error = e.error();
    return r;
  }
  auto t = make_task( id );
  t->set_mode( mode );
  t->set_quick( quick );
  t->reset( seed );
  const long steps = static_cast< long >( quick ? t->quick_duration_ms() : t->duration_ms() );
  for ( long s = 0; s < steps; ++s ) t->step( e, 1.0 );
  r.score = t->score();
  g_text.insert( r.score.verdict );
  for ( const auto& h : t->hints() )
    if ( h.tier <= 3 ) g_text.insert( h.text );
  r.wall_s = std::chrono::duration< double >( std::chrono::steady_clock::now() - t0 ).count();
  return r;
}
json load_circuit( const std::string& id )
{
  const std::string path = std::string( SPIKE_SOURCE_DIR ) + "/circuits/" + reference_circuit( id );
  const std::string txt = chk::slurp( path );
  CHECK_MSG( !txt.empty(), "cannot read " + path );
  return txt.empty() ? json::object() : json::parse( txt );
}
bool has_digit( const std::string& s )
{
  for ( char ch : s )
    if ( std::isdigit( static_cast< unsigned char >( ch ) ) ) return true;
  return false;
}
std::set< std::string > glossary_ids()
{
  std::set< std::string > ids;
  const std::string g = chk::slurp( std::string( SPIKE_SOURCE_DIR ) + "/godot/game/campaign.gd" );
  const size_t a = g.find( "const CONCEPTS := {" ), b = g.find( "static var pending_variant" );
  if ( a == std::string::npos || b == std::string::npos ) return ids;
  for ( size_t i = a; i < b; )
  {
    const size_t nl = g.find( '\n', i );
    const std::string line = g.substr( i, nl == std::string::npos ? std::string::npos : nl - i );
    if ( line.size() > 3 && line[ 0 ] == '\t' && line[ 1 ] == '"' )
    {
      const size_t q = line.find( '"', 2 );
      if ( q != std::string::npos && line.compare( q, 4, "\": [" ) == 0 ) ids.insert( line.substr( 2, q - 2 ) );
    }
    if ( nl == std::string::npos ) break;
    i = nl + 1;
  }
  return ids;
}

struct Level
{
  const char* id;
  const char* kind;
  const char* view;          // the body view of the chapter that draws the level
  const char* sensor;        // the first sensor and its input kind
  const char* sensor_kind;
  size_t motors;
  bool trials;               // a trial world (pop_trials.h): reset and gap, readouts r<i>_*
  bool heavy;                // the full episode is slow: the quick one on most seeds here (all 35 seeds in tasks_heldout_test)
  int max_ms;                // longest allowed micro episode
  size_t sensors = 1;        // how many sensors the level has (p_gate: three rhythm inputs)
};
const Level kLevels[] = { { "p_accumulate", "micro", "pools", "evidence", "evidence_poisson", 2, true, false, 5000 }, { "p_decide", "task", "pools", "evidence", "evidence_poisson", 2, true, true, 0 },
  { "p_gamma", "micro", "lfp", "drive", "poisson", 2, false, true, 5000 },
  // p_coincide: six epochs of 1.5 s. A synchronous input has fewer independent events, so its mean rate scatters by about 1 / sqrt(events) (6 percent over 2.8 s): shorter epochs would make the matched-rate check fail on the stimulus.
  { "p_coincide", "micro", "sync", "spikes", "sync_poisson", 2, false, false, 10000 },
  // p_gate: six epochs of 2.5 s (a task: no limit on the length); the quick episode is the full one (a phase swap needs its three epochs on each side)
  { "p_gate", "task", "gate", "sa", "sinusoidal_poisson", 1, false, false, 0, 3 } };

void contract( const Level& L, const std::set< std::string >& gloss )
{
  auto t = make_task( L.id );
  CHECK_MSG( t != nullptr, std::string( "unknown task " ) + L.id );
  if ( !t ) return;
  CHECK_MSG( t->chapter() == "populations" && t->view() == L.view, std::string( L.id ) + ": chapter and view" );
  CHECK_MSG( t->level_kind() == L.kind, std::string( L.id ) + ": level_kind " + t->level_kind() );
  CHECK_MSG( !t->title().empty() && !t->brief().empty(), std::string( L.id ) + ": title and brief" );
  CHECK_MSG( t->quick_duration_ms() <= t->duration_ms() + 1e-9 && t->quick_duration_ms() > 0, std::string( L.id ) + ": quick episode" );
  CHECK_MSG( !t->notebook().title.empty() && !t->notebook().text.empty() && t->notebook().citation.find( "doi:10." ) != std::string::npos, std::string( L.id ) + ": notebook with a DOI" );
  for ( const auto& c : t->concepts_new() ) CHECK_MSG( gloss.count( c ), std::string( L.id ) + ": concept '" + c + "' is not in the glossary (godot/game/campaign.gd)" );
  for ( const auto& c : t->concepts_used() ) CHECK_MSG( gloss.count( c ), std::string( L.id ) + ": concept '" + c + "' is not in the glossary" );
  const auto h = t->hints();
  CHECK_MSG( h.size() >= 3 && h[ 0 ].tier == 1 && h[ 1 ].tier == 2 && h[ 2 ].tier == 3, std::string( L.id ) + ": three hint tiers" );
  CHECK_MSG( !t->default_model().empty() && !t->recipe().empty() && has_digit( t->recipe() ), std::string( L.id ) + ": default model and a recipe with the numbers" );
  CHECK_MSG( t->on_spine(), std::string( L.id ) + ": on the spine" );
  CHECK_MSG( t->sensor_channels().size() == L.sensors && t->motor_channels().size() == L.motors, std::string( L.id ) + ": channels" );
  CHECK_MSG( t->channel_kinds().count( L.sensor ) && t->channel_kinds().at( L.sensor ).kind == L.sensor_kind, std::string( L.id ) + ": the sensor is a " + L.sensor_kind + " input" );
  CHECK_MSG( !t->metrics().empty(), std::string( L.id ) + ": a quality metric" );
  if ( std::string( L.kind ) == "micro" ) CHECK_MSG( t->duration_ms() <= L.max_ms && t->concepts_new().size() == 1, std::string( L.id ) + ": micro episode within its limit, one new concept" );
}

/// The spikes of the last 30 ms of every gap: the reset and the silence must have cleared the pools.
int gap_spikes( const json& circuit, const std::string& id, uint64_t seed )
{
  Engine e;
  json c = circuit;
  c[ "seed" ] = 1000 * seed + circuit.value( "seed", 1 );
  if ( !e.load( c.dump() ) ) return -1;
  auto t = make_task( id );
  t->set_quick( true );
  t->reset( seed );
  const long steps = static_cast< long >( t->quick_duration_ms() );
  int n = 0;
  for ( long s = 0; s < steps; ++s )
  {
    t->step( e, 1.0 );
    const double local = std::fmod( static_cast< double >( s ), 750.0 );
    for ( const auto& sp : e.drain_spikes() )
      if ( sp.neuron < e.neuron_count() && local >= 120.0 && local < 150.0 ) ++n;
    (void)local;
  }
  return n;
}
}  // namespace

int main( int argc, char** argv )
{
  std::setvbuf( stdout, nullptr, _IONBF, 0 );
  if ( argc >= 4 && std::string( argv[ 1 ] ) == "run" )
  {
    const json c = json::parse( chk::slurp( argv[ 3 ] ) );
    std::stringstream ss( argc > 4 ? argv[ 4 ] : "1,2,3" );
    const std::string mode = argc > 5 ? argv[ 5 ] : "standard";
    const bool quick = argc > 6 && std::string( argv[ 6 ] ) == "quick";
    for ( std::string tok; std::getline( ss, tok, ',' ); )
    {
      Result r = run_circuit( argv[ 2 ], c, std::stoull( tok ), mode, quick );
      std::printf( "seed %s value %5.1f %s |", tok.c_str(), r.score.value, r.score.passed ? "PASS" : "fail" );
      for ( auto& [ k, v ] : r.score.parts ) std::printf( " %s=%.3g", k.c_str(), v );
      std::printf( "\n  %s\n", r.score.verdict.c_str() );
    }
    return 0;
  }

  const auto gloss = glossary_ids();
  CHECK_MSG( gloss.count( "accumulation" ) && gloss.count( "decision_network" ) && gloss.count( "gamma_loop" ) && gloss.count( "coincidence" ) && gloss.count( "phase_gating" ), "the glossary lacks the Populations concepts" );
  const auto ids = task_ids();
  auto pos = [ & ]( const std::string& id ) { return std::find( ids.begin(), ids.end(), id ) - ids.begin(); };
  CHECK( pos( "t_decode" ) < pos( "p_accumulate" ) && pos( "p_accumulate" ) < pos( "p_decide" ) && pos( "p_decide" ) < pos( "dx_p_decide" ) && pos( "dx_p_decide" ) < pos( "p_gamma" ) && pos( "p_gamma" ) < pos( "p_coincide" ) && pos( "p_coincide" ) < pos( "dx_p_gamma" ) && pos( "p_coincide" ) < pos( "p_gate" ) );
  for ( auto [ dx_id, parent ] : { std::pair< const char*, const char* >{ "dx_p_decide", "p_decide" }, { "dx_p_gamma", "p_gamma" } } )
  {
    auto dx = make_task( dx_id );
    CHECK_MSG( dx && dx->level_kind() == "diagnosis" && dx->parent() == parent && dx->chapter() == "populations" && !dx->on_spine(), std::string( dx_id ) + ": a diagnosis case of " + parent + " in the chapter" );
  }

  std::printf( "%-14s %6s %8s %s\n", "level", "cells", "check_s", "reference" );
  for ( const Level& L : kLevels )
  {
    contract( L, gloss );
    const json ref = load_circuit( L.id );
    int cells = 0;
    for ( auto& p : ref[ "populations" ] ) cells += p[ "n" ].get< int >();
    const bool heavy = L.heavy;
    int passes = 0, runs = 0;
    for ( const char* mode : { "guided", "standard", "researcher" } )
      for ( uint64_t seed : { 1, 2, 3, 4, 5, 101, 102, 103, 104, 105 } )
      {
        const bool quick = heavy && !( seed == 1 || seed == 101 );   // the full p_decide episode takes about 5 s (p_gamma about 3 s): two seeds per mode here, all 35 seeds in tasks_heldout_test
        Result r = run_circuit( L.id, ref, seed, mode, quick );
        CHECK_MSG( r.loaded, std::string( L.id ) + ": reference does not load: " + r.error );
        ++runs;
        passes += r.score.passed ? 1 : 0;
        CHECK_MSG( r.score.passed, std::string( L.id ) + " / " + mode + " seed " + std::to_string( seed ) + ( quick ? " quick" : " full" ) + ": the reference fails: " + r.score.verdict );
      }
    double check_s = 0;
    for ( uint64_t seed = 1; seed <= 2; ++seed )
    {
      Result q = run_circuit( L.id, ref, seed, "standard", true ), f = run_circuit( L.id, ref, seed, "standard", false );
      check_s = std::max( check_s, q.wall_s );
      CHECK_MSG( q.score.passed == f.score.passed, std::string( L.id ) + ": the quick and the full episode disagree on seed " + std::to_string( seed ) );
    }
    {
      Result a = run_circuit( L.id, ref, 3, "standard", true ), b = run_circuit( L.id, ref, 3, "standard", true );
      CHECK_MSG( a.score.value == b.score.value && a.score.parts == b.score.parts, std::string( L.id ) + ": not deterministic" );
    }
    {  // every weight 0, the empty bench
      json z = ref;
      for ( auto& p : z[ "projections" ] ) p[ "synapse" ][ "weight" ] = 0.0;
      for ( auto& i : z[ "inputs" ] ) i[ "weight" ] = 0.0;
      Result q = run_circuit( L.id, z, 1, "standard", true ), f = run_circuit( L.id, z, 1, "standard", false );
      CHECK_MSG( !q.score.passed && !f.score.passed, std::string( L.id ) + ": a circuit with every weight 0 passes" );
      json empty = ref;
      empty[ "populations" ] = json::array();
      empty[ "projections" ] = json::array();
      empty[ "inputs" ] = json::array();
      empty[ "outputs" ] = json::array();
      const Result er = run_circuit( L.id, empty, 1, "standard", true );
      if ( er.loaded ) CHECK_MSG( er.score.value == 0.0 && er.score.parts.count( "criteria_met" ) && er.score.parts.at( "criteria_met" ) == 0.0, std::string( L.id ) + ": the empty bench scores " + std::to_string( er.score.value ) );
    }
    int gap = -1;
    if ( L.trials )
    {
      gap = gap_spikes( ref, L.id, 1 );
      CHECK_MSG( gap >= 0 && gap <= 20, std::string( L.id ) + ": the pools are not cleared between trials: " + std::to_string( gap ) + " spikes in the last 30 ms of the gaps" );
    }
    std::printf( "%-14s %6d %8.2f %d/%d  (spikes in the late gaps of the quick episode: %d)\n", L.id, cells, check_s, passes, runs, gap );
    CHECK_MSG( check_s < 8.0, std::string( L.id ) + ": CHECK over 8 s" );
  }
  // the lab's readouts: every finished trial is published
  {
    Engine e;
    json c = load_circuit( "p_accumulate" );
    CHECK( e.load( c.dump() ) );
    auto t = make_task( "p_accumulate" );
    t->reset( 1 );
    for ( long s = 0; s < static_cast< long >( t->duration_ms() ); ++s ) t->step( e, 1.0 );
    const auto b = t->body();
    CHECK_MSG( b.readouts.count( "trials_done" ) && b.readouts.at( "trials_done" ) == 3.0 && b.readouts.count( "r0_choice" ) && b.readouts.count( "r0_rt" ) && b.readouts.at( "r0_c" ) > 0.5, "p_accumulate: the finished trials are published as readouts" );
  }
  // the instruments' data: p_gamma publishes the spectrum, the LFP proxy and the phase histograms; p_coincide the epochs and the correlograms
  {
    Engine e;
    CHECK( e.load( load_circuit( "p_gamma" ).dump() ) );
    auto t = make_task( "p_gamma" );
    t->set_quick( true );
    t->reset( 1 );
    for ( long k = 0; k < static_cast< long >( t->quick_duration_ms() ); ++k ) t->step( e, 1.0 );
    const auto r = t->body().readouts;
    auto g = [ & ]( const std::string& k ) { return r.count( k ) ? r.at( k ) : -1e9; };
    CHECK_MSG( g( "spec_n" ) > 60 && g( "spec_df" ) > 1.9 && g( "spec_df" ) < 2.0 && g( "lfp_n" ) == 200 && g( "lfp_dt" ) == 2.0, "p_gamma publishes the spectrum (0 to 150 Hz) and 400 ms of the LFP proxy" );
    // the spectrum's largest bin is the judge's peak
    int arg = 0;
    for ( int k = 0; k < static_cast< int >( g( "spec_n" ) ); ++k )
      if ( g( "spec_" + std::to_string( k ) ) > g( "spec_" + std::to_string( arg ) ) && k * g( "spec_df" ) >= 4.0 ) arg = k;
    CHECK_MSG( std::fabs( arg * g( "spec_df" ) - g( "peak_hz" ) ) < 0.5 && g( "peak_hz" ) >= 30.0 && g( "peak_hz" ) <= 80.0, "p_gamma: the published spectrum peaks where the judge reads the peak" );
    CHECK_MSG( g( "phe_n" ) > 1000 && g( "phi_n" ) > 1000 && g( "phi_plv" ) > 0.5 && g( "phe_plv" ) > 0.3 && g( "phe_plv" ) <= 1.0, "p_gamma: the phase histograms hold spikes and a locking value" );
    // the interneurons answer the pyramidal cells: their spikes sit later in the cycle (a mean phase further from the peak than the pyramidal cells')
    CHECK_MSG( std::fabs( g( "phi_mean" ) ) > std::fabs( g( "phe_mean" ) ), "p_gamma: the interneuron spikes sit later in the cycle than the pyramidal spikes" );
    double hist_e = 0;
    for ( int b = 0; b < 12; ++b ) hist_e += g( "phe_" + std::to_string( b ) );
    CHECK_MSG( hist_e == g( "phe_n" ), "p_gamma: the phase histogram counts the spikes it reports" );
  }
  {
    Engine e;
    CHECK( e.load( load_circuit( "p_coincide" ).dump() ) );
    auto t = make_task( "p_coincide" );
    t->reset( 3 );
    for ( long k = 0; k < static_cast< long >( t->duration_ms() ); ++k ) t->step( e, 1.0 );
    const auto r = t->body().readouts;
    auto g = [ & ]( const std::string& k ) { return r.count( k ) ? r.at( k ) : -1e9; };
    CHECK_MSG( g( "epochs_done" ) == 6 && g( "epoch_ms" ) == 1500.0 && g( "epochs_total" ) == 6, "p_coincide publishes its layout and the finished epochs" );
    int n_kind[ 3 ] = { 0, 0, 0 };
    for ( int k = 0; k < 6; ++k ) ++n_kind[ static_cast< int >( g( "ep" + std::to_string( k ) + "_cond" ) ) ];
    CHECK_MSG( n_kind[ 0 ] == 2 && n_kind[ 1 ] == 2 && n_kind[ 2 ] == 2, "p_coincide: two epochs of each kind" );
    // the correlogram of two halves of the input: a narrow peak at lag 0 for synchronous input, none for independent input, a broad low one for jittered input (the shift predictor is subtracted)
    auto centre = [ & ]( int c ) {
      const int n = static_cast< int >( g( "cc" + std::to_string( c ) + "_n" ) );
      const int mid = n / 2;
      double mid_v = 0, flank = 0;
      for ( int q = mid - 1; q <= mid + 1; ++q ) mid_v += g( "cc" + std::to_string( c ) + "_cor" + std::to_string( q ) ) / 3.0;
      for ( int q = 0; q < n; ++q )
        if ( std::abs( q - mid ) > 15 ) flank += std::fabs( g( "cc" + std::to_string( c ) + "_cor" + std::to_string( q ) ) );
      return std::pair< double, double >{ mid_v, flank / std::max( 1, n - 31 ) };
    };
    const auto a = centre( 0 ), sy = centre( 1 ), ji = centre( 2 );
    std::printf( "p_coincide correlogram, corrected centre (3 bins) against the mean far flank: independent %.2f / %.2f, synchronous %.2f / %.2f, jittered %.2f / %.2f (coincidences per epoch per bin)\n", a.first, a.second, sy.first, sy.second, ji.first, ji.second );
    CHECK_MSG( g( "cc1_n" ) == 51 && g( "cc1_trials" ) == 2 && sy.first > 8.0 * std::max( sy.second, 0.05 ), "p_coincide: the synchronous correlogram has a clear peak at lag 0" );
    CHECK_MSG( a.first < 3.0 * std::max( a.second, 0.2 ), "p_coincide: the independent correlogram has no peak at lag 0" );
    CHECK_MSG( ji.first < 0.5 * sy.first, "p_coincide: the jittered correlogram's peak is lower than the synchronous one's" );
  }
  // p_gate: the phases the player set are read from the circuit (Engine::input_param), the layout and the finished epochs are published, and the instrument's data are there
  {
    Engine e;
    CHECK( e.load( load_circuit( "p_gate" ).dump() ) );
    CHECK_MSG( e.input_param( "sa", "phase" ) == 90.0 && e.input_param( "sb", "phase" ) == 270.0 && e.input_param( "ref", "freq_hz" ) == 40.0 && e.input_param( "sa", "amplitude" ) == 100.0, "input_param reads the phases, the frequency and the depth of a rhythm input" );
    CHECK_MSG( std::isnan( e.input_param( "nope", "phase" ) ) && std::isnan( e.input_param( "sa", "weight" ) ), "input_param is NaN for an unknown input or key" );
    auto t = make_task( "p_gate" );
    t->reset( 3 );
    for ( long k = 0; k < static_cast< long >( t->duration_ms() ); ++k ) t->step( e, 1.0 );
    const auto r = t->body().readouts;
    auto g = [ & ]( const std::string& k ) { return r.count( k ) ? r.at( k ) : -1e9; };
    CHECK_MSG( g( "epochs_done" ) == 6 && g( "epoch_ms" ) == 2500.0 && g( "epochs_total" ) == 6 && g( "freq_hz" ) == 40.0 && g( "phase_a" ) == 90.0 && g( "phase_b" ) == 270.0, "p_gate publishes its layout and the phases the player set" );
    int n_set[ 2 ] = { 0, 0 }, n_msg[ 3 ] = { 0, 0, 0 };
    for ( int k = 0; k < 6; ++k )
    {
      ++n_set[ static_cast< int >( g( "ep" + std::to_string( k ) + "_setting" ) ) ];
      ++n_msg[ static_cast< int >( g( "ep" + std::to_string( k ) + "_message" ) ) ];
    }
    CHECK_MSG( n_set[ 0 ] == 3 && n_set[ 1 ] == 3 && n_msg[ 0 ] == 2 && n_msg[ 1 ] == 2 && n_msg[ 2 ] == 2, "p_gate: three epochs of each setting, two of each message" );
    CHECK_MSG( g( "gain_own_a" ) > 5.0 && g( "gain_own_b" ) < 0.35 * g( "gain_own_a" ) && g( "gain_swap_b" ) > 5.0 && g( "gain_swap_a" ) < 0.35 * g( "gain_swap_b" ), "p_gate: the published gains show the selection and its swap" );
    double hist = 0;
    for ( int b = 0; b < 12; ++b ) hist += g( "pho_" + std::to_string( b ) );
    CHECK_MSG( g( "pho_n" ) > 2000 && hist == g( "pho_n" ) && g( "pho_plv" ) > 0.3 && g( "pho_plv" ) <= 1.0, "p_gate: the receiver's spike-phase histogram holds spikes and a locking value" );
    // the receiver fires in the quiet part of the cycle, which is where the heard sender's wave peaks (phase 90 degrees peaks at -pi / 2 of the reference's coordinate, 270 at +pi / 2)
    CHECK_MSG( std::fabs( g( "pho_mean" ) ) < 2.8 && std::fabs( g( "pho_mean" ) ) > 0.3, "p_gate: the receiver's spikes sit at one phase of the reference cycle (mean " + std::to_string( g( "pho_mean" ) ) + ")" );
  }
  // p_gate reads the phases from the circuit: the reference with the two phases exchanged passes too (which sender is heard is the circuit's own choice)
  {
    json c = load_circuit( "p_gate" );
    for ( auto& i : c[ "inputs" ] )
    {
      if ( i[ "name" ] == "sa" ) i[ "phase" ] = 270.0;
      if ( i[ "name" ] == "sb" ) i[ "phase" ] = 90.0;
    }
    const Result r = run_circuit( "p_gate", c, 1, "standard", false );
    CHECK_MSG( r.score.passed && r.score.parts.at( "gain_own_b" ) > r.score.parts.at( "gain_own_a" ), "p_gate: the reference with the phases exchanged passes, and the other sender is heard: " + r.score.verdict );
  }
  // p_coincide: the generator matches the mean input rate across seeds (the level scores a floor and a ceiling at matched rates; the sync run's total rate scatters, so the match is read over seeds)
  {
    const json ref = load_circuit( "p_coincide" );
    double sum_s = 0, sum_j = 0, worst = 0;
    const int n = 10;
    for ( uint64_t seed = 1; seed <= static_cast< uint64_t >( n ); ++seed )
    {
      const Result r = run_circuit( "p_coincide", ref, seed, "standard", true );
      const double a = r.score.parts.at( "in_async_hz" ), sy = r.score.parts.at( "in_sync_hz" ), ji = r.score.parts.at( "in_jitter_hz" );
      sum_s += sy / a;
      sum_j += ji / a;
      worst = std::max( { worst, std::fabs( sy / a - 1.0 ), std::fabs( ji / a - 1.0 ) } );
    }
    std::printf( "p_coincide input rate over %d seeds: mean sync/async %.3f, jittered/async %.3f, worst single run %.0f percent off\n", n, sum_s / n, sum_j / n, 100.0 * worst );
    CHECK_MSG( std::fabs( sum_s / n - 1.0 ) < 0.05 && std::fabs( sum_j / n - 1.0 ) < 0.05, "p_coincide: the mean input rate of the synchronous and jittered epochs is not within 5 percent of the asynchronous over seeds" );
    CHECK_MSG( worst < 0.3, "p_coincide: one run's input rates differ by 30 percent or more between kinds of epoch (the level's own matched-rate tolerance)" );
  }
  // the trial layout is published, so that the lab does not hardcode it
  {
    Engine e;
    CHECK( e.load( load_circuit( "p_decide" ).dump() ) );
    auto t = make_task( "p_decide" );
    t->set_quick( true );
    t->reset( 1 );
    t->step( e, 1.0 );
    const auto b = t->body();
    CHECK_MSG( b.readouts.count( "trial_ms" ) && b.readouts.at( "trial_ms" ) == 750.0 && b.readouts.at( "reset_ms" ) == 80.0 && b.readouts.at( "gap_ms" ) == 70.0 && b.readouts.at( "stim_ms" ) == 600.0 && b.readouts.at( "bound_hz" ) == 20.0 && b.readouts.at( "bin_ms" ) == 20.0 && b.readouts.at( "hold_ms" ) == 60.0, "p_decide publishes the trial layout (trial_ms, reset_ms, gap_ms, stim_ms, bound_hz, bin_ms, hold_ms)" );
  }
  // dx_p_decide: the symptoms and the explanations in engine/src/tasks/dx_p_decide.cpp were measured on the lesioned circuits (findings 7 and 8 of the science review); this pins what they say.
  // The words: "low rates, one pool wins only with the very clearest evidence and is right" (the patient); "B wins almost every answer" (A>A); "both pools climb together to the highest rates, neither wins" with
  // silent interneurons (A>I+B>I) or with interneurons that fire hard (I>A+I>B); "A wins almost every trial" (I>A).
  {
    const json ref = load_circuit( "p_decide" );
    auto lesion = [ & ]( std::initializer_list< std::pair< const char*, const char* > > cuts ) {
      json c = ref;
      for ( auto& p : c[ "projections" ] )
        for ( const auto& [ pre, post ] : cuts )
          if ( p[ "pre" ] == pre && p[ "post" ] == post ) p[ "synapse" ][ "weight" ] = 0.0;
      return c;
    };
    auto read = [ & ]( const json& circuit, const char* pool, uint64_t seed, bool quick ) {   // the circuit scored by p_decide with motor 'a' reading `pool` (the mean rate over the trials, per cell)
      json c = circuit;
      c[ "outputs" ][ 0 ][ "neurons" ] = json::array( { { { "pop", pool } } } );
      const Result r = run_circuit( "p_decide", c, seed, "standard", quick );
      double sum = 0;
      int n = 0;
      for ( const auto& [ k, v ] : r.score.parts )
        if ( k.size() > 6 && k[ 0 ] == 'a' && k[ 1 ] == '_' && k[ 2 ] == 't' && k.compare( k.size() - 3, 3, "_hz" ) == 0 ) { sum += v; ++n; }
      return n ? sum / n : -1.0;
    };
    auto part = []( const Result& r, const char* k ) { return r.score.parts.count( k ) ? r.score.parts.at( k ) : -1e9; };
    const json patient = load_circuit( "dx_p_decide" );
    for ( auto [ seed, quick ] : { std::pair< uint64_t, bool >{ 1, true }, { 2, true }, { 101, true }, { 1, false }, { 2, false } } )
    {
      const Result r = run_circuit( "p_decide", patient, seed, "standard", quick );
      const std::string w = "patient seed " + std::to_string( seed ) + ( quick ? " quick" : " full" ) + ": ";
      CHECK_MSG( part( r, "commit_high" ) >= 0.34 && part( r, "commit_high" ) <= 0.66, w + "only some of the clear-evidence trials end in an answer" );
      CHECK_MSG( part( r, "accuracy_high" ) == part( r, "commit_high" ), w + "every answer given with clear evidence is right" );
      CHECK_MSG( part( r, "commit_weak" ) == 0.0 && part( r, "commit_faint" ) == 0.0, w + "weak and faint evidence never end in an answer" );
      CHECK_MSG( part( r, "commit_zero" ) <= 0.05, w + "no evidence never ends in an answer" );
      CHECK_MSG( part( r, "rt_low_ms" ) < 0 && part( r, "criteria_met" ) == 0.0, w + "no weak trial commits, so the 'slow' criterion is not met on the strength of an empty mean (criteria met " + std::to_string( part( r, "criteria_met" ) ) + ")" );
    }
    CHECK_MSG( read( patient, "I", 1, true ) == 0.0, "patient: the interneurons are silent" );
    CHECK_MSG( read( patient, "A", 1, true ) < 12.0, "patient: the pools stay at low rates on the average" );
    const json l_aa = lesion( { { "A", "A" } } ), l_ai = lesion( { { "A", "I" }, { "B", "I" } } ), l_ia_ib = lesion( { { "I", "A" }, { "I", "B" } } ), l_ia = lesion( { { "I", "A" } } );
    {
      const Result r = run_circuit( "p_decide", l_aa, 1, "standard", true );
      CHECK_MSG( part( r, "share_a_all" ) <= 0.2 && part( r, "commit_all" ) >= 0.4, "A>A: pool B wins almost every trial that ends in an answer, and most trials end in one (share of a " + std::to_string( part( r, "share_a_all" ) ) + ", committed " + std::to_string( part( r, "commit_all" ) ) + ")" );
    }
    {
      const Result r = run_circuit( "p_decide", l_ia, 1, "standard", true );
      CHECK_MSG( part( r, "share_a_all" ) >= 0.9 && part( r, "commit_all" ) >= 0.9, "I>A: pool A wins almost every trial (share of a " + std::to_string( part( r, "share_a_all" ) ) + ")" );
    }
    for ( const auto& [ name, c, i_silent ] : { std::tuple< const char*, json, bool >{ "A>I+B>I", l_ai, true }, { "I>A+I>B", l_ia_ib, false } } )
    {
      const Result r = run_circuit( "p_decide", c, 1, "standard", true );
      const double pools = read( c, "A", 1, true ), inter = read( c, "I", 1, true );
      CHECK_MSG( part( r, "commit_all" ) <= 0.1 && pools > 100.0, std::string( name ) + ": both pools climb together to the highest rates and neither wins (pool rate " + std::to_string( pools ) + ", committed " + std::to_string( part( r, "commit_all" ) ) + ")" );
      CHECK_MSG( i_silent ? inter == 0.0 : inter > 100.0, std::string( name ) + ( i_silent ? ": the interneurons are silent" : ": the interneurons fire hard" ) + " (rate " + std::to_string( inter ) + ")" );
    }
    auto dx = make_task( "dx_p_decide" );
    const auto ex = dx ? dx->diagnosis().explain : std::map< std::string, std::string >{};
    const std::string expl = ex.count( "A>I+B>I" ) ? ex.at( "A>I+B>I" ) : "", expl2 = ex.count( "I>A+I>B" ) ? ex.at( "I>A+I>B" ) : "";
    CHECK_MSG( !expl.empty() && !expl2.empty() && expl != expl2, "A>I+B>I and I>A+I>B have different explanations" );
  }
  // dx_p_gamma: the symptoms and the explanations in engine/src/tasks/dx_p_gamma.cpp were measured on the lesioned circuits (the table "Lesions of the shipped circuit" in docs/circuits/populations.md,
  // finding 2 of the science review of the synchrony levels); this pins what they say. The patient: pyramidal cells fast and steady (many times the healthy rate, the intervals vary less), the
  // interneurons faster still, no peak in the gamma band. I>E+I>I: the interneurons at nearly their top rate. E>I: slow interneurons, pyramidal cells still fast. I>I: the pyramidal cells nearly silent.
  {
    const json ref = load_circuit( "p_gamma" );
    auto lesion = [ & ]( std::initializer_list< std::pair< const char*, const char* > > cuts ) {
      json c = ref;
      for ( auto& p : c[ "projections" ] )
        for ( const auto& [ pre, post ] : cuts )
          if ( p[ "pre" ] == pre && p[ "post" ] == post ) p[ "synapse" ][ "weight" ] = 0.0;
      return c;
    };
    auto part = []( const Result& r, const char* k ) { return r.score.parts.count( k ) ? r.score.parts.at( k ) : -1e9; };
    const json patient = load_circuit( "dx_p_gamma" );
    for ( auto [ seed, quick ] : { std::pair< uint64_t, bool >{ 1, true }, { 2, true }, { 101, true }, { 1, false } } )
    {
      const Result h = run_circuit( "p_gamma", ref, seed, "standard", quick ), r = run_circuit( "p_gamma", patient, seed, "standard", quick );
      const std::string w = "dx_p_gamma patient seed " + std::to_string( seed ) + ( quick ? " quick" : " full" ) + ": ";
      CHECK_MSG( !( part( r, "peak_hz" ) >= 30.0 && part( r, "peak_hz" ) <= 80.0 && part( r, "prominence" ) >= 15.0 ), w + "no peak in the gamma band that stands out (peak " + std::to_string( part( r, "peak_hz" ) ) + " Hz, prominence " + std::to_string( part( r, "prominence" ) ) + ")" );
      CHECK_MSG( part( r, "e_rate_hz" ) >= 8.0 * part( h, "e_rate_hz" ), w + "the pyramidal cells fire many times their healthy rate (" + std::to_string( part( r, "e_rate_hz" ) ) + " Hz against " + std::to_string( part( h, "e_rate_hz" ) ) + ")" );
      CHECK_MSG( part( r, "cv" ) > 0 && part( r, "cv" ) < part( h, "cv" ), w + "the intervals of a pyramidal cell vary less than in the healthy circuit, and they are not a clock's (CV " + std::to_string( part( r, "cv" ) ) + " against " + std::to_string( part( h, "cv" ) ) + ")" );
      CHECK_MSG( part( r, "cv" ) >= 0.3, w + "the pyramidal intervals still vary (CV at least 0.3: not clock-like)" );
      CHECK_MSG( part( r, "i_rate_hz" ) > part( r, "e_rate_hz" ), w + "the interneurons fire faster than the pyramidal cells" );
    }
    {
      const double e_pat = part( run_circuit( "p_gamma", patient, 1, "standard", true ), "e_rate_hz" ), i_pat = part( run_circuit( "p_gamma", patient, 1, "standard", true ), "i_rate_hz" );
      const Result ei = run_circuit( "p_gamma", lesion( { { "E", "I" } } ), 1, "standard", true );
      CHECK_MSG( part( ei, "i_rate_hz" ) < 0.25 * i_pat && part( ei, "i_rate_hz" ) < 15.0 && part( ei, "e_rate_hz" ) > 20.0, "E>I: the interneurons hear only the drive and fire slowly, the pyramidal cells are still held down a little (I " + std::to_string( part( ei, "i_rate_hz" ) ) + " Hz, E " + std::to_string( part( ei, "e_rate_hz" ) ) + " Hz)" );
      CHECK_MSG( part( ei, "e_rate_hz" ) < e_pat, "E>I: the pyramidal cells fire less than in the patient (" + std::to_string( part( ei, "e_rate_hz" ) ) + " against " + std::to_string( e_pat ) + ")" );
      const Result ii = run_circuit( "p_gamma", lesion( { { "I", "I" } } ), 1, "standard", true );
      CHECK_MSG( part( ii, "e_rate_hz" ) < 1.0 && part( ii, "silent_share" ) > 0.5, "I>I: the pyramidal cells hardly fire at all and most are silent (E " + std::to_string( part( ii, "e_rate_hz" ) ) + " Hz, silent " + std::to_string( part( ii, "silent_share" ) ) + ")" );
      const Result b = run_circuit( "p_gamma", lesion( { { "I", "E" }, { "I", "I" } } ), 1, "standard", true );
      CHECK_MSG( part( b, "i_rate_hz" ) > 1.4 * i_pat && part( b, "i_rate_hz" ) >= 0.7 * 500.0 && part( b, "e_rate_hz" ) > 50.0, "I>E+I>I: both groups fire fast, the interneurons at nearly their top rate (I " + std::to_string( part( b, "i_rate_hz" ) ) + " Hz, E " + std::to_string( part( b, "e_rate_hz" ) ) + " Hz)" );
      const Result l = run_circuit( "p_gamma", lesion( { { "E", "I" }, { "I", "E" } } ), 1, "standard", true );
      CHECK_MSG( part( l, "i_rate_hz" ) < 15.0 && part( l, "e_rate_hz" ) > 50.0, "E>I+I>E: the interneurons hear only the drive and fire slowly, the pyramidal cells fire fast (I " + std::to_string( part( l, "i_rate_hz" ) ) + " Hz, E " + std::to_string( part( l, "e_rate_hz" ) ) + " Hz)" );
    }
    auto dx = make_task( "dx_p_gamma" );
    const auto ex = dx ? dx->diagnosis().explain : std::map< std::string, std::string >{};
    std::set< std::string > texts;
    for ( const auto& [ k, v ] : ex ) texts.insert( v );
    CHECK_MSG( ex.size() == 5 && texts.size() == 5, "dx_p_gamma: five candidates, five different explanations" );
  }
  // the checks of the loop of p_gamma (finding 1): they switch the I>E and E>I projections off in turn and give every weight back at the end; the reference loses its peak in both
  {
    Engine e;
    CHECK( e.load( load_circuit( "p_gamma" ).dump() ) );
    std::vector< double > before;
    for ( const auto& pr : e.structure().projections ) before.push_back( pr.w_mean );
    auto t = make_task( "p_gamma" );
    t->set_quick( true );
    t->reset( 1 );
    double seen_ie = 0, seen_ei = 0;
    for ( long k = 0; k < static_cast< long >( t->quick_duration_ms() ); ++k )
    {
      t->step( e, 1.0 );
      const double ph = t->body().readouts.count( "check" ) ? t->body().readouts.at( "check" ) : 0.0;
      if ( ph == 1.0 && seen_ie == 0 ) { for ( const auto& pr : e.structure().projections ) if ( pr.pre_pop == "I" && pr.post_pop == "E" ) seen_ie = std::fabs( pr.w_mean ) + 1e-12; }
      if ( ph == 2.0 && seen_ei == 0 ) { for ( const auto& pr : e.structure().projections ) if ( pr.pre_pop == "E" && pr.post_pop == "I" ) seen_ei = std::fabs( pr.w_mean ) + 1e-12; }
    }
    CHECK_MSG( seen_ie > 0 && seen_ie < 1e-9 && seen_ei > 0 && seen_ei < 1e-9, "p_gamma: the I>E projection is at weight 0 in the first check and the E>I projection in the second" );
    size_t k = 0;
    bool same = true;
    for ( const auto& pr : e.structure().projections ) same = same && k < before.size() && std::fabs( pr.w_mean - before[ k++ ] ) < 1e-9;
    CHECK_MSG( same && k == before.size(), "p_gamma: every weight is back at its value when the run ends" );
    const auto r = t->score().parts;
    CHECK_MSG( r.at( "cut_ie_prominence" ) < 10.0 && r.at( "cut_ei_prominence" ) < 10.0, "p_gamma: the reference has no gamma peak left with either link off" );
  }
  // a sharp slower rhythm: the search for the peak starts at 4 Hz, so the fundamental counts and not only a harmonic (finding 8). A 12.5 Hz wave with a strong harmonic at 37.5 Hz: from 15 Hz the
  // harmonic would be "the peak", in the gamma band; from 4 Hz the peak is the fundamental, which is not.
  {
    std::vector< double > x( 3000 );
    for ( size_t k = 0; k < x.size(); ++k ) x[ k ] = 5.0 + std::cos( 2 * 3.14159265358979 * 12.5 * k / 1000.0 ) + 0.5 * std::cos( 2 * 3.14159265358979 * 37.5 * k / 1000.0 );
    const auto sp = populations::welch_spectrum( x, 1000.0, 512 );
    const double from15 = populations::peak_frequency( sp, 15.0, 150.0 ), from4 = populations::peak_frequency( sp, 4.0, 150.0 );
    CHECK_MSG( from15 >= 30.0 && from15 <= 80.0 && from4 < 20.0, "a sharp 12.5 Hz rhythm: the peak from 15 Hz is its harmonic (" + std::to_string( from15 ) + " Hz, in the band), from 4 Hz it is the fundamental (" + std::to_string( from4 ) + " Hz)" );
  }
  int digits = 0;
  for ( const auto& s : g_text )
    if ( has_digit( s ) ) { ++digits; CHECK_MSG( false, "a verdict or hint (tiers 1-3) carries a digit: " + s ); }
  std::printf( "%zu distinct verdicts and hints scanned, %d with a digit\n", g_text.size(), digits );
  return chk::finish( "tasks_populations_test" );
}
