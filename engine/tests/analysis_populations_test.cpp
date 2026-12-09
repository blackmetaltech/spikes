// Populations P1: the analysis functions of spike/populations.h, each against a synthetic signal with a known answer.
#include <cmath>
#include <cstdint>
#include <vector>
#include "check.h"
#include "spike/populations.h"

using namespace spike::populations;
static const double kPi = 3.14159265358979323846;

// deterministic uniform numbers in [0, 1): a small LCG, so the test needs no library state
struct Lcg
{
  uint64_t s;
  double next()
  {
    s = s * 6364136223846793005ULL + 1442695040888963407ULL;
    return static_cast< double >( s >> 11 ) / 9007199254740992.0;
  }
};

static double wrap( double a )
{
  while ( a > kPi )
    a -= 2 * kPi;
  while ( a < -kPi )
    a += 2 * kPi;
  return a;
}

static void test_population_rate()
{
  // 10 neurons, five spikes in the first 10 ms bin, none in the second, one in the third: 5 / (10 cells x 0.01 s) = 50 Hz
  auto r = population_rate( { 1, 2, 3, 4, 9.9, 25.0, 40.0 /* outside */ }, 10, 0.0, 30.0, 10.0 );
  CHECK( r.size() == 3 );
  if ( r.size() == 3 )
  {
    CHECK( std::fabs( r[ 0 ] - 50.0 ) < 1e-9 );
    CHECK( r[ 1 ] == 0.0 );
    CHECK( std::fabs( r[ 2 ] - 10.0 ) < 1e-9 );
  }
  CHECK( population_rate( {}, 0, 0, 10, 1 ).empty() );  // no neurons: nothing to divide by
  CHECK( population_rate( { 1.0 }, 1, 0, 10, 0 ).empty() );
}

static void test_welch()
{
  const double fs = 1000.0;
  std::vector< double > x( 4096 );
  for ( size_t i = 0; i < x.size(); ++i )
    x[ i ] = 3.0 + 2.0 * std::sin( 2 * kPi * 40.0 * static_cast< double >( i ) / fs );
  Spectrum s = welch_spectrum( x, fs, 512 );
  CHECK( s.n_segments >= 10 );
  CHECK( std::fabs( s.df_hz - fs / 512 ) < 1e-9 );
  CHECK( std::fabs( peak_frequency( s, 5, 200 ) - 40.0 ) <= s.df_hz );
  double total = 0;
  for ( double p : s.power )
    total += p * s.df_hz;
  CHECK_MSG( std::fabs( total - 2.0 ) < 0.1, std::to_string( total ) );          // A^2 / 2 of the sinusoid, the 3.0 offset is removed
  CHECK_MSG( std::fabs( band_power( s, 35, 45 ) - 2.0 ) < 0.1, std::to_string( band_power( s, 35, 45 ) ) );
  CHECK( band_power( s, 100, 200 ) < 0.02 );
  CHECK_MSG( s.power[ 0 ] < 1e-3 * s.power[ std::lround( 40.0 / s.df_hz ) ], std::to_string( s.power[ 0 ] ) );  // the 3.0 offset is gone (only window leakage of the sinusoid is left)

  // white noise: the integral of the density is the variance
  Lcg g{ 7 };
  std::vector< double > w( 8192 );
  double mean = 0, var = 0;
  for ( double& v : w )
    mean += ( v = g.next() - 0.5 );
  mean /= static_cast< double >( w.size() );
  for ( double v : w )
    var += ( v - mean ) * ( v - mean );
  var /= static_cast< double >( w.size() );
  Spectrum n = welch_spectrum( w, fs, 256 );
  double nt = 0;
  for ( double p : n.power )
    nt += p * n.df_hz;
  CHECK_MSG( std::fabs( nt / var - 1.0 ) < 0.1, std::to_string( nt / var ) );

  // deterministic, and a signal shorter than one segment gives an empty spectrum
  Spectrum s2 = welch_spectrum( x, fs, 512 );
  CHECK( s2.power == s.power );
  CHECK( welch_spectrum( std::vector< double >( 100, 1.0 ), fs, 512 ).n_segments == 0 );
}

static void test_bandpass_and_phase()
{
  const double fs = 1000.0;
  const size_t N = 2000;
  std::vector< double > x( N );
  for ( size_t i = 0; i < N; ++i )
  {
    const double t = static_cast< double >( i ) / fs;
    x[ i ] = 5.0 + std::sin( 2 * kPi * 10.0 * t ) + std::cos( 2 * kPi * 50.0 * t + 0.7 );
  }
  auto b = bandpass_zero_phase( x, fs, 30, 80 );
  CHECK( b.size() == N );
  double worst = 0;
  for ( size_t i = 500; i < 1500 and i < b.size(); ++i )
    worst = std::max( worst, std::fabs( b[ i ] - std::cos( 2 * kPi * 50.0 * static_cast< double >( i ) / fs + 0.7 ) ) );
  CHECK_MSG( worst < 0.1, std::to_string( worst ) );  // the 10 Hz part and the offset are gone, the 50 Hz part is intact

  auto ph = analytic_phase( x, fs, 30, 80 );
  CHECK( ph.size() == N );
  double pw = 0;
  for ( size_t i = 500; i < 1500 and i < ph.size(); ++i )
    pw = std::max( pw, std::fabs( wrap( ph[ i ] - ( 2 * kPi * 50.0 * static_cast< double >( i ) / fs + 0.7 ) ) ) );
  CHECK_MSG( pw < 0.1, std::to_string( pw ) );
  CHECK( bandpass_zero_phase( {}, fs, 30, 80 ).empty() );
}

static void test_phase_histogram()
{
  // a 40 Hz rhythm sampled every 0.1 ms; phase 0 at t = 0
  const double dt = 0.1;
  std::vector< double > phase( 10000 );
  for ( size_t i = 0; i < phase.size(); ++i )
    phase[ i ] = wrap( 2 * kPi * 40.0 * static_cast< double >( i ) * dt / 1000.0 );
  // spikes 6.3 ms into every 25 ms cycle: all at the same phase, 2 pi x 40 Hz x 6.3 ms
  std::vector< double > locked;
  for ( int k = 0; k < 40; ++k )
    locked.push_back( 6.3 + 25.0 * k );
  PhaseHistogram h = spike_phase_histogram( locked, phase, 0.0, dt, 12 );
  CHECK( h.n == 40 );
  CHECK_MSG( h.plv > 0.999, std::to_string( h.plv ) );
  CHECK_MSG( std::fabs( wrap( h.mean_phase - 2 * kPi * 40.0 * 6.3 / 1000.0 ) ) < 1e-6, std::to_string( h.mean_phase ) );
  CHECK( h.rayleigh_p < 1e-6 );
  double sum = 0;
  int nonzero = 0;
  for ( double c : h.counts )
  {
    sum += c;
    nonzero += c > 0;
  }
  CHECK( h.counts.size() == 12 and sum == 40.0 and nonzero == 1 );

  // spikes every 1 ms for 1 s: the phase steps through 25 evenly spaced values, so the mean vector is exactly zero
  std::vector< double > flat;
  for ( int k = 0; k < 900; ++k )
    flat.push_back( static_cast< double >( k ) );
  PhaseHistogram u = spike_phase_histogram( flat, phase, 0.0, dt, 12 );
  CHECK( u.n == 900 );
  CHECK_MSG( u.plv < 1e-6, std::to_string( u.plv ) );
  CHECK( u.rayleigh_p > 0.9 );

  // spikes outside the phase series are not counted; no spikes gives a neutral result
  PhaseHistogram o = spike_phase_histogram( { -5.0, 5000.0 }, phase, 0.0, dt, 12 );
  CHECK( o.n == 0 and o.plv == 0.0 and o.rayleigh_p == 1.0 );
}

static void test_correlogram()
{
  // (1) both cells fire at the same fixed times in every trial: a sharp raw peak at lag 0 that is entirely stimulus-locked, so the shift predictor has it too
  {
    std::vector< std::vector< double > > a, b;
    for ( int t = 0; t < 20; ++t )
    {
      a.push_back( { 100, 300, 500, 700 } );
      b.push_back( { 100, 300, 500, 700 } );
    }
    Correlogram c = shuffle_corrected_correlogram( a, b, 10.0, 1.0 );
    CHECK( c.lag_ms.size() == 21 and c.n_trials == 20 );
    const size_t zero = 10;
    CHECK( std::fabs( c.raw[ zero ] - 4.0 ) < 1e-9 );
    CHECK( std::fabs( c.predictor[ zero ] - 4.0 ) < 1e-9 );
    double worst = 0;
    for ( double v : c.corrected )
      worst = std::max( worst, std::fabs( v ) );
    CHECK_MSG( worst < 1e-9, std::to_string( worst ) );
  }
  // (2) a real coupling: b fires 3 ms after every spike of a, at random times that differ from trial to trial
  {
    Lcg g{ 99 };
    std::vector< std::vector< double > > a, b;
    for ( int t = 0; t < 20; ++t )
    {
      std::vector< double > ta, tb;
      for ( int k = 0; k < 8; ++k )
      {
        const double s = std::floor( 20.0 + g.next() * 950.0 );
        ta.push_back( s );
        tb.push_back( s + 3.0 );
      }
      a.push_back( ta );
      b.push_back( tb );
    }
    Correlogram c = shuffle_corrected_correlogram( a, b, 10.0, 1.0 );
    size_t best = 0;
    for ( size_t i = 0; i < c.corrected.size(); ++i )
      if ( c.corrected[ i ] > c.corrected[ best ] )
        best = i;
    CHECK_MSG( std::fabs( c.lag_ms[ best ] - 3.0 ) < 1e-9, std::to_string( c.lag_ms[ best ] ) );
    CHECK_MSG( c.raw[ best ] > 7.0 and c.corrected[ best ] > 7.0, std::to_string( c.corrected[ best ] ) );
    CHECK( c.predictor[ best ] < 0.5 );  // eight spikes by eight in a second: chance is 0.06 per bin
    for ( size_t i = 0; i < c.corrected.size(); ++i )
      if ( i != best )
        CHECK( std::fabs( c.corrected[ i ] ) < 1.0 );
  }
  // one trial has no predictor
  {
    Correlogram c = shuffle_corrected_correlogram( { { 10 } }, { { 12 } }, 5, 1 );
    CHECK( c.n_trials == 1 and c.predictor[ 5 + 2 ] == 0.0 and c.raw[ 5 + 2 ] == 1.0 and c.corrected[ 5 + 2 ] == 1.0 );
  }
}

static void test_ramp_and_commit()
{
  // 10 Hz plus 0.05 Hz per ms = 50 Hz per second
  std::vector< double > r( 1000 );
  for ( size_t i = 0; i < r.size(); ++i )
    r[ i ] = 10.0 + 0.05 * static_cast< double >( i );
  Ramp k = pool_ramp( r, 1.0, 100.0, 500.0 );
  CHECK( k.n == 400 );
  CHECK_MSG( std::fabs( k.slope_hz_per_s - 50.0 ) < 1e-6, std::to_string( k.slope_hz_per_s ) );
  CHECK( std::fabs( k.intercept_hz - 15.0 ) < 1e-6 );
  CHECK( std::fabs( k.r2 - 1.0 ) < 1e-9 );
  // 0.5 ms samples: the slope is per second whatever the sampling
  std::vector< double > r2( 2000 );
  for ( size_t i = 0; i < r2.size(); ++i )
    r2[ i ] = 10.0 + 0.05 * 0.5 * static_cast< double >( i );
  CHECK( std::fabs( pool_ramp( r2, 0.5, 100.0, 500.0 ).slope_hz_per_s - 50.0 ) < 1e-6 );
  // flat: no slope, no explained variance
  Ramp f = pool_ramp( std::vector< double >( 500, 7.0 ), 1.0, 0, 500 );
  CHECK( std::fabs( f.slope_hz_per_s ) < 1e-9 and f.r2 == 0.0 and std::fabs( f.intercept_hz - 7.0 ) < 1e-9 );
  CHECK( pool_ramp( r, 1.0, 5000, 6000 ).n == 0 );

  // commit time: the ramp reaches 20 Hz at 200 ms (r = 10 + 0.05 t)
  CHECK( std::fabs( commit_time( r, 1.0, 20.0, 20.0 ) - 200.0 ) < 1e-9 );
  CHECK( commit_time( r, 1.0, 1000.0, 20.0 ) == -1.0 );
  // a brief excursion above the bound does not count when it is shorter than the hold; the later, sustained crossing does
  std::vector< double > e( 600, 5.0 );
  for ( size_t i = 100; i < 103; ++i )
    e[ i ] = 30.0;
  for ( size_t i = 400; i < 600; ++i )
    e[ i ] = 30.0;
  CHECK( std::fabs( commit_time( e, 1.0, 20.0, 20.0 ) - 400.0 ) < 1e-9 );
  CHECK( std::fabs( commit_time( e, 1.0, 20.0, 2.0 ) - 100.0 ) < 1e-9 );
}

int main()
{
  test_population_rate();
  test_welch();
  test_bandpass_and_phase();
  test_phase_histogram();
  test_correlogram();
  test_ramp_and_commit();
  return chk::finish( "analysis_populations_test" );
}
