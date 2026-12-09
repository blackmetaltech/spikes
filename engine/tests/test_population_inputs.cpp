// Populations P1: input kinds "evidence_poisson" (two streams, rates base (1 + c) and base (1 - c)) and "sync_poisson" (N trains of equal mean rate with a set
// pairwise synchrony, a multiple interaction process). Parrot neurons relay the spikes, so counts out of the engine are counts of the input.
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "check.h"
#include "nlohmann/json.hpp"
#include "spike/engine.h"

using nlohmann::json;
using namespace spike;

static bool has( const std::string& s, const char* sub ) { return s.find( sub ) != std::string::npos; }

static json evidence_circuit( int n = 200, double base = 40.0, uint64_t seed = 5 )
{
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", seed } };
  c[ "populations" ] = json::array( { { { "id", "A" }, { "model", "parrot_neuron" }, { "n", n } }, { { "id", "B" }, { "model", "parrot_neuron" }, { "n", n } } } );
  c[ "inputs" ] = json::array( { { { "name", "ev" }, { "kind", "evidence_poisson" }, { "targets", json::array( { "A" } ) }, { "targets_b", json::array( { "B" } ) }, { "weight", 1.0 }, { "base_hz", base }, { "value", 0.0 } } } );
  c[ "outputs" ] = json::array( { { { "name", "a" }, { "kind", "rate" }, { "neurons", json::array( { "A" } ) } }, { { "name", "b" }, { "kind", "rate" }, { "neurons", json::array( { "B" } ) } } } );
  return c;
}

static json sync_circuit( int n = 100, double base = 20.0, double sync = 0.0, double jitter = 0.0, uint64_t seed = 9 )
{
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", seed } };
  c[ "populations" ] = json::array( { { { "id", "P" }, { "model", "parrot_neuron" }, { "n", n } } } );
  json in = { { "name", "sy" }, { "kind", "sync_poisson" }, { "targets", json::array( { "P" } ) }, { "weight", 1.0 }, { "base_hz", base }, { "value", sync } };
  if ( jitter > 0 )
    in[ "jitter_ms" ] = jitter;
  c[ "inputs" ] = json::array( { in } );
  c[ "outputs" ] = json::array( { { { "name", "o" }, { "kind", "rate" }, { "neurons", json::array( { "P" } ) } } } );
  return c;
}

static std::string load_error( const json& c )
{
  Engine e;
  return e.load( c.dump() ) ? std::string() : e.error();
}

// mean rate per neuron (Hz) of an output over the last step of `ms`
static double rate_hz( const Engine& e, const char* out, int n, double ms ) { return e.output_count( out ) * 1000.0 / ( n * ms ); }

static void test_evidence_validation()
{
  CHECK_MSG( load_error( evidence_circuit() ).empty(), load_error( evidence_circuit() ) );
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ].erase( "targets_b" ); CHECK( has( load_error( c ), "targets_b" ) ); }
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ][ "targets_b" ] = json::array( { "A" } ); CHECK( has( load_error( c ), "targets_b" ) ); }   // the pools must differ
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ][ "base_hz" ] = 80000.0; CHECK( has( load_error( c ), "base_hz" ) ); }                    // base (1 + c) must stay below the rate limit
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ][ "base_hz" ] = -1.0; CHECK( has( load_error( c ), "base_hz" ) ); }
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ][ "value" ] = 1.5; CHECK( has( load_error( c ), "value" ) ); }                             // |c| <= 1
  { json c = evidence_circuit(); c[ "inputs" ][ 0 ][ "jitter_ms" ] = 1.0; CHECK( has( load_error( c ), "jitter_ms" ) ); }                    // only for sync_poisson
  {  // the new keys belong to the new kinds only
    json c = evidence_circuit();
    c[ "inputs" ][ 0 ][ "kind" ] = "poisson";
    CHECK( has( load_error( c ), "evidence_poisson" ) );
  }
  { json c = sync_circuit(); c[ "inputs" ][ 0 ][ "targets_b" ] = json::array( { "P" } ); CHECK( has( load_error( c ), "targets_b" ) ); }
  { json c = sync_circuit(); c[ "inputs" ][ 0 ][ "value" ] = 1.2; CHECK( has( load_error( c ), "value" ) ); }                                  // synchrony is 0..1
  { json c = sync_circuit(); c[ "inputs" ][ 0 ][ "jitter_ms" ] = -1.0; CHECK( has( load_error( c ), "jitter_ms" ) ); }
  { json c = sync_circuit(); c[ "inputs" ][ 0 ][ "jitter_ms" ] = 500.0; CHECK( has( load_error( c ), "jitter_ms" ) ); }
  { json c = sync_circuit(); c[ "inputs" ][ 0 ][ "base_hz" ] = 2.0e5; CHECK( has( load_error( c ), "base_hz" ) ); }

  // channels and structure report the two streams (one Engine at a time: the NEST kernel is a singleton)
  {
  Engine e;
  CHECK_MSG( e.load( evidence_circuit( 4 ).dump() ), e.error() );
  CHECK( e.inputs().size() == 1 and e.inputs()[ 0 ].kind == "evidence_poisson" and e.inputs()[ 0 ].neurons.size() == 8 );
  Structure st = e.structure();
  CHECK( st.inputs.size() == 1 and st.inputs[ 0 ].pops.size() == 2 and st.inputs[ 0 ].pops_b.size() == 1 and st.inputs[ 0 ].pops_b[ 0 ] == "B" and st.inputs[ 0 ].neurons_b.size() == 4 );

  // set_input / set_input_param on the right kinds and keys only
  e.step( 1.0 );
  CHECK( e.set_input_param( "ev", "coherence", 0.3 ) and e.set_input_param( "ev", "sign", -1.0 ) and e.set_input_param( "ev", "base_hz", 50.0 ) );
  CHECK( std::fabs( e.input_value( "ev" ) + 0.3 ) < 1e-12 );   // value is the signed coherence
  CHECK( not e.set_input_param( "ev", "coherence", 1.5 ) );
  CHECK( not e.set_input_param( "ev", "coherence", -0.1 ) );
  CHECK( not e.set_input_param( "ev", "sign", 0.0 ) );
  CHECK( not e.set_input_param( "ev", "phase", 0.0 ) );
  e.set_input( "ev", 5.0 );                                      // clamped to 1
  CHECK( std::fabs( e.input_value( "ev" ) - 1.0 ) < 1e-12 );
  e.set_input( "ev", -0.25 );
  CHECK( std::fabs( e.input_value( "ev" ) + 0.25 ) < 1e-12 );
  }
  Engine s;
  CHECK_MSG( s.load( sync_circuit( 4 ).dump() ), s.error() );
  CHECK( not s.set_input_param( "sy", "coherence", 0.1 ) );
  CHECK( s.set_input_param( "sy", "synchrony", 0.4 ) and std::fabs( s.input_value( "sy" ) - 0.4 ) < 1e-12 );
  CHECK( not s.set_input_param( "sy", "synchrony", 1.1 ) );
  CHECK( s.set_input_param( "sy", "jitter_ms", 2.0 ) and s.set_input_param( "sy", "base_hz", 30.0 ) );
  CHECK( not s.set_input_param( "sy", "jitter_ms", -1.0 ) );
  CHECK( s.structure().inputs[ 0 ].pops_b.empty() );
}

static void test_evidence_rates()
{
  const int n = 200;
  {
  Engine e;
  CHECK_MSG( e.load( evidence_circuit( n ).dump() ), e.error() );
  // c = 0: both pools at the base rate
  e.step( 2000.0 );
  CHECK_MSG( e.last_step_ok(), e.error() );
  double a = rate_hz( e, "a", n, 2000 ), b = rate_hz( e, "b", n, 2000 );
  CHECK_MSG( std::fabs( a - 40.0 ) < 2.0 and std::fabs( b - 40.0 ) < 2.0, std::to_string( a ) + " " + std::to_string( b ) );
  // c = +0.5: A at 60, B at 20 (set between steps, per trial)
  e.set_input( "ev", 0.5 );
  e.step( 2000.0 );
  a = rate_hz( e, "a", n, 2000 );
  b = rate_hz( e, "b", n, 2000 );
  CHECK_MSG( std::fabs( a - 60.0 ) < 3.0 and std::fabs( b - 20.0 ) < 2.0, std::to_string( a ) + " " + std::to_string( b ) );
  // the sign flips the pools at the same coherence
  e.set_input_param( "ev", "sign", -1.0 );
  e.step( 2000.0 );
  a = rate_hz( e, "a", n, 2000 );
  b = rate_hz( e, "b", n, 2000 );
  CHECK_MSG( std::fabs( a - 20.0 ) < 2.0 and std::fabs( b - 60.0 ) < 3.0, std::to_string( a ) + " " + std::to_string( b ) );
  // full coherence silences one pool; a new base rate scales both. set_input() with a positive value takes the sign back to +1, so B is the silent one.
  e.drain_spikes();
  e.set_input( "ev", 1.0 );
  e.set_input_param( "ev", "base_hz", 10.0 );
  e.step( 2000.0 );
  {  // spikes already in flight when the rate changes (one input delay, 0.1 ms) still arrive: after the first millisecond pool B is silent
    int late_b = 0;
    for ( const Spike& s : e.drain_spikes() )
      if ( s.neuron >= n and s.t_ms > 6001.0 )
        ++late_b;
    CHECK( late_b == 0 );
    CHECK( e.output_count( "b" ) <= 5.0 );
  }
  CHECK_MSG( std::fabs( rate_hz( e, "a", n, 2000 ) - 20.0 ) < 2.0, std::to_string( rate_hz( e, "a", n, 2000 ) ) );
  }

  // the trains are independent per cell (not one stream copied to all): the spread of one-second counts across cells is Poisson-like
  Engine f;
  CHECK( f.load( evidence_circuit( n ).dump() ) );
  f.set_input( "ev", 0.0 );
  f.step( 1000.0 );
  std::vector< int > cnt( 2 * n, 0 );
  for ( const Spike& s : f.drain_spikes() )
    if ( s.neuron < 2 * n )
      ++cnt[ s.neuron ];
  double m = 0, v = 0;
  for ( int i = 0; i < n; ++i )
    m += cnt[ i ];
  m /= n;
  for ( int i = 0; i < n; ++i )
    v += ( cnt[ i ] - m ) * ( cnt[ i ] - m );
  v /= n - 1;
  CHECK_MSG( v > 0.6 * m and v < 1.5 * m, "mean " + std::to_string( m ) + " var " + std::to_string( v ) );
}

static void test_evidence_determinism()
{
  auto run = []( uint64_t seed ) {
    Engine e;
    CHECK( e.load( evidence_circuit( 50, 40.0, seed ).dump() ) );
    e.set_input( "ev", 0.3 );
    e.step( 500.0 );
    e.set_input( "ev", -0.6 );
    e.step( 500.0 );
    return e.stats().checksum;
  };
  CHECK( run( 5 ) == run( 5 ) );
  CHECK( run( 5 ) != run( 6 ) );
}

// pairwise count correlation of the population, from the Fano factor of the summed count: F = 1 + (N - 1) rho for units that are Poisson on their own
static double pairwise_rho( const std::vector< Spike >& sp, int n, double t0, double t1, double bin )
{
  const size_t nb = static_cast< size_t >( ( t1 - t0 ) / bin );
  std::vector< double > c( nb, 0.0 );
  for ( const Spike& s : sp )
    if ( s.t_ms >= t0 and s.t_ms < t1 )
      c[ std::min( nb - 1, static_cast< size_t >( ( s.t_ms - t0 ) / bin ) ) ] += 1.0;
  double m = 0, v = 0;
  for ( double x : c )
    m += x;
  m /= static_cast< double >( nb );
  for ( double x : c )
    v += ( x - m ) * ( x - m );
  v /= static_cast< double >( nb - 1 );
  return ( v / m - 1.0 ) / ( n - 1 );
}

// The mean rate of a MIP is Poisson in the number of mother events, so a single run of a strongly synchronous input scatters by sqrt(rate / (eps x T)): an honest
// rate check averages over seeds (or runs long). Rate per neuron (Hz) over `seeds` runs of `T` ms.
static double mean_rate_over_seeds( int n, double base, double eps, double jitter, double T, int seeds )
{
  double sum = 0;
  for ( int k = 0; k < seeds; ++k )
  {
    Engine e;
    CHECK( e.load( sync_circuit( n, base, eps, jitter, 100 + k ).dump() ) );
    e.step( T );
    sum += rate_hz( e, "o", n, T );
  }
  return sum / seeds;
}

static void test_sync_rate_and_synchrony()
{
  const int n = 100;
  const double base = 20.0, T = 5000.0;
  struct Row { double eps, rho_lo, rho_hi; };
  for ( const Row r : { Row{ 0.0, -0.01, 0.01 }, Row{ 0.1, 0.07, 0.13 }, Row{ 0.3, 0.26, 0.34 } } )
  {
    {
      Engine e;
      CHECK_MSG( e.load( sync_circuit( n, base, r.eps ).dump() ), e.error() );
      e.step( T );
      CHECK_MSG( e.last_step_ok(), e.error() );
      const double rho = pairwise_rho( e.drain_spikes(), n, 0.0, T, 2.0 );
      CHECK_MSG( rho >= r.rho_lo and rho <= r.rho_hi, "eps " + std::to_string( r.eps ) + " rho " + std::to_string( rho ) );
    }
    const double rate = mean_rate_over_seeds( n, base, r.eps, 0.0, T, 10 );
    CHECK_MSG( std::fabs( rate - base ) < 0.05 * base, "eps " + std::to_string( r.eps ) + " mean rate over 10 seeds " + std::to_string( rate ) );   // the mean rate does not move with synchrony
  }
  // changed between steps on one engine: rising correlation, rate near the set value (one 10 s step of eps = 0.4 scatters by about 4 %)
  {
    Engine e;
    CHECK( e.load( sync_circuit( n, base, 0.0 ).dump() ) );
    double t0 = 0, prev_rho = -1;
    for ( double eps : { 0.0, 0.15, 0.4 } )
    {
      e.set_input( "sy", eps );
      e.step( 10000.0 );
      CHECK_MSG( std::fabs( rate_hz( e, "o", n, 10000 ) - base ) < 0.15 * base, "eps " + std::to_string( eps ) + " rate " + std::to_string( rate_hz( e, "o", n, 10000 ) ) );
      const double rho = pairwise_rho( e.drain_spikes(), n, t0, t0 + 10000.0, 2.0 );
      CHECK_MSG( std::fabs( rho - eps ) < 0.04, "eps " + std::to_string( eps ) + " rho " + std::to_string( rho ) );
      CHECK( rho > prev_rho );
      prev_rho = rho;
      t0 += 10000.0;
    }
  }
  // full synchrony: every train is the same train
  {
    Engine e;
    CHECK( e.load( sync_circuit( 10, base, 1.0 ).dump() ) );
    e.step( 2000.0 );
    std::vector< int > cnt( 10, 0 );
    for ( const Spike& s : e.drain_spikes() )
      ++cnt[ s.neuron ];
    CHECK( cnt[ 0 ] > 0 );
    for ( int k = 1; k < 10; ++k )
      CHECK( cnt[ k ] == cnt[ 0 ] );
  }
}

static void test_sync_jitter_and_steps()
{
  const int n = 100;
  const double base = 20.0;
  // the events a step hands over must carry into the next one without loss or doubling: 20 steps of 250 ms with a jitter of 3 ms hold the rate
  // (eps = 0.02: 1000 mother events a second, so the run scatters by about 2 %)
  for ( double jit : { 0.0, 3.0 } )
  {
    Engine e;
    CHECK_MSG( e.load( sync_circuit( n, base, 0.02, jit ).dump() ), e.error() );
    for ( int k = 0; k < 20; ++k )
      e.step( 250.0 );
    CHECK_MSG( e.last_step_ok(), e.error() );
    auto sp = e.drain_spikes();
    const double rate = static_cast< double >( sp.size() ) * 1000.0 / ( n * 5000.0 );
    CHECK_MSG( std::fabs( rate - base ) < 0.07 * base, "jitter " + std::to_string( jit ) + " rate " + std::to_string( rate ) );
  }
  // jitter spreads the copies of a shared event, so synchrony seen in fine bins falls
  double rho0 = 0, rho3 = 0;
  for ( double jit : { 0.0, 3.0 } )
  {
    Engine e;
    CHECK_MSG( e.load( sync_circuit( n, base, 0.3, jit ).dump() ), e.error() );
    for ( int k = 0; k < 20; ++k )
      e.step( 250.0 );
    ( jit == 0.0 ? rho0 : rho3 ) = pairwise_rho( e.drain_spikes(), n, 50.0, 5000.0, 1.0 );
  }
  CHECK_MSG( rho0 > 0.25 and rho3 < 0.6 * rho0, std::to_string( rho0 ) + " vs " + std::to_string( rho3 ) );
}

static void test_sync_determinism_and_reload()
{
  auto run = []( uint64_t seed ) {
    Engine e;
    CHECK( e.load( sync_circuit( 30, 20.0, 0.2, 1.0, seed ).dump() ) );
    e.step( 400.0 );
    e.set_input( "sy", 0.5 );
    e.step( 400.0 );
    return e.stats().checksum;
  };
  CHECK( run( 9 ) == run( 9 ) );
  CHECK( run( 9 ) != run( 10 ) );
  // a reload starts the generator over (same circuit, same result)
  Engine e;
  CHECK( e.load( sync_circuit( 30, 20.0, 0.2 ).dump() ) );
  e.step( 300.0 );
  const uint64_t first = e.stats().checksum;
  CHECK( e.load( sync_circuit( 30, 20.0, 0.2 ).dump() ) );
  e.step( 300.0 );
  CHECK( e.stats().checksum == first );
}

int main()
{
  test_evidence_validation();
  test_evidence_rates();
  test_evidence_determinism();
  test_sync_rate_and_synchrony();
  test_sync_jitter_and_steps();
  test_sync_determinism_and_reload();
  return chk::finish( "test_population_inputs" );
}
