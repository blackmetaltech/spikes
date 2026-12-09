// Task "p_decide" (populations chapter, concept "decision_network"): two pools of spiking cells that compete. Each hears its own stream of evidence and excites itself, and both drive a
// pool of interneurons that inhibits both: the pool that is ahead pulls away and the other is silenced. Accuracy rises with the clarity of the evidence, the time to commit grows as the
// evidence gets weaker, and with no evidence at all neither answer is a strong favourite (the check cannot prove a coin flip, see 'chance').
//
// WORLD (trials of 750 ms: an inhibitory reset, a silent gap, then 600 ms of evidence; sensor 'evidence' is an evidence_poisson input, motors 'a' and 'b' read the two pools).
//   full: 48 trials: 22 with coherence 0, 6 at 0.04, 8 at 0.12, 6 at 0.3 and 6 at 0.7, in an order drawn from the episode seed, the stronger stream alternating between A and B. Quick: 28 trials: 10 at 0,
//   4 at 0.04, 8 at 0.12, 3 each at 0.3 and 0.7 (the quick plan is the cost of the CHECK, about 3 s). A choice is the pool that rises to the bound (20 Hz per cell) while the other stays under half of it,
//   held 60 ms; the reaction time is when that began, counted from the start of the evidence (no latency, no motor time), and it is the mean over the trials that committed (conditional on commitment).
// SCORING (high: coherence 0.3 and 0.7; weak: 0.12; faint: 0.04; zero: coherence 0)
//   commit    at least a large share of the high trials end in a choice (the pools settle)
//   accuracy  at least a large share of the high trials end in the right choice
//   sense     the weak trials (0.12) are right in all but one of the eight (the small difference is picked up). The faint trials (0.04) are NOT scored: the reference is right on about seven in ten of them,
//             and telling that from a guess would take about 46 trials at 0.04 alone; they are measured (accuracy_faint) and shown, and they feed 'slow' and 'chance'. An earlier version pooled 0.04 with
//             0.12, which a circuit at chance on 0.04 and perfect on 0.12 passed with 0.75 against a line of 0.6
//   slow      the mean reaction time of the low trials (0.04 and 0.12; at least two must commit) is a clear multiple of the high ones' (the pools integrate; a relay decides as fast for weak evidence as for strong)
//   chance    at zero coherence at least half of the trials commit, and the choices of pool 'a' versus pool 'b' over the zero and the faint trials together (the stronger stream alternates, so a fair circuit
//             picks 'a' half of the time) pass an exact two-sided binomial test at probability 1/2. This catches a strong favourite (about four trials in five in the full episode), not a mild one: a 70/30
//             favourite passes. It is "no strong favourite", not "a coin flip"
// MECHANISM (Engine::structure()): as p_accumulate (spiking pools, each hears only its own stream, each feeds back on itself), and the competition is made by ONE pool of interneurons that both
// pools excite and that inhibits both (two private interneuron pools, A to I1 to B and B to I2 to A, are refused); a direct inhibitory projection between the two pools, or a stream that reaches the other pool,
// is a comparator of the inputs and is refused.
// Biology: Wang 2002 (an attractor network with recurrent excitation and shared inhibition gives the psychometric function and the reaction times of the random-dot task); Gold and Shadlen 2007.
#include "pop_trials.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_p_decide();
namespace
{
using namespace bestiary;
using namespace tl;
using namespace pop;

Schedule full_plan()
{
  std::vector< double > v;
  for ( int k = 0; k < 22; ++k ) v.push_back( 0.0 );
  for ( auto [ c, n ] : { std::pair< double, int >{ 0.04, 6 }, { 0.12, 8 }, { 0.3, 6 }, { 0.7, 6 } } )
    for ( int k = 0; k < n; ++k ) v.push_back( k % 2 == 0 ? c : -c );
  return plan( v );
}
Schedule quick_plan()
{
  std::vector< double > v;
  for ( int k = 0; k < 10; ++k ) v.push_back( 0.0 );
  for ( auto [ c, n ] : { std::pair< double, int >{ 0.04, 4 }, { 0.12, 8 }, { 0.3, 3 }, { 0.7, 3 } } )
    for ( int k = 0; k < n; ++k ) v.push_back( k % 2 == 0 ? c : -c );
  return plan( v );
}

Spec spec()
{
  Spec s;
  s.kind = "task";
  auto& i = s.info;
  i.id = "p_decide";
  i.title = "Two pools, one decision";
  i.brief = "Evidence arrives on the 'evidence' sensor as two noisy streams, one for each of two answers. The stronger stream is the right answer, and how much stronger changes from trial to trial, "
            "down to no difference at all. Each trial starts after a reset and a silent gap. Build two pools of spiking cells that decide. Each pool hears its own stream, excites itself and adds up what it hears. "
            "The two pools compete through a third pool of interneurons that both of them drive and that inhibits both: when one pool pulls ahead it holds the other down. The pool that wins is the answer, and "
            "the time it takes to win is the reaction time. Clearer evidence should give a more accurate answer and a faster one. With no evidence at all neither answer should be a strong favourite. "
            "'a' reads one pool and 'b' reads the other. A circuit that compares the two streams directly, or that only follows its input, is not a decision network.";
  i.chapter = "populations";
  i.view = "pools";
  i.sensors = { "evidence" };
  i.motors = { "a", "b" };
  i.duration_ms = kTrialMs * 48 + kTailMs;
  i.concepts_new = { "decision_network" };
  i.concepts_used = { "accumulation", "rate_competition", "inhibition" };
  i.par_neurons = 100;
  i.default_model = "iaf_cond_exp";
  i.kinds = { { "evidence", in_kind( "evidence_poisson", 0.3, 3.0 ) }, { "a", micro::rate() }, { "b", micro::rate() } };
  s.stimuli = { { "evidence", { { "base_hz", kBaseHz } } } };
  i.recipe = "Pools A and B of 40 iaf_cond_exp cells each and a pool I of 20 (C_m 250, g_L 25, E_L -70, V_th -50, V_reset -60, t_ref 2, E_ex 0, E_in -80, tau_syn_ex 40 for A and B, 5 for I, tau_syn_in 8). "
             "The evidence goes to pool A (stream one) and pool B (stream two) with weight 3. Pairwise Bernoulli connections, p 0.5, delay 1: A to A and B to B at 0.3 nS, A to I and B to I at 1.5, I to A and I to B at -4. "
             "A trial is a reset of 80 ms, a gap of 70 ms and 600 ms of evidence at 40 Hz per cell, one stream at 40 (1 + c) and the other at 40 (1 - c). The winner rises past 20 Hz and the other stays near 0.";
  i.note = { "How a population commits",
    "In a random-dot motion task, monkeys judge the direction of moving dots. The more of the dots move together, the more often they are right and the faster they decide, and the firing of cells in a "
    "parietal area ramps up to a level at the time of the choice. Three accounts give these curves. In drift-diffusion, one accumulator adds up the difference between the two streams and the choice is made "
    "when it reaches a bound. In competing attractor pools, two pools that excite themselves and share inhibition compete, as in this level; the slow part is the recurrent excitation. In urgency models, "
    "a signal that grows with time pushes the choice, so that evidence that comes late counts for less. This level scores the curves, so it accepts any circuit that makes them in the way the brief describes. "
    "It does not say that the brain decides by this one wiring. What the model leaves out: the decision time is counted from the start of the evidence, with no latency and no motor time, and it is the mean over "
    "the trials that ended in a choice. The bound is a game value. The shape of the curves matches, not the milliseconds. Coherence is the game's own scale, and these pools are more sensitive than monkeys: "
    "the strongest evidence here (0.7) is above the strongest that monkeys were given (51.2 percent), and the pools here are right about seven times in ten at 0.04, where the thresholds of monkeys were around 6 percent. "
    "The check cannot prove a coin flip with no evidence: it catches a pool that wins about four trials in five, not a mild favourite.",
    "Wang XJ (2002) Neuron 36:955-968, doi:10.1016/s0896-6273(02)01092-9, PMID 12467598; Roitman JD, Shadlen MN (2002) J Neurosci 22:9475-9489, doi:10.1523/JNEUROSCI.22-21-09475.2002, PMID 12417672; "
    "Gold JI, Shadlen MN (2007) Annu Rev Neurosci 30:535-574, doi:10.1146/annurev.neuro.29.051605.113038, PMID 17600525" };
  s.schedule = [ & ]( bool quick ) { return quick ? quick_plan() : full_plan(); };
  s.reseed = []( Schedule& c, uint64_t seed, std::map< std::string, double >& extra ) {
    shuffle_plan( c, seed );
    note_plan( c, extra );
  };
  s.mech_e = []( const Graph& g, Engine& e ) -> std::string {
    const auto A = g.out_pops( "a" ), B = g.out_pops( "b" );
    if ( A.empty() || B.empty() ) return "";
    for ( int p : A ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about pools of spiking cells that decide: use spiking cells, not rate units.";
    for ( int p : B ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about pools of spiking cells that decide: use spiking cells, not rate units.";
    if ( Graph::overlap( A, B ) ) return "'a' and 'b' read the same pool: the two answers need a pool each.";
    std::set< int > sa, sb;
    bool ev = false;
    evidence_streams( g.st, "evidence", sa, sb, ev );
    if ( !ev || sb.empty() ) return "The 'evidence' sensor has to be an evidence input with two streams: one stream for each pool.";
    const std::set< int > setA( A.begin(), A.end() ), setB( B.begin(), B.end() );
    auto inside = []( const std::set< int >& x, const std::set< int >& pool ) { for ( int p : x ) if ( !pool.count( p ) ) return false; return !x.empty(); };
    if ( !inside( sa, setA ) || !inside( sb, setB ) )
      return "Each pool has to hear its own stream and nothing else: the first stream goes to the pool 'a' reads and the second to the pool 'b' reads, and the evidence reaches no other cells. "
             "A cell that hears both streams, or a cell that compares them, is a comparator of the inputs, and the competition has to be made by the pools.";
    if ( e.input_weight( "evidence" ) <= 0.0 ) return "The evidence has to excite the pools: give the sensor a positive weight. The competition is made by the pools, not by the input.";
    auto selfex = [ & ]( const std::vector< int >& P, const std::vector< int >& other ) {
      if ( g.edge( P, P, +1 ) ) return true;
      for ( size_t x = 0; x < g.st.populations.size(); ++x )
      {
        const std::vector< int > X = { static_cast< int >( x ) };
        if ( Graph::overlap( X, P ) || Graph::overlap( X, other ) ) continue;
        if ( g.edge( P, X, +1 ) && g.edge( X, P, +1 ) ) return true;
      }
      return false;
    };
    if ( !selfex( A, B ) || !selfex( B, A ) )
      return "A pool that does not feed back on itself cannot add up evidence: it follows its input and forgets it at once. Each pool needs a positive connection onto itself.";
    if ( g.edge( A, B, -1 ) || g.edge( B, A, -1 ) )
      return "The two pools inhibit each other directly. Here the competition has to go through a pool of interneurons that both pools drive, so that the inhibition is shared.";
    bool shared = false;   // one pool of interneurons that both pools excite and that inhibits the other pool in each direction (a pair of private interneuron pools, A to I1 to B and B to I2 to A, is not shared)
    for ( size_t x = 0; x < g.st.populations.size(); ++x )
    {
      const std::vector< int > X = { static_cast< int >( x ) };
      if ( Graph::overlap( X, A ) || Graph::overlap( X, B ) ) continue;
      if ( g.edge( A, X, +1 ) && g.edge( X, B, -1 ) && g.edge( B, X, +1 ) && g.edge( X, A, -1 ) ) shared = true;
    }
    if ( !shared )
      return "The pools do not compete through a shared pool: both pools have to excite one and the same pool of interneurons, and that pool has to inhibit both pools, so that the pool that is ahead holds the other down.";
    return "";
  };
  s.judge = []( const Meas& m, std::vector< Crit >& c, std::map< std::string, double >& p ) {
    const double need_commit = m.tol > 1.2 ? 0.75 : ( m.tol < 0.9 ? 0.95 : 0.9 );
    const double need_acc = m.tol > 1.2 ? 0.75 : ( m.tol < 0.9 ? 0.92 : 0.9 );
    const double need_sense = m.tol > 1.2 ? 0.75 : ( m.tol < 0.9 ? 0.875 : 0.85 );   // of 8 trials at 0.12 (the reference gets all 8 in all but about 1 run in 25): 6, 7 and 7 right
    const double need_rt = m.tol > 1.2 ? 1.2 : ( m.tol < 0.9 ? 1.5 : 1.4 );
    const double alpha = m.tol > 1.2 ? 0.001 : ( m.tol < 0.9 ? 0.01 : 0.005 );
    const size_t n = static_cast< size_t >( m.extra.count( "n" ) ? m.extra.at( "n" ) : 0.0 );
    int hi_n = 0, hi_commit = 0, hi_ok = 0, z_n = 0, z_commit = 0;
    int w_n = 0, w_ok = 0, w_commit = 0;                  // coherence 0.04 ('faint')
    int m_n = 0, m_ok = 0, m_commit = 0;                  // coherence 0.12 ('weak'): scored by 'sense'
    int all_commit = 0, all_a = 0;                        // every trial: how many committed, and how many of those chose 'a' (a diagnostic for the lesion case, not scored)
    int bias_n = 0, bias_a = 0;                           // committed choices of the faint and the zero trials together: the stronger stream alternates, so a fair circuit picks 'a' half of the time
    double rt_hi = 0, rt_lo = 0;
    int rt_hi_n = 0, rt_lo_n = 0;
    for ( size_t k = 0; k < n; ++k )
    {
      const Outcome o = outcome_of( m, k );
      const double ac = std::fabs( o.c );
      if ( ac >= 0.25 ) { ++hi_n; hi_commit += o.commit; hi_ok += o.correct; if ( o.commit ) { rt_hi += o.rt; ++rt_hi_n; } }
      else if ( ac > 0 )
      {
        if ( ac < 0.08 ) { ++w_n; w_commit += o.commit; w_ok += o.correct; }
        else { ++m_n; m_commit += o.commit; m_ok += o.correct; }
        if ( o.commit ) { rt_lo += o.rt; ++rt_lo_n; }
      }
      else { ++z_n; z_commit += o.commit; }
      if ( ac < 0.08 && o.commit ) { ++bias_n; bias_a += o.choice == 0; }
      all_commit += o.commit;
      all_a += o.commit && o.choice == 0;
    }
    const auto rate = []( int x, int y ) { return y ? static_cast< double >( x ) / y : 0.0; };
    const double commit_hi = rate( hi_commit, hi_n ), acc_hi = rate( hi_ok, hi_n ), acc_lo = rate( m_ok, m_n );
    // RT is the mean over the trials that committed, so it is conditional on commitment (a trial that never commits has no reaction time)
    const double mrt_hi = rt_hi_n ? rt_hi / rt_hi_n : -1.0, mrt_lo = rt_lo_n >= 2 ? rt_lo / rt_lo_n : -1.0;
    const double bias_p = binomial_p( bias_a, bias_n );
    p[ "commit_high" ] = commit_hi;
    p[ "accuracy_high" ] = acc_hi;
    p[ "accuracy_low" ] = acc_lo;
    p[ "accuracy_faint" ] = rate( w_ok, w_n );
    p[ "commit_faint" ] = rate( w_commit, w_n );
    p[ "commit_weak" ] = rate( m_commit, m_n );
    p[ "commit_all" ] = n ? static_cast< double >( all_commit ) / static_cast< double >( n ) : 0.0;
    p[ "share_a_all" ] = all_commit ? static_cast< double >( all_a ) / all_commit : 0.5;
    p[ "rt_high_ms" ] = mrt_hi;
    p[ "rt_low_ms" ] = mrt_lo;
    p[ "commit_zero" ] = rate( z_commit, z_n );
    p[ "bias_p" ] = bias_p;
    p[ "share_a_zero" ] = bias_n ? static_cast< double >( bias_a ) / bias_n : 0.5;
    const bool ok_commit = hi_n > 0 && commit_hi >= need_commit;
    const bool ok_acc = hi_n > 0 && acc_hi >= need_acc;
    const bool ok_sense = m_n > 0 && acc_lo >= need_sense;
    const bool ok_rt = hi_n > 0 && rt_hi_n > 0 && mrt_lo >= 0 && mrt_lo >= need_rt * mrt_hi && mrt_lo - mrt_hi >= 50.0;
    const bool decides0 = z_n > 0 && 2 * z_commit >= z_n;
    const bool ok_chance = decides0 && bias_p >= alpha;
    c.push_back( { "commit", ok_commit, ramp( commit_hi, 0, need_commit ), "With clear evidence the pools often do not settle on one answer: either neither rises to the bound, or both rise together. One pool has to pull ahead and keep the other well below it." } );
    c.push_back( { "accuracy", ok_acc, ramp( acc_hi, 0.5, need_acc ), "Even with clear evidence the pool that wins is often the wrong one. The pool that hears the stronger stream has to win, so the two sides must be wired alike and the evidence must drive each pool." } );
    c.push_back( { "sense", ok_sense, ramp( acc_lo, 0.5, need_sense ), "With a small difference between the streams the answer is hardly better than a guess. The pools have to add up a small difference over the whole trial, not react to each moment." } );
    c.push_back( { "slow", ok_rt, 0.3, "Weak evidence is decided as fast as clear evidence. A decision that adds up evidence takes longer when the evidence is weaker: the pools have to climb slowly, so the feedback has to be strong and the synapses slow." } );
    c.push_back( { "chance", ok_chance, decides0 ? ramp( bias_p, 0.0, alpha ) : 0.3,
      decides0 ? "With no evidence, or almost none, one pool wins far more often than the other. With nothing to go on there should be no favourite: the two sides have to be wired alike, with the same weights and the same number of connections."
               : "With no evidence at all the pools do not settle. A decision circuit that has nothing to go on still has to pick one, by chance: the noise in the pools has to be enough to start a winner." } );
  };
  s.ok_verdict = "The pools decide: clearer evidence gives a more accurate and faster answer, weak evidence takes longer, and with no evidence neither answer is a strong favourite.";
  s.h1 = "A pool that excites itself adds up what it hears. Two such pools compete if each one pushes the other down.";
  s.h2 = "Give each pool a positive connection onto itself and feed it only its own stream. Let both pools drive a pool of inhibitory cells that inhibits both pools.";
  s.h2_target = "a";
  s.h3 = "Build the self-excitation first, until a stronger stream makes its pool climb over several hundred milliseconds. Then add the interneurons and raise the inhibition until the other pool stays low. "
         "If both pools win together, strengthen the inhibition. If neither wins, strengthen the self-excitation or the evidence weight. If one pool wins too often with no evidence, the two sides are not wired alike. "
         "The reset between trials is long enough for pools that are not too strongly coupled.";
  s.metric_name = "accuracy";
  s.metric_unit = "";
  s.metric_lower = false;
  s.metric = []( const Meas& m ) {
    int n = 0, ok = 0;
    const size_t k = static_cast< size_t >( m.extra.count( "n" ) ? m.extra.at( "n" ) : 0.0 );
    for ( size_t i = 0; i < k; ++i )
    {
      const Outcome o = outcome_of( m, i );
      if ( std::fabs( o.c ) > 0 ) { ++n; ok += o.correct; }
    }
    return n ? static_cast< double >( ok ) / n : 0.0;
  };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_p_decide() { return std::make_unique< pop::Trials >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( p_decide, 641, "p_decide.json", make_p_decide ) }
