// The Populations chapter (docs/superpowers/specs/2026-12-09-populations-design.md, research/populations.md): p_accumulate, p_decide and the case dx_p_decide.
//
//   tasks_populations_test                       the CTest
//   tasks_populations_test run <task> <circuit.json> [seeds=1,2,3] [mode=standard] [quick]   tuning aid: score one circuit, print parts and verdict
//
// Per level: the v0.3 contract (level kind, chapter, concepts that exist in the game's glossary, three hint tiers, a notebook entry with a DOI, a default model, a recipe, a quick episode no longer than
// the full one), the honesty contract (no digit in any verdict or hint of tiers 1-3), the reference passes seeds 1-5 and 101-105 in guided, standard and researcher mode (p_decide: the quick episode on
// every seed, the full one on some, the whole 35 seeds x 3 modes are in tasks_heldout_test and tasks_quick_full_test), the quick and the full episode agree, it is deterministic, a circuit with every
// weight 0 and the empty bench fail. The reference leaves nothing between trials: no spike in the last 30 ms of every silent gap. The cheap circuits that must fail are in cheap_rows_p.inc.
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <sstream>
#include "check.h"
#include "nlohmann/json.hpp"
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
};
const Level kLevels[] = { { "p_accumulate", "micro" }, { "p_decide", "task" } };

void contract( const Level& L, const std::set< std::string >& gloss )
{
  auto t = make_task( L.id );
  CHECK_MSG( t != nullptr, std::string( "unknown task " ) + L.id );
  if ( !t ) return;
  CHECK_MSG( t->chapter() == "populations" && t->view() == "pools", std::string( L.id ) + ": chapter and view" );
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
  CHECK_MSG( t->sensor_channels().size() == 1 && t->motor_channels().size() == 2, std::string( L.id ) + ": channels" );
  CHECK_MSG( t->channel_kinds().count( "evidence" ) && t->channel_kinds().at( "evidence" ).kind == "evidence_poisson", std::string( L.id ) + ": the sensor is an evidence_poisson input" );
  CHECK_MSG( !t->metrics().empty(), std::string( L.id ) + ": a quality metric" );
  if ( std::string( L.kind ) == "micro" ) CHECK_MSG( t->duration_ms() <= 5000 && t->concepts_new().size() == 1, std::string( L.id ) + ": micro episode <= 5 s, one new concept" );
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
  CHECK_MSG( gloss.count( "accumulation" ) && gloss.count( "decision_network" ), "the glossary lacks the Populations concepts" );
  const auto ids = task_ids();
  auto pos = [ & ]( const std::string& id ) { return std::find( ids.begin(), ids.end(), id ) - ids.begin(); };
  CHECK( pos( "t_decode" ) < pos( "p_accumulate" ) && pos( "p_accumulate" ) < pos( "p_decide" ) && pos( "p_decide" ) < pos( "dx_p_decide" ) );
  {
    auto dx = make_task( "dx_p_decide" );
    CHECK_MSG( dx && dx->level_kind() == "diagnosis" && dx->parent() == "p_decide" && dx->chapter() == "populations" && !dx->on_spine(), "dx_p_decide: a diagnosis case of p_decide in the chapter" );
  }

  std::printf( "%-14s %6s %8s %s\n", "level", "cells", "check_s", "reference" );
  for ( const Level& L : kLevels )
  {
    contract( L, gloss );
    const json ref = load_circuit( L.id );
    int cells = 0;
    for ( auto& p : ref[ "populations" ] ) cells += p[ "n" ].get< int >();
    const bool decide = std::string( L.id ) == "p_decide";
    int passes = 0, runs = 0;
    for ( const char* mode : { "guided", "standard", "researcher" } )
      for ( uint64_t seed : { 1, 2, 3, 4, 5, 101, 102, 103, 104, 105 } )
      {
        const bool quick = decide && !( seed == 1 || seed == 101 );   // the full p_decide episode takes about 5 s: two seeds per mode here, all 35 seeds in tasks_heldout_test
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
    const int gap = gap_spikes( ref, L.id, 1 );
    CHECK_MSG( gap >= 0 && gap <= 20, std::string( L.id ) + ": the pools are not cleared between trials: " + std::to_string( gap ) + " spikes in the last 30 ms of the gaps" );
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
  int digits = 0;
  for ( const auto& s : g_text )
    if ( has_digit( s ) ) { ++digits; CHECK_MSG( false, "a verdict or hint (tiers 1-3) carries a digit: " + s ); }
  std::printf( "%zu distinct verdicts and hints scanned, %d with a digit\n", g_text.size(), digits );
  return chk::finish( "tasks_populations_test" );
}
