// Micro-puzzle "p_accumulate" (populations chapter, concept "accumulation"): a pool of spiking cells that excites itself adds up noisy evidence over time.
//
// WORLD (three trials of 750 ms: an inhibitory reset, a silent gap, then 600 ms of evidence; sensor 'evidence' is an evidence_poisson input, motors 'a' and 'b' read the two pools).
//   trial 0: stream A clearly stronger (coherence 0.6), trial 1: A a little stronger (0.25), trial 2: B clearly stronger (-0.6). The rate of each pool is read in 20 ms bins (per cell).
// SCORING
//   reach     in trial 0 pool 'a' rises to the bound (20 Hz per cell, held 60 ms)                         the evidence adds up to a decision level
//   ramp      in trial 0 the rate late in the trial is at least a multiple of the rate early in it, and   the rise takes hundreds of milliseconds: a relay through a 40 ms synapse levels off within a few synaptic time constants (about 150 ms)
//             above it by a clear step
//   graded    weaker evidence crosses the bound later or not at all, and ends lower                      the ramp is in proportion to the evidence
//   selective in trial 2 pool 'a' ends well below where it ended in trial 0                              a pool follows its own stream
//   mirror    in trial 2 pool 'b' reaches the bound and ramps as 'a' did                                 the two sides are wired alike
// MECHANISM (Engine::structure()): spiking pools; the evidence input is an evidence_poisson with a positive weight; stream A reaches the pool 'a' reads and nothing else, stream B the pool 'b'
// reads and nothing else; each pool feeds back on itself (a connection onto itself or an excitatory loop through a pool that is not the other one).
// Biology: during a random-dot decision the firing rate of LIP neurons ramps, steeper for stronger motion (Roitman and Shadlen 2002); recurrent excitation with slow synapses is the model's way
// to integrate (Wang 2002).
#include "pop_trials.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_p_accumulate();
namespace
{
using namespace bestiary;
using namespace tl;
using namespace pop;

const std::vector< double > kPlan = { 0.6, 0.25, -0.6 };

double mean_over( const std::vector< double >& r, double t0, double t1 )
{
  double s = 0;
  int n = 0;
  for ( size_t k = 0; k < r.size(); ++k )
  {
    const double t = static_cast< double >( k ) * kBinMs;
    if ( t >= t0 && t + kBinMs <= t1 + 1e-9 ) { s += r[ k ]; ++n; }
  }
  return n ? s / n : 0.0;
}

Spec spec()
{
  Spec s;
  auto& i = s.info;
  i.id = "p_accumulate";
  i.title = "Evidence that builds up";
  i.brief = "Two noisy streams of evidence arrive on the 'evidence' sensor, one for each pool of cells. One stream is a little faster than the other, and the faster one is the right answer. "
            "A pool that only follows its input shows the difference within a few tens of milliseconds and never settles: its rate rises quickly and then stays flat. A pool that excites itself adds up what it hears. Its rate climbs over "
            "hundreds of milliseconds, climbs faster when the evidence is clearer, and passes a bound. Build two pools of spiking cells. Each hears its own stream and excites itself. "
            "'a' reads one pool and 'b' reads the other. Every trial starts after a reset and a silent gap, so nothing carries over from one trial to the next.";
  i.chapter = "populations";
  i.view = "pools";
  i.sensors = { "evidence" };
  i.motors = { "a", "b" };
  i.duration_ms = kTrialMs * 3 + kTailMs;
  i.concepts_new = { "accumulation" };
  i.concepts_used = { "excitation" };
  i.par_neurons = 80;
  i.default_model = "iaf_cond_exp";
  i.kinds = { { "evidence", in_kind( "evidence_poisson", 0.6, 3.0 ) }, { "a", micro::rate() }, { "b", micro::rate() } };
  s.stimuli = { { "evidence", { { "base_hz", kBaseHz } } } };
  i.recipe = "Two pools of 40 iaf_cond_exp cells (C_m 250, g_L 25, E_L -70, V_th -50, V_reset -60, t_ref 2, E_ex 0, tau_syn_ex 40). The evidence goes to pool A with weight 3 for stream one and to pool B for stream two. "
             "Each pool excites itself: pairwise Bernoulli, p 0.5, weight 0.1 (nS). No inhibition is needed here. Each trial is a reset of 80 ms, a gap of 70 ms and 600 ms of evidence at 40 Hz per cell, one stream at 40 (1 + c) "
             "and the other at 40 (1 - c). The winner climbs from 0 to about 200 Hz per cell over the 600 ms: the pool amplifies and saturates, it is not a linear integrator.";
  i.note = { "Evidence builds up",
    "When monkeys judge the direction of moving dots, the firing of cells in a parietal area ramps up during the decision, faster for stronger motion, and the decision comes when the rate reaches a "
    "level. Three accounts of this exist. In drift-diffusion, one accumulator adds up the evidence until it reaches a bound. In competing attractor pools, which the next level builds, pools that excite "
    "themselves and share inhibition compete. In urgency models, a signal that grows with time pushes the choice. This level shows what the first two need: something that keeps what it has heard. A network "
    "model gets a ramp from excitation that feeds back on itself through slow synapses: the pool keeps what it has heard and adds to it. The game's pools are a model of that idea, not a recording. They "
    "amplify and saturate, and the winner reaches about 200 Hz per cell; the ramps of the parietal cells peak at tens of Hz. Cells here have one synaptic time constant, so the evidence also passes through "
    "the slow synapse.",
    "Roitman JD, Shadlen MN (2002) J Neurosci 22:9475-9489, doi:10.1523/JNEUROSCI.22-21-09475.2002, PMID 12417672; Wang XJ (2002) Neuron 36:955-968, doi:10.1016/s0896-6273(02)01092-9, PMID 12467598; "
    "Gold JI, Shadlen MN (2007) Annu Rev Neurosci 30:535-574, doi:10.1146/annurev.neuro.29.051605.113038, PMID 17600525" };
  s.schedule = [ & ]( bool ) { return plan( kPlan ); };
  s.reseed = []( Schedule& c, uint64_t, std::map< std::string, double >& extra ) { note_plan( c, extra ); };
  s.vals = {};
  s.mech_e = []( const Graph& g, Engine& e ) -> std::string {
    const auto A = g.out_pops( "a" ), B = g.out_pops( "b" );
    if ( A.empty() || B.empty() ) return "";
    for ( int p : A ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about pools of spiking cells that add up evidence: use spiking cells, not rate units.";
    for ( int p : B ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about pools of spiking cells that add up evidence: use spiking cells, not rate units.";
    if ( Graph::overlap( A, B ) ) return "'a' and 'b' read the same pool: the two answers need a pool each.";
    std::set< int > sa, sb;
    bool ev = false;
    evidence_streams( g.st, "evidence", sa, sb, ev );
    if ( !ev || sb.empty() ) return "The 'evidence' sensor has to be an evidence input with two streams: one stream for each pool.";
    const std::set< int > setA( A.begin(), A.end() ), setB( B.begin(), B.end() );
    auto inside = []( const std::set< int >& x, const std::set< int >& pool ) { for ( int p : x ) if ( !pool.count( p ) ) return false; return !x.empty(); };
    if ( !inside( sa, setA ) || !inside( sb, setB ) )
      return "Each pool has to hear its own stream and nothing else: the first stream goes to the pool 'a' reads and the second to the pool 'b' reads, and the evidence reaches no other cells.";
    if ( e.input_weight( "evidence" ) <= 0.0 ) return "The evidence has to excite the pools: give the sensor a positive weight.";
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
    return "";
  };
  s.judge = []( const Meas& m, std::vector< Crit >& c, std::map< std::string, double >& p ) {
    const double ratio = m.tol > 1.2 ? 1.8 : ( m.tol < 0.9 ? 3.0 : 2.4 );
    const Win *w0 = m.win( "t0" ), *w1 = m.win( "t1" ), *w2 = m.win( "t2" );
    if ( !w0 || !w1 || !w2 ) return;
    const double len = w0->t1 - w0->t0;
    const auto a0 = pool_series( m, "a", w0->t0, len ), b0 = pool_series( m, "b", w0->t0, len ), a1 = pool_series( m, "a", w1->t0, len ), a2 = pool_series( m, "a", w2->t0, len ), b2 = pool_series( m, "b", w2->t0, len );
    const double t_a0 = commit_of( a0, b0, false ), t_a1 = commit_of( a1, a1, false ), t_b2 = commit_of( b2, a2, false );
    const double early = mean_over( a0, 40, 150 ), late = mean_over( a0, 450, 600 ), late1 = mean_over( a1, 450, 600 ), late2 = mean_over( a2, 450, 600 );
    const double early_b = mean_over( b2, 40, 150 ), late_b = mean_over( b2, 450, 600 );
    p[ "cross_ms" ] = t_a0;
    p[ "ramp_ratio" ] = std::min( 50.0, late / std::max( early, 1.0 ) );
    p[ "late_hz" ] = late;
    p[ "late_weak_hz" ] = late1;
    p[ "late_other_hz" ] = late2;
    const bool reach = t_a0 >= 0;
    const bool ramps = late >= ratio * early && late > early + 10.0;
    const bool graded = ( t_a1 < 0 || t_a1 > t_a0 ) && late1 < late;
    const bool selective = late2 < 0.5 * late;
    const bool mirror = t_b2 >= 0 && late_b >= ratio * early_b && late_b > early_b + 10.0;
    c.push_back( { "reach", reach, reach ? 1.0 : ramp( late, 0.0, kBoundHz ), "With clearly stronger evidence the pool never reaches the bound. The evidence has to build up in the pool: the cells need to feed back on themselves, and the evidence has to be strong enough to carry the pool across the bound." } );
    c.push_back( { "ramp", ramps, ramps ? 1.0 : ramp( late / std::max( early, 1.0 ), 1.0, ratio ), "The rate does not climb: it reaches its level quickly and stays there, like a relay. A pool that adds up evidence keeps rising for hundreds of milliseconds, so the feedback has to be strong enough to keep the pool climbing." } );
    c.push_back( { "graded", graded, graded ? 1.0 : 0.3, "Weaker evidence is not slower. The climb has to be in proportion to the evidence: with a smaller difference between the streams the pool should climb more slowly and end lower." } );
    c.push_back( { "selective", selective, selective ? 1.0 : 0.3, "The pool climbs as high when the other stream is the stronger one. A pool has to follow its own stream: it should stay low when the other pool's stream is the stronger one." } );
    c.push_back( { "mirror", mirror, mirror ? 1.0 : 0.3, "Only one of the two pools adds up evidence. Wire the two sides alike: the pool for the second stream has to climb just as the first does when its stream is the stronger one." } );
    (void)early_b;
  };
  s.ok_verdict = "The pools add up the evidence: each climbs for hundreds of milliseconds when its own stream is the stronger, climbs faster for clearer evidence, and stays low otherwise.";
  s.h1 = "A pool that excites itself keeps what it has heard and adds to it, so its rate climbs while the evidence goes on.";
  s.h2 = "Give each pool a positive connection onto itself, and feed each pool only from its own stream. The pool's synapses must be slow enough for it to keep what it has heard.";
  s.h2_target = "a";
  s.h3 = "Start with weak feedback: the pool should follow its input and then climb slowly over the trial. If it jumps to its level at once, weaken the feedback or the evidence weight. If it never climbs, strengthen the feedback a little at a time. If it climbs and then stays high with no evidence, the feedback is too strong. Wire the two pools alike.";
  s.metric_name = "ramp";
  s.metric_unit = "x";
  s.metric_lower = false;
  s.metric = []( const Meas& m ) {
    const Win* w0 = m.win( "t0" );
    if ( !w0 ) return 0.0;
    const auto a0 = pool_series( m, "a", w0->t0, w0->t1 - w0->t0 );
    return std::min( 50.0, mean_over( a0, 450, 600 ) / std::max( mean_over( a0, 40, 150 ), 1.0 ) );
  };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_p_accumulate() { return std::make_unique< pop::Trials >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( p_accumulate, 640, "p_accumulate.json", make_p_accumulate ) }
