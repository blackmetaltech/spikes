// "Populations" analysis (see spike/populations.h). Pure maths, no NEST, no random numbers.
#include "spike/populations.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace spike::populations
{
namespace
{
const double kPi = 3.14159265358979323846;
using cd = std::complex< double >;

size_t pow2_floor( size_t n )
{
  size_t p = 1;
  while ( p * 2 <= n )
    p *= 2;
  return p;
}
size_t pow2_ceil( size_t n )
{
  size_t p = 1;
  while ( p < n )
    p *= 2;
  return p;
}

// in-place radix-2 FFT; n must be a power of two
void fft( std::vector< cd >& a, bool inverse )
{
  const size_t n = a.size();
  for ( size_t i = 1, j = 0; i < n; ++i )
  {
    size_t bit = n >> 1;
    for ( ; j & bit; bit >>= 1 )
      j ^= bit;
    j ^= bit;
    if ( i < j )
      std::swap( a[ i ], a[ j ] );
  }
  for ( size_t len = 2; len <= n; len <<= 1 )
  {
    const double ang = 2 * kPi / static_cast< double >( len ) * ( inverse ? 1 : -1 );
    const cd wl( std::cos( ang ), std::sin( ang ) );
    for ( size_t i = 0; i < n; i += len )
    {
      cd w( 1, 0 );
      for ( size_t k = 0; k < len / 2; ++k )
      {
        const cd u = a[ i + k ], v = a[ i + k + len / 2 ] * w;
        a[ i + k ] = u + v;
        a[ i + k + len / 2 ] = u - v;
        w *= wl;
      }
    }
  }
  if ( inverse )
    for ( cd& v : a )
      v /= static_cast< double >( n );
}

double wrap_pi( double a )
{
  a = std::fmod( a + kPi, 2 * kPi );
  if ( a < 0 )
    a += 2 * kPi;
  return a - kPi;
}

// The analytic signal of the band lo..hi of x: its spectrum keeps only positive frequencies in the band, doubled; the real part is the band-passed signal, the argument its phase.
std::vector< cd > analytic_band( const std::vector< double >& x, double fs_hz, double lo_hz, double hi_hz )
{
  if ( x.empty() or not( fs_hz > 0 ) )
    return {};
  const size_t n = pow2_ceil( std::max< size_t >( 2, x.size() ) * 2 );  // zero padding to twice the length keeps the circular wrap-around away from the signal
  std::vector< cd > a( n, cd( 0, 0 ) );
  for ( size_t i = 0; i < x.size(); ++i )
    a[ i ] = x[ i ];
  fft( a, false );
  for ( size_t k = 0; k < n; ++k )
  {
    const double f = static_cast< double >( k ) * fs_hz / static_cast< double >( n );
    const bool keep = k <= n / 2 and f >= lo_hz and f <= hi_hz;
    a[ k ] = keep ? a[ k ] * ( k == 0 or k == n / 2 ? 1.0 : 2.0 ) : cd( 0, 0 );
  }
  fft( a, true );
  a.resize( x.size() );
  return a;
}
} // namespace

std::vector< double > population_rate( const std::vector< double >& t, int n_neurons, double t0, double t1, double bin_ms )
{
  if ( n_neurons <= 0 or not( bin_ms > 0 ) or not( t1 > t0 ) )
    return {};
  const size_t nb = static_cast< size_t >( std::floor( ( t1 - t0 ) / bin_ms + 1e-9 ) );
  std::vector< double > r( nb, 0.0 );
  for ( double s : t )
  {
    if ( s < t0 )
      continue;
    const size_t b = static_cast< size_t >( std::floor( ( s - t0 ) / bin_ms ) );
    if ( b < nb )
      r[ b ] += 1.0;
  }
  const double scale = 1000.0 / ( bin_ms * n_neurons );
  for ( double& v : r )
    v *= scale;
  return r;
}

Spectrum welch_spectrum( const std::vector< double >& x, double fs_hz, int segment_len )
{
  Spectrum s;
  if ( segment_len < 4 or not( fs_hz > 0 ) )
    return s;
  const size_t L = pow2_floor( static_cast< size_t >( segment_len ) );
  s.df_hz = fs_hz / static_cast< double >( L );
  if ( x.size() < L )
    return s;
  std::vector< double > w( L );
  double wss = 0;
  for ( size_t i = 0; i < L; ++i )
  {
    w[ i ] = 0.5 - 0.5 * std::cos( 2 * kPi * static_cast< double >( i ) / static_cast< double >( L ) );  // periodic Hann
    wss += w[ i ] * w[ i ];
  }
  const size_t half = L / 2, hop = std::max< size_t >( 1, L / 2 );
  std::vector< double > acc( half + 1, 0.0 );
  for ( size_t start = 0; start + L <= x.size(); start += hop )
  {
    double m = 0;
    for ( size_t i = 0; i < L; ++i )
      m += x[ start + i ];
    m /= static_cast< double >( L );
    std::vector< cd > a( L );
    for ( size_t i = 0; i < L; ++i )
      a[ i ] = ( x[ start + i ] - m ) * w[ i ];
    fft( a, false );
    for ( size_t k = 0; k <= half; ++k )
      acc[ k ] += std::norm( a[ k ] );
    ++s.n_segments;
  }
  s.freq_hz.resize( half + 1 );
  s.power.resize( half + 1 );
  for ( size_t k = 0; k <= half; ++k )
  {
    s.freq_hz[ k ] = static_cast< double >( k ) * s.df_hz;
    const double one_sided = ( k == 0 or k == half ) ? 1.0 : 2.0;
    s.power[ k ] = one_sided * acc[ k ] / ( static_cast< double >( s.n_segments ) * fs_hz * wss );
  }
  return s;
}

double peak_frequency( const Spectrum& s, double lo, double hi )
{
  double best = -1, f = 0;
  for ( size_t k = 0; k < s.freq_hz.size(); ++k )
    if ( s.freq_hz[ k ] >= lo and s.freq_hz[ k ] <= hi and s.power[ k ] > best )
    {
      best = s.power[ k ];
      f = s.freq_hz[ k ];
    }
  return best < 0 ? 0.0 : f;
}

double band_power( const Spectrum& s, double lo, double hi )
{
  double p = 0;
  for ( size_t k = 0; k < s.freq_hz.size(); ++k )
    if ( s.freq_hz[ k ] >= lo and s.freq_hz[ k ] <= hi )
      p += s.power[ k ] * s.df_hz;
  return p;
}

std::vector< double > bandpass_zero_phase( const std::vector< double >& x, double fs_hz, double lo_hz, double hi_hz )
{
  auto a = analytic_band( x, fs_hz, lo_hz, hi_hz );
  std::vector< double > out( a.size() );
  for ( size_t i = 0; i < a.size(); ++i )
    out[ i ] = a[ i ].real();
  return out;
}

std::vector< double > analytic_phase( const std::vector< double >& x, double fs_hz, double lo_hz, double hi_hz )
{
  auto a = analytic_band( x, fs_hz, lo_hz, hi_hz );
  std::vector< double > out( a.size() );
  for ( size_t i = 0; i < a.size(); ++i )
    out[ i ] = std::arg( a[ i ] );
  return out;
}

PhaseHistogram spike_phase_histogram( const std::vector< double >& spikes, const std::vector< double >& phase, double t0_ms, double dt_ms, int n_bins )
{
  PhaseHistogram h;
  h.counts.assign( static_cast< size_t >( std::max( 1, n_bins ) ), 0.0 );
  if ( phase.empty() or not( dt_ms > 0 ) )
    return h;
  double cx = 0, cy = 0;
  for ( double t : spikes )
  {
    const double pos = ( t - t0_ms ) / dt_ms + 1e-9;
    if ( pos < 0 )
      continue;
    const size_t i = static_cast< size_t >( std::floor( pos ) );
    if ( i >= phase.size() )
      continue;
    const double p = wrap_pi( phase[ i ] );
    size_t b = static_cast< size_t >( std::floor( ( p + kPi ) / ( 2 * kPi ) * static_cast< double >( h.counts.size() ) ) );
    b = std::min( b, h.counts.size() - 1 );
    h.counts[ b ] += 1.0;
    cx += std::cos( p );
    cy += std::sin( p );
    ++h.n;
  }
  if ( h.n == 0 )
    return h;
  const double n = static_cast< double >( h.n );
  const double R = std::sqrt( cx * cx + cy * cy ) / n;
  h.plv = R;
  h.mean_phase = std::atan2( cy, cx );
  if ( h.n >= 2 )
  {
    // Rayleigh test with Zar's small-sample correction (Zar 1999, eq. 27.4)
    const double Z = n * R * R;
    const double p = std::exp( std::sqrt( 1 + 4 * n + 4 * ( n * n - Z * n ) ) - ( 1 + 2 * n ) );
    h.rayleigh_p = std::min( 1.0, std::max( 0.0, p ) );
  }
  return h;
}

Correlogram shuffle_corrected_correlogram( const std::vector< std::vector< double > >& a, const std::vector< std::vector< double > >& b, double max_lag_ms, double bin_ms )
{
  Correlogram c;
  c.bin_ms = bin_ms;
  if ( not( bin_ms > 0 ) or not( max_lag_ms >= 0 ) )
    return c;
  const int half = static_cast< int >( std::floor( max_lag_ms / bin_ms + 1e-9 ) );
  const size_t nb = static_cast< size_t >( 2 * half + 1 );
  c.lag_ms.resize( nb );
  for ( size_t i = 0; i < nb; ++i )
    c.lag_ms[ i ] = ( static_cast< double >( i ) - half ) * bin_ms;
  c.raw.assign( nb, 0.0 );
  c.predictor.assign( nb, 0.0 );
  c.corrected.assign( nb, 0.0 );
  const size_t n = std::min( a.size(), b.size() );
  c.n_trials = static_cast< int >( n );
  if ( n == 0 )
    return c;
  // counts coincidences of every spike of `x` with the spikes of `y` within max_lag; bins are centred on multiples of bin_ms
  auto accumulate = [ & ]( const std::vector< double >& x, const std::vector< double >& y, std::vector< double >& out ) {
    for ( double tx : x )
      for ( double ty : y )
      {
        const double lag = ty - tx;
        if ( lag < -max_lag_ms - 0.5 * bin_ms or lag > max_lag_ms + 0.5 * bin_ms )
          continue;
        const long bi = std::lround( lag / bin_ms ) + half;
        if ( bi >= 0 and static_cast< size_t >( bi ) < nb )
          out[ static_cast< size_t >( bi ) ] += 1.0;
      }
  };
  for ( size_t i = 0; i < n; ++i )
    accumulate( a[ i ], b[ i ], c.raw );
  for ( double& v : c.raw )
    v /= static_cast< double >( n );
  if ( n >= 2 )
  {
    for ( size_t i = 0; i < n; ++i )
      for ( size_t j = 0; j < n; ++j )
        if ( i != j )
          accumulate( a[ i ], b[ j ], c.predictor );
    for ( double& v : c.predictor )
      v /= static_cast< double >( n * ( n - 1 ) );
  }
  for ( size_t i = 0; i < nb; ++i )
    c.corrected[ i ] = c.raw[ i ] - c.predictor[ i ];
  return c;
}

Ramp pool_ramp( const std::vector< double >& rate, double dt_ms, double from_ms, double to_ms )
{
  Ramp r;
  if ( not( dt_ms > 0 ) )
    return r;
  const long i0 = std::max< long >( 0, std::lround( std::ceil( from_ms / dt_ms - 1e-9 ) ) );
  const long i1 = std::min< long >( static_cast< long >( rate.size() ), std::lround( std::ceil( to_ms / dt_ms - 1e-9 ) ) );
  if ( i1 - i0 < 2 )
  {
    r.n = static_cast< int >( std::max< long >( 0, i1 - i0 ) );
    return r;
  }
  const double n = static_cast< double >( i1 - i0 );
  double sx = 0, sy = 0, sxx = 0, sxy = 0, syy = 0;
  for ( long i = i0; i < i1; ++i )
  {
    const double x = static_cast< double >( i - i0 ) * dt_ms / 1000.0, y = rate[ static_cast< size_t >( i ) ];  // x in seconds from the window start
    sx += x;
    sy += y;
    sxx += x * x;
    sxy += x * y;
    syy += y * y;
  }
  const double vx = sxx - sx * sx / n, vy = syy - sy * sy / n, cxy = sxy - sx * sy / n;
  r.n = static_cast< int >( n );
  r.slope_hz_per_s = vx > 0 ? cxy / vx : 0.0;
  r.intercept_hz = sy / n - r.slope_hz_per_s * sx / n;
  r.r2 = ( vx > 0 and vy > 1e-12 ) ? std::min( 1.0, cxy * cxy / ( vx * vy ) ) : 0.0;
  return r;
}

double commit_time( const std::vector< double >& rate, double dt_ms, double bound, double hold_ms )
{
  if ( not( dt_ms > 0 ) )
    return -1.0;
  const size_t need = static_cast< size_t >( std::max( 1.0, std::ceil( hold_ms / dt_ms - 1e-9 ) ) );
  size_t run = 0;
  for ( size_t i = 0; i < rate.size(); ++i )
  {
    run = rate[ i ] >= bound ? run + 1 : 0;
    if ( run >= need )
      return static_cast< double >( i + 1 - run ) * dt_ms;
  }
  return -1.0;
}

} // namespace spike::populations
