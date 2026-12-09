// Populations P1: output kind "lfp_proxy": the population rate of the cells an output names, in 1 ms bins, band-passed (default 30 to 80 Hz, settable) with an
// instantaneous phase. Driven here by a Poisson input whose rate oscillates, relayed by parrot neurons.
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include "check.h"
#include "nlohmann/json.hpp"
#include "spike/engine.h"
#include "spike/populations.h"

using nlohmann::json;
using namespace spike;
static const double kPi = 3.14159265358979323846;

static bool has( const std::string& s, const char* sub ) { return s.find( sub ) != std::string::npos; }

static json circuit( double freq_hz, int n = 1000, uint64_t seed = 21, json extra = json::object() )
{
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", seed } };
  c[ "populations" ] = json::array( { { { "id", "P" }, { "model", "parrot_neuron" }, { "n", n } } } );
  c[ "inputs" ] = json::array( { { { "name", "drive" }, { "kind", "sinusoidal_poisson" }, { "targets", json::array( { "P" } ) }, { "weight", 1.0 }, { "rate", 40.0 }, { "amplitude", 30.0 }, { "freq_hz", freq_hz }, { "phase", 0.0 } } } );
  json o = { { "name", "lfp" }, { "kind", "lfp_proxy" }, { "neurons", json::array( { "P" } ) } };
  for ( auto it = extra.begin(); it != extra.end(); ++it )
    o[ it.key() ] = it.value();
  c[ "outputs" ] = json::array( { o } );
  return c;
}

static std::string load_error( const json& c )
{
  Engine e;
  return e.load( c.dump() ) ? std::string() : e.error();
}

static double wrap( double a )
{
  while ( a > kPi )
    a -= 2 * kPi;
  while ( a < -kPi )
    a += 2 * kPi;
  return a;
}

static void test_validation()
{
  CHECK_MSG( load_error( circuit( 50 ) ).empty(), load_error( circuit( 50 ) ) );
  CHECK( load_error( circuit( 50, 100, 1, { { "band_lo_hz", 20.0 }, { "band_hi_hz", 60.0 } } ) ).empty() );
  CHECK( has( load_error( circuit( 50, 100, 1, { { "band_lo_hz", 80.0 }, { "band_hi_hz", 30.0 } } ) ), "band_hi_hz" ) );
  CHECK( has( load_error( circuit( 50, 100, 1, { { "band_lo_hz", 0.0 } } ) ), "band_hi_hz" ) );
  CHECK( has( load_error( circuit( 50, 100, 1, { { "band_hi_hz", 450.0 } } ) ), "band_hi_hz" ) );
  { json c = circuit( 50, 100 ); c[ "outputs" ][ 0 ][ "kind" ] = "rate"; c[ "outputs" ][ 0 ][ "band_lo_hz" ] = 30.0; CHECK( has( load_error( c ), "lfp_proxy" ) ); }
  Engine e;
  CHECK_MSG( e.load( circuit( 50, 100 ).dump() ), e.error() );
  CHECK( e.outputs().size() == 1 and e.outputs()[ 0 ].kind == "lfp_proxy" );
  CHECK( e.structure().outputs[ 0 ].kind == "lfp_proxy" );
  // readers of an unknown name or a different kind are quiet
  CHECK( e.output_lfp( "nope" ) == 0.0 and e.output_lfp_amplitude( "nope" ) == 0.0 and e.output_lfp_phase( "nope" ) == 0.0 );
  CHECK( e.drain_lfp( "nope" ).rate.empty() );
  CHECK( not e.set_output_param( "nope", "band_lo_hz", 20.0 ) );
  CHECK( not e.set_output_param( "lfp", "gain", 1.0 ) );
  CHECK( not e.set_output_param( "lfp", "band_lo_hz", 90.0 ) );    // above band_hi_hz (80)
  CHECK( not e.set_output_param( "lfp", "band_hi_hz", 450.0 ) );
  CHECK( not e.set_output_param( "lfp", "band_lo_hz", -1.0 ) );
  CHECK( e.set_output_param( "lfp", "band_lo_hz", 40.0 ) and e.set_output_param( "lfp", "band_hi_hz", 100.0 ) );
}

static void test_bins_and_conservation()
{
  Engine e;
  CHECK( e.load( circuit( 50, 200 ).dump() ) );
  e.step( 300.0 );
  LfpTrace t = e.drain_lfp( "lfp" );
  CHECK( std::fabs( t.bin_ms - 1.0 ) < 1e-12 );
  CHECK( t.rate.size() == 300 and t.band.size() == 300 and t.amplitude.size() == 300 and t.phase.size() == 300 );
  // every spike of the output is in exactly one bin: sum of rate x bin x N = count
  double sum = 0;
  for ( double r : t.rate )
    sum += r * ( t.bin_ms / 1000.0 ) * 200;
  CHECK_MSG( std::fabs( sum - e.output_count( "lfp" ) ) < 1e-6, std::to_string( sum ) + " vs " + std::to_string( e.output_count( "lfp" ) ) );
  CHECK( e.drain_lfp( "lfp" ).rate.empty() );       // drained
  // steps that end inside a bin: only finished bins are reported, the rest waits
  e.step( 2.5 );
  CHECK( e.drain_lfp( "lfp" ).rate.size() == 2 );
  e.step( 0.5 );
  CHECK( e.drain_lfp( "lfp" ).rate.size() == 1 );
}

static double run_amplitude( double freq_hz, double* phase_step = nullptr, double* lag_spread = nullptr )
{
  Engine e;
  CHECK( e.load( circuit( freq_hz ).dump() ) );
  e.step( 1500.0 );
  CHECK_MSG( e.last_step_ok(), e.error() );
  const double amp = e.output_lfp_amplitude( "lfp" ), band = e.output_lfp( "lfp" ), ph = e.output_lfp_phase( "lfp" );
  LfpTrace t = e.drain_lfp( "lfp" );
  CHECK( t.rate.size() == 1500 );
  // the readers give the last sample of the trace; the band signal is amplitude x cos(phase) (the phase is that of the reported band signal)
  CHECK( std::fabs( amp - t.amplitude.back() ) < 1e-12 and std::fabs( band - t.band.back() ) < 1e-12 and std::fabs( ph - t.phase.back() ) < 1e-12 );
  double worst = 0;
  for ( size_t i = 0; i < t.band.size(); ++i )
    worst = std::max( worst, std::fabs( t.band[ i ] - t.amplitude[ i ] * std::cos( t.phase[ i ] ) ) );
  CHECK( worst < 1e-9 );
  double mean_amp = 0;
  for ( size_t i = 700; i < 1500; ++i )
    mean_amp += t.amplitude[ i ];
  mean_amp /= 800.0;
  if ( phase_step )  // mean phase advance per bin over the second half
  {
    double s = 0;
    for ( size_t i = 701; i < 1500; ++i )
      s += wrap( t.phase[ i ] - t.phase[ i - 1 ] );
    *phase_step = s / 799.0;
  }
  if ( lag_spread )  // the causal phase against the offline zero-phase phase of the same band (the lag is a constant; its scatter is small)
  {
    const auto off = populations::analytic_phase( t.rate, 1000.0, 30.0, 80.0 );
    double cx = 0, cy = 0;
    for ( size_t i = 400; i < 1100; ++i )
    {
      cx += std::cos( t.phase[ i ] - off[ i ] );
      cy += std::sin( t.phase[ i ] - off[ i ] );
    }
    *lag_spread = 1.0 - std::sqrt( cx * cx + cy * cy ) / 700.0;   // 0: a constant lag
  }
  return mean_amp;
}

static void test_band_and_phase()
{
  double step = 0, spread = 0;
  const double a50 = run_amplitude( 50.0, &step, &spread );
  const double a10 = run_amplitude( 10.0 );
  const double a200 = run_amplitude( 200.0 );
  std::printf( "  lfp amplitude 50 Hz %.1f, 10 Hz %.1f, 200 Hz %.1f; phase step %.4f rad/bin; lag scatter %.4f\n", a50, a10, a200, step, spread );
  CHECK_MSG( a50 > 20.0 and a50 < 36.0, "50 Hz amplitude " + std::to_string( a50 ) );    // the drive swings 30 Hz per cell
  CHECK_MSG( a10 < 0.4 * a50, "10 Hz " + std::to_string( a10 ) + " vs 50 Hz " + std::to_string( a50 ) );
  CHECK_MSG( a200 < 0.4 * a50, "200 Hz " + std::to_string( a200 ) + " vs 50 Hz " + std::to_string( a50 ) );
  CHECK_MSG( std::fabs( step - 2 * kPi * 50.0 / 1000.0 ) < 0.03, "phase step " + std::to_string( step ) );
  CHECK_MSG( spread < 0.1, "lag scatter " + std::to_string( spread ) );
}

static void test_settable_band()
{
  Engine e;
  CHECK( e.load( circuit( 50.0 ).dump() ) );
  e.step( 800.0 );
  e.drain_lfp( "lfp" );
  auto mean_amp = [ & ]( double ms ) {
    e.step( ms );
    LfpTrace t = e.drain_lfp( "lfp" );
    double s = 0;
    for ( size_t i = t.amplitude.size() / 2; i < t.amplitude.size(); ++i )
      s += t.amplitude[ i ];
    return s / static_cast< double >( t.amplitude.size() - t.amplitude.size() / 2 );
  };
  const double in_band = mean_amp( 800.0 );
  CHECK( e.set_output_param( "lfp", "band_lo_hz", 5.0 ) and e.set_output_param( "lfp", "band_hi_hz", 20.0 ) );   // order matters: lo 5 < hi 80, then hi 20 > lo 5
  const double out_band = mean_amp( 1600.0 );
  CHECK_MSG( out_band < 0.4 * in_band, std::to_string( out_band ) + " vs " + std::to_string( in_band ) );
  CHECK( e.set_output_param( "lfp", "band_hi_hz", 60.0 ) and e.set_output_param( "lfp", "band_lo_hz", 40.0 ) );   // hi first: lo must stay below hi
  const double narrow = mean_amp( 1600.0 );
  CHECK_MSG( narrow > 0.6 * in_band, std::to_string( narrow ) + " vs " + std::to_string( in_band ) );
}

static void test_determinism()
{
  auto run = []( uint64_t seed ) {
    Engine e;
    CHECK( e.load( circuit( 50.0, 200, seed ).dump() ) );
    e.step( 400.0 );
    return e.drain_lfp( "lfp" ).band;
  };
  CHECK( run( 3 ) == run( 3 ) );
  CHECK( run( 3 ) != run( 4 ) );
}

int main()
{
  test_validation();
  test_bins_and_conservation();
  test_band_and_phase();
  test_settable_band();
  test_determinism();
  return chk::finish( "test_lfp_proxy" );
}
