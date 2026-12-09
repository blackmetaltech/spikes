// Scaffolding for the Populations chapter (docs/superpowers/specs/2026-12-09-populations-design.md, research/populations.md): levels whose world is a run of TRIALS.
// A trial is an inhibitory reset (a hyperpolarising current on every cell, evidence off), a silent gap, then the evidence stream for a fixed time. The reference cells carry no state from
// one trial to the next (the reset and the gap clear it; a circuit with much slower synapses would carry some), and the evidence of every trial is drawn from the generator's own random stream, so the trials are independent.
// The judge reads, per trial, the rate of the two pools in bins and the first time one pool holds above a bound while the other stays well below it (the commit time of
// populations::commit_time: that is the reaction time, and the pool that commits is the choice).
//
// HONESTY CONTRACT (docs/ROADMAP.md): the mechanism is read from Engine::structure() (mech), verdicts and hint tiers 1-3 carry no number, the thresholds live in the judge.
#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "spike/populations.h"
#include "theory.h"

namespace spike::tasks::pop
{
using namespace bestiary;
using namespace tl;

constexpr double kResetMs = 80, kGapMs = 70, kStimMs = 600, kTrialMs = kResetMs + kGapMs + kStimMs, kTailMs = 20;
constexpr double kBaseHz = 40.0;     // the evidence stream's base rate (Hz); the level owns it, whatever the circuit file says
constexpr double kResetPa = -800.0;  // the reset current (pA): a cell of 250 pF and 25 nS is held far below rest, and the synaptic conductances decay in the silent gap
constexpr double kBinMs = 20.0, kBoundHz = 20.0, kLoserShare = 0.5, kHoldMs = 60.0;

/// A plan: the signed coherences of the trials in order (stream A is the stronger one when positive; 0 has no direction).
inline Schedule plan( const std::vector< double >& coherences )
{
  Schedule s;
  s.dur = kTrialMs * static_cast< double >( coherences.size() ) + kTailMs;
  for ( size_t i = 0; i < coherences.size(); ++i )
  {
    const double t0 = static_cast< double >( i ) * kTrialMs + kResetMs + kGapMs;
    s.segs.push_back( { "evidence", t0, t0 + kStimMs, coherences[ i ] } );
    s.wins.push_back( { "t" + std::to_string( i ), t0, t0 + kStimMs } );
  }
  return s;
}
/// Fills Meas::extra: "n", and "c<i>" (the signed coherence of trial i).
inline void note_plan( const Schedule& s, std::map< std::string, double >& extra )
{
  extra[ "n" ] = static_cast< double >( s.wins.size() );
  for ( size_t i = 0; i < s.segs.size(); ++i ) extra[ "c" + std::to_string( i ) ] = s.segs[ i ].v;
}
/// Shuffle which trial gets which coherence, from the episode seed (Fisher-Yates on xorshift64).
inline void shuffle_plan( Schedule& s, uint64_t seed )
{
  std::vector< double > v;
  for ( const auto& g : s.segs ) v.push_back( g.v );
  uint64_t x = 0x9E3779B97F4A7C15ULL ^ ( seed * 0xBF58476D1CE4E5B9ULL + 1 );
  auto next = [ & ]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
  for ( int k = 0; k < 4; ++k ) next();
  for ( size_t i = v.size(); i > 1; --i ) std::swap( v[ i - 1 ], v[ next() % i ] );
  for ( size_t i = 0; i < s.segs.size(); ++i ) s.segs[ i ].v = v[ i ];
}

/// Rate of a pool per cell (Hz) in bins of kBinMs over [t0, t0 + len).
inline std::vector< double > pool_series( const Meas& m, const std::string& ch, double t0, double len )
{
  std::vector< double > r;
  const auto it = m.pool.find( ch );
  const double cells = std::max( 1.0, it == m.pool.end() ? 1.0 : it->second );
  for ( double t = t0; t + kBinMs <= t0 + len + 1e-9; t += kBinMs ) r.push_back( m.sum( ch, t, t + kBinMs ) / ( kBinMs / 1000.0 ) / cells );
  return r;
}
/// The first time (ms from the start of the evidence) the pool `x` has held at or above the bound for kHoldMs while the pool `y` stayed under kLoserShare of it; -1 if never.
inline double commit_of( const std::vector< double >& x, const std::vector< double >& y, bool need_loser )
{
  std::vector< double > ind( x.size(), 0.0 );
  for ( size_t k = 0; k < x.size(); ++k ) ind[ k ] = x[ k ] >= kBoundHz && ( !need_loser || y[ k ] <= kLoserShare * x[ k ] ) ? 1.0 : 0.0;
  return populations::commit_time( ind, kBinMs, 0.5, kHoldMs );
}
struct Outcome
{
  double c = 0;            // signed coherence of the trial
  bool commit = false;
  int choice = -1;         // 0: pool a, 1: pool b
  double rt = -1;          // ms from the start of the evidence
  bool correct = false;
  double ta = -1, tb = -1;
};
/// The outcome of trial `i` (a competition: the committed pool must be well above the other).
inline Outcome outcome_of( const Meas& m, size_t i )
{
  Outcome o;
  const Win* w = m.win( "t" + std::to_string( i ) );
  auto it = m.extra.find( "c" + std::to_string( i ) );
  if ( !w || it == m.extra.end() ) return o;
  o.c = it->second;
  const auto ra = pool_series( m, "a", w->t0, w->t1 - w->t0 ), rb = pool_series( m, "b", w->t0, w->t1 - w->t0 );
  o.ta = commit_of( ra, rb, true );
  o.tb = commit_of( rb, ra, true );
  if ( o.ta < 0 && o.tb < 0 ) return o;
  o.commit = true;
  o.choice = o.tb < 0 || ( o.ta >= 0 && o.ta <= o.tb ) ? 0 : 1;
  o.rt = o.choice == 0 ? o.ta : o.tb;
  o.correct = o.c != 0 && ( o.choice == 0 ) == ( o.c > 0 );
  return o;
}

/// Exact two-sided binomial p-value of k successes in n trials at probability 1/2 (the sum of the probabilities no larger than that of k).
inline double binomial_p( int k, int n )
{
  if ( n <= 0 ) return 1.0;
  std::vector< double > p( static_cast< size_t >( n ) + 1 );
  double lc = 0;   // log of the binomial coefficient, built up
  for ( int j = 0; j <= n; ++j )
  {
    if ( j > 0 ) lc += std::log( static_cast< double >( n - j + 1 ) ) - std::log( static_cast< double >( j ) );
    p[ static_cast< size_t >( j ) ] = std::exp( lc - n * std::log( 2.0 ) );
  }
  double s = 0;
  for ( double x : p )
    if ( x <= p[ static_cast< size_t >( k ) ] * ( 1.0 + 1e-9 ) ) s += x;
  return std::min( 1.0, s );
}

/// The populations (indices into Structure::populations) of the cells in `neurons`.
inline std::set< int > pops_of_cells( const Structure& st, const std::vector< int32_t >& neurons )
{
  std::set< int > r;
  for ( int32_t n : neurons )
    for ( size_t p = 0; p < st.populations.size(); ++p )
      if ( n >= st.populations[ p ].first_index && n < st.populations[ p ].first_index + st.populations[ p ].n ) r.insert( static_cast< int >( p ) );
  return r;
}
/// The populations that stream A and stream B of the evidence input `ch` reach (stream B: `neurons_b`; stream A: the rest).
inline void evidence_streams( const Structure& st, const std::string& ch, std::set< int >& A, std::set< int >& B, bool& is_evidence )
{
  A.clear();
  B.clear();
  is_evidence = false;
  for ( const auto& c : st.inputs )
  {
    if ( c.name != ch ) continue;
    is_evidence = c.kind == "evidence_poisson";
    std::vector< int32_t > a;
    const std::set< int32_t > nb( c.neurons_b.begin(), c.neurons_b.end() );
    for ( int32_t n : c.neurons )
      if ( !nb.count( n ) ) a.push_back( n );
    A = pops_of_cells( st, a );
    B = pops_of_cells( st, c.neurons_b );
  }
}
inline std::vector< int > vec_of( const std::set< int >& s ) { return std::vector< int >( s.begin(), s.end() ); }

/// The scripted world of a trial run: Scripted with the trial machinery in drive().
class Trials : public Scripted
{
public:
  explicit Trials( Spec s ) : Scripted( std::move( s ) ) {}
  void reset( uint64_t seed ) override
  {
    Scripted::reset( seed );
    phase_ = -1;
    done_ = 0;
    saved_.clear();
    reset_on_ = false;
  }

protected:
  void drive( Engine& e, double ) override
  {
    if ( !kicked_ )
    {
      kicked_ = true;
      for ( const auto& [ ch, params ] : s_.stimuli )
        for ( const auto& [ key, v ] : params ) e.set_input_param( ch, key, v );
      on_start( e );
    }
    const size_t n = cur_.segs.size();
    const long i = static_cast< long >( t_ / kTrialMs );
    int phase = 3;   // after the last trial: evidence off, no reset
    if ( i < static_cast< long >( n ) )
    {
      const double local = t_ - static_cast< double >( i ) * kTrialMs;
      phase = local < kResetMs ? 0 : ( local < kResetMs + kGapMs ? 1 : 2 );
    }
    const int key = phase == 3 ? 3 : static_cast< int >( i ) * 4 + phase;
    if ( key == phase_ ) return;
    phase_ = key;
    if ( phase == 0 && !reset_on_ )
    {
      saved_.clear();
      for ( int32_t k = 0; k < e.neuron_count(); ++k )
      {
        const double v = e.neuron_state( k, "I_e" );
        if ( !std::isfinite( v ) ) continue;
        saved_.push_back( { k, v } );
        e.set_neuron_param( k, "I_e", kResetPa );
      }
      reset_on_ = true;
    }
    if ( phase != 0 && reset_on_ )
    {
      for ( const auto& [ k, v ] : saved_ ) e.set_neuron_param( k, "I_e", v );
      reset_on_ = false;
    }
    for ( const auto& ch : info_.sensors )
    {
      if ( phase == 2 ) e.set_input( ch, cur_.segs[ static_cast< size_t >( i ) ].v );
      e.set_input_param( ch, "base_hz", phase == 2 ? kBaseHz : 0.0 );
    }
  }
  /// Publish the layout (trial_ms, reset_ms, gap_ms, stim_ms, bound_hz, bin_ms, hold_ms) and the finished trials to the lab: readouts r<i>_c (signed coherence), r<i>_choice (0 a, 1 b, -1 none), r<i>_rt (ms, -1 none), r<i>_ok (1 right, 0 wrong, -1 no direction).
  void on_observe() override
  {
    // the layout of a trial, so that the lab draws the level's own numbers and hardcodes none of them
    readouts_[ "trial_ms" ] = kTrialMs;
    readouts_[ "reset_ms" ] = kResetMs;
    readouts_[ "gap_ms" ] = kGapMs;
    readouts_[ "stim_ms" ] = kStimMs;
    readouts_[ "bound_hz" ] = kBoundHz;
    readouts_[ "bin_ms" ] = kBinMs;
    readouts_[ "hold_ms" ] = kHoldMs;
    while ( done_ < static_cast< int >( cur_.segs.size() ) && t_ >= cur_.segs[ static_cast< size_t >( done_ ) ].t1 - 1e-6 )
    {
      const Outcome o = outcome_of( measure(), static_cast< size_t >( done_ ) );
      const std::string k = "r" + std::to_string( done_ );
      readouts_[ k + "_c" ] = o.c;
      readouts_[ k + "_choice" ] = o.choice;
      readouts_[ k + "_rt" ] = o.rt;
      readouts_[ k + "_ok" ] = o.c == 0 ? -1.0 : ( o.correct ? 1.0 : 0.0 );
      ++done_;
      readouts_[ "trials_done" ] = done_;
      readouts_[ "trials_total" ] = static_cast< double >( cur_.segs.size() );
    }
  }

private:
  int phase_ = -1, done_ = 0;
  bool reset_on_ = false;
  std::vector< std::pair< int32_t, double > > saved_;
};

}  // namespace spike::tasks::pop
