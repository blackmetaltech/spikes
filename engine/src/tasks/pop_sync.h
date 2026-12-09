// Shared pieces of the two synchrony levels of the Populations chapter (p_gamma, p_coincide; docs/superpowers/specs/2026-12-09-populations-design.md, research/populations.md
// sections 2, 3, 6.1, 6.2): population rate series from the per-millisecond counts of a motor channel, the irregularity of single cells, the lag between two population rates, and
// the readouts the three instruments of the lab (LFP proxy and spectrum, spike-phase histogram, shuffle-corrected cross-correlogram) draw.
// The Godot side only draws: everything below is computed here, deterministically, from what the run has recorded (Meas), with the functions of spike/populations.h.
//
// HONESTY CONTRACT: as pop_trials.h. The thresholds live in the judges; nothing here says a number to the player.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "spike/populations.h"
#include "pop_trials.h"

namespace spike::tasks::pop
{
using namespace bestiary;
using namespace tl;

/// Mean rate per cell (Hz) of the motor channel `ch` in 1 ms bins over [t0, t1) ms.
inline std::vector< double > rate_series( const Meas& m, const std::string& ch, double t0, double t1 )
{
  std::vector< double > r;
  const auto it = m.cnt.find( ch );
  if ( it == m.cnt.end() ) return r;
  const auto p = m.pool.find( ch );
  const double cells = std::max( 1.0, p == m.pool.end() ? 1.0 : p->second );
  for ( long k = std::max( 0L, static_cast< long >( t0 ) ); k < static_cast< long >( t1 ) && k < static_cast< long >( it->second.size() ); ++k )
    r.push_back( static_cast< double >( it->second[ static_cast< size_t >( k ) ] ) / cells * 1000.0 );
  return r;
}

/// Spike times (ms) of every tracked cell of `ch` in [t0, t1), by cell.
inline std::map< int, std::vector< double > > spikes_by_cell( const Meas& m, const std::string& ch, double t0, double t1 )
{
  std::map< int, std::vector< double > > by;
  const auto it = m.spk.find( ch );
  if ( it == m.spk.end() ) return by;
  for ( const auto& [ t, n ] : it->second )
    if ( t >= t0 && t < t1 ) by[ n ].push_back( static_cast< double >( t ) );
  return by;
}

/// Mean coefficient of variation of the inter-spike intervals over the cells that fired at least `min_spikes` times in the window (-1 when no cell did).
inline double mean_cv( const std::map< int, std::vector< double > >& by, size_t min_spikes )
{
  double s = 0;
  int n = 0;
  for ( const auto& [ cell, v ] : by )
  {
    if ( v.size() < min_spikes ) continue;
    double mu = 0, var = 0;
    for ( size_t i = 1; i < v.size(); ++i ) mu += v[ i ] - v[ i - 1 ];
    mu /= static_cast< double >( v.size() - 1 );
    if ( mu <= 0 ) continue;
    for ( size_t i = 1; i < v.size(); ++i ) var += ( v[ i ] - v[ i - 1 ] - mu ) * ( v[ i ] - v[ i - 1 ] - mu );
    var /= static_cast< double >( v.size() - 1 );
    s += std::sqrt( var ) / mu;
    ++n;
  }
  return n ? s / n : -1.0;
}

/// How far `b` follows `a` (ms, positive: b comes after a): the centre of mass of the positive part of the cross-correlation of the mean-removed series over lags of +-max_lag ms (a correlation at
/// one-millisecond resolution has no sub-millisecond lag; the centre of mass has). 0 for a flat series or when nothing correlates.
inline double follow_lag( const std::vector< double >& a, const std::vector< double >& b, int max_lag )
{
  const size_t n = std::min( a.size(), b.size() );
  if ( n < static_cast< size_t >( 4 * max_lag + 4 ) ) return 0.0;
  double ma = 0, mb = 0;
  for ( size_t k = 0; k < n; ++k ) { ma += a[ k ]; mb += b[ k ]; }
  ma /= static_cast< double >( n );
  mb /= static_cast< double >( n );
  double sw = 0, swl = 0;
  for ( int lag = -max_lag; lag <= max_lag; ++lag )
  {
    double c = 0;
    for ( size_t k = static_cast< size_t >( max_lag ); k + static_cast< size_t >( max_lag ) < n; ++k )
      c += ( a[ k ] - ma ) * ( b[ static_cast< size_t >( static_cast< long >( k ) + lag ) ] - mb );
    if ( c > 0 ) { sw += c; swl += c * lag; }
  }
  return sw > 0 ? swl / sw : 0.0;
}

/// Peak of the spectrum in [lo, hi] Hz and its power over the median power of 2 to 150 Hz (the prominence of the research note).
struct Peak
{
  double hz = 0, prominence = 0;
  int segments = 0;
};
inline Peak spectrum_peak( const std::vector< double >& rate, double lo_hz, double hi_hz, int segment = 512 )
{
  Peak p;
  const populations::Spectrum s = populations::welch_spectrum( rate, 1000.0, segment );
  p.segments = s.n_segments;
  if ( s.n_segments == 0 ) return p;
  p.hz = populations::peak_frequency( s, lo_hz, hi_hz );
  std::vector< double > pw;
  double pk = 0;
  for ( size_t k = 0; k < s.freq_hz.size(); ++k )
  {
    if ( s.freq_hz[ k ] >= 2.0 && s.freq_hz[ k ] <= 150.0 ) pw.push_back( s.power[ k ] );
    if ( p.hz > 0 && s.freq_hz[ k ] == p.hz ) pk = s.power[ k ];
  }
  std::sort( pw.begin(), pw.end() );
  const double med = pw.empty() ? 0.0 : pw[ pw.size() / 2 ];
  p.prominence = med > 0 ? pk / med : 0.0;
  return p;
}

/// The populations (indices) of the cells an input channel reaches.
inline std::set< int > input_pops( const Structure& st, const std::string& ch )
{
  std::set< int > r;
  for ( const auto& c : st.inputs )
    if ( c.name == ch ) r = pops_of_cells( st, c.neurons );
  return r;
}

}  // namespace spike::tasks::pop
