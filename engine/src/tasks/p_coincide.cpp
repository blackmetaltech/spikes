// Micro-puzzle "p_coincide" (populations chapter, concept "coincidence"): a cell that answers spikes that arrive together, and not the same number of spikes that arrive apart.
//
// WORLD (six epochs of 1500 ms; sensor 'spikes' is a sync_poisson input: one train for each cell it feeds, every train Poisson at the same rate, the trains share a fraction of their spikes
// by an amount the level sets; motor 'in' reads the cells the sensor feeds and motor 'out' the cell that is to answer). Three kinds of epoch, two of each, in an order drawn from the episode seed:
//   asynchronous  the trains are independent (synchrony 0)
//   synchronous   pairs of trains share a fifth of their spikes (synchrony 0.2)
//   jittered      the same shared spikes, each copy moved by its own random time, a normal deviate with an SD of 20 ms (the synchrony is still there, in a coarser bin; the spikes no longer arrive together)
// In all three the rate of every train is the same. The first 100 ms of an epoch are dropped; the rate of 'out' is read over the other 1400 ms of the two epochs of each kind (8.4 s in all, six epochs of 1.4 s: a synchronous input has fewer independent events, so its mean rate scatters by about 1 / sqrt(events), 6 percent over 2.8 s; shorter epochs would make the matched-rate check fail on the stimulus, not on the circuit).
// SCORING (rates per cell; the rate of 'in' is per cell of the cells the sensor feeds)
//   matched   the rate of 'in' in the synchronous and the jittered epochs is within 30 percent of its rate in the asynchronous epochs                 the same input rate for the three kinds
//   answers   the cell fires on the synchronous input at at least a floor rate                                                                       it hears synchrony
//   silent    it fires on the asynchronous input at at most a ceiling rate                                                                           it does not hear the rate alone
//   close     on the jittered input it fires at no more than half of its synchronous rate                                                            the answer needs the spikes to be close in time
// The ratio of the synchronous to the asynchronous rate is NOT scored (research/populations.md section 6.2: a good detector gives 6 Hz against 0, an infinite ratio, and a slow cell gives 0 against 0).
// It is published as the part "ratio" (capped) for the lab. The floor and the ceiling are the criteria.
// MECHANISM (Engine::structure()): the sensor is a sync_poisson input and it feeds relay (parrot) cells only; the cell that 'out' reads is a spiking cell that the sensor does not feed, and at least
// eight relay cells converge on it through excitatory connections (a detector is downstream of the inputs: cells that select before the relays would change the input rate, and one input cannot coincide with itself).
// Biology: Konig, Engel and Singer 1996 (integrator or coincidence detector, by the integration interval); Kuhn, Aertsen and Rotter 2003 (the statistics of inputs with the same rates and correlations: they support the kind of input generator, not the detector result, which is this level's own).
#include "pop_sync.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_p_coincide();
namespace
{
using namespace bestiary;
using namespace tl;
using namespace pop;

constexpr double kEpochMs = 1500, kDropMs = 100, kSync = 0.2, kJitterMs = 20.0, kBaseHz = 20.0;
constexpr int kEpochs = 6;
enum Cond { Async = 0, Sync = 1, Jitter = 2 };

Schedule sched()
{
  Schedule s;
  s.dur = kEpochMs * kEpochs;
  for ( int k = 0; k < kEpochs; ++k )
  {
    const double t0 = k * kEpochMs;
    s.segs.push_back( { "spikes", t0, t0 + kEpochMs, 0.0 } );
    s.wins.push_back( { "e" + std::to_string( k ), t0 + kDropMs, t0 + kEpochMs } );
  }
  return s;
}
/// The kind of epoch k (the episode's draw is in Meas::extra "k<i>"); the schedule's level is the synchrony.
Cond cond_of( const Meas& m, int k )
{
  const auto it = m.extra.find( "k" + std::to_string( k ) );
  return it == m.extra.end() ? Async : static_cast< Cond >( static_cast< int >( it->second + 0.5 ) );
}

struct Read
{
  double out[ 3 ] = { 0, 0, 0 }, in[ 3 ] = { 0, 0, 0 };   // Hz per cell, by kind of epoch
  bool ok = false;
};
Read read( const Meas& m )
{
  Read r;
  double dur[ 3 ] = { 0, 0, 0 }, so[ 3 ] = { 0, 0, 0 }, si[ 3 ] = { 0, 0, 0 };
  const double cells_out = std::max( 1.0, m.pool.count( "out" ) ? m.pool.at( "out" ) : 1.0 ), cells_in = std::max( 1.0, m.pool.count( "in" ) ? m.pool.at( "in" ) : 1.0 );
  for ( int k = 0; k < kEpochs; ++k )
  {
    const Win* w = m.win( "e" + std::to_string( k ) );
    if ( !w || m.dur < w->t1 - 1e-6 ) continue;   // an epoch not finished yet is not read
    const int c = cond_of( m, k );
    dur[ c ] += ( w->t1 - w->t0 ) / 1000.0;
    so[ c ] += m.n( "out", w->key );
    si[ c ] += m.n( "in", w->key );
    r.ok = true;
  }
  for ( int c = 0; c < 3; ++c )
    if ( dur[ c ] > 0 )
    {
      r.out[ c ] = so[ c ] / dur[ c ] / cells_out;
      r.in[ c ] = si[ c ] / dur[ c ] / cells_in;
    }
  return r;
}

/// The scripted world with a jitter that changes from epoch to epoch.
class SyncWorld : public Scripted
{
public:
  explicit SyncWorld( Spec s ) : Scripted( std::move( s ) ) {}
  void reset( uint64_t seed ) override
  {
    Scripted::reset( seed );
    epoch_ = -1;
  }

protected:
  /// What the lab draws: the layout, each finished epoch (its kind, the rate of 'out' and of 'in'), and, for a kind with two finished epochs, the shuffle-corrected cross-correlogram of the two
  /// halves of the input cells (even and odd cells), with its raw count and its shift predictor (cc<kind>_raw / _pred / _cor <bin>), over lags of +-50 ms in bins of 2 ms.
  void on_observe() override
  {
    readouts_[ "epoch_ms" ] = kEpochMs;
    readouts_[ "drop_ms" ] = kDropMs;
    readouts_[ "epochs_total" ] = kEpochs;
    readouts_[ "sync_s" ] = kSync;
    readouts_[ "jitter_ms" ] = kJitterMs;
    const long t = static_cast< long >( t_ + 0.5 );
    if ( t % static_cast< long >( kEpochMs ) != 0 || t == 0 || t > static_cast< long >( kEpochMs ) * kEpochs ) return;
    const int done = static_cast< int >( t / static_cast< long >( kEpochMs ) );
    readouts_[ "epochs_done" ] = done;
    Meas m = measure();
    const int k = done - 1;
    const Win* w = m.win( "e" + std::to_string( k ) );
    if ( !w ) return;
    const std::string key = "ep" + std::to_string( k ) + "_";
    readouts_[ key + "cond" ] = cond_of( m, k );
    readouts_[ key + "out_hz" ] = m.hz( "out", w->key );
    readouts_[ key + "in_hz" ] = m.hz( "in", w->key );
    // correlograms: one list of spike times per finished epoch of the kind, in ms from the start of the epoch (the first drop_ms left out)
    for ( int c = 0; c < 3; ++c )
    {
      std::vector< std::vector< double > > a, b;
      for ( int j = 0; j < done; ++j )
      {
        if ( cond_of( m, j ) != c ) continue;
        const double t0 = j * kEpochMs + kDropMs, t1 = ( j + 1 ) * kEpochMs;
        std::vector< double > xa, xb;
        for ( const auto& [ cell, v ] : spikes_by_cell( m, "in", t0, t1 ) )
          for ( double x : v ) ( cell % 2 == 0 ? xa : xb ).push_back( x - t0 );
        a.push_back( xa );
        b.push_back( xb );
      }
      if ( a.size() < 2 ) continue;
      const auto cg = populations::shuffle_corrected_correlogram( a, b, 50.0, 2.0 );
      const std::string p = "cc" + std::to_string( c ) + "_";
      for ( size_t q = 0; q < cg.lag_ms.size(); ++q )
      {
        readouts_[ p + "raw" + std::to_string( q ) ] = cg.raw[ q ];
        readouts_[ p + "pred" + std::to_string( q ) ] = cg.predictor[ q ];
        readouts_[ p + "cor" + std::to_string( q ) ] = cg.corrected[ q ];
      }
      readouts_[ p + "n" ] = static_cast< double >( cg.lag_ms.size() );
      readouts_[ p + "trials" ] = static_cast< double >( a.size() );
    }
  }
  void drive( Engine& e, double dt ) override
  {
    Scripted::drive( e, dt );
    const int k = std::min( static_cast< int >( t_ / kEpochMs ), kEpochs - 1 );
    if ( k == epoch_ ) return;
    epoch_ = k;
    const Cond c = cond_of( meas_, k );
    e.set_input_param( "spikes", "jitter_ms", c == Jitter ? kJitterMs : 0.0 );
  }

private:
  int epoch_ = -1;
};

Spec spec()
{
  Spec s;
  auto& i = s.info;
  i.id = "p_coincide";
  i.title = "Spikes that arrive together";
  i.brief = "The 'spikes' sensor drives a set of input cells with one train of spikes for each cell. Every train has the same rate. In some stretches the trains are independent. In others they share spikes, "
            "so that many cells fire at the same moment. In a third kind the shared spikes are spread out over a few tens of milliseconds. The mean rate is the same all the time, so rate alone tells the "
            "stretches apart in no way. Build input cells that only pass the spikes on, and one cell that listens to all of them. That cell should fire when spikes arrive together, stay silent when the same "
            "number of spikes arrive apart, and answer much less when the shared spikes are spread out. 'in' reads the input cells and 'out' reads the cell that answers. A cell that adds up everything it hears, "
            "or that fires on any input, does not count.";
  i.chapter = "populations";
  i.view = "sync";
  i.sensors = { "spikes" };
  i.motors = { "in", "out" };
  i.duration_ms = kEpochMs * kEpochs;
  i.concepts_new = { "coincidence" };
  i.concepts_used = { "convergence", "threshold" };
  i.par_neurons = 50;
  i.default_model = "iaf_psc_exp";
  i.kinds = { { "spikes", in_kind( "sync_poisson", 0.0, 1.0 ) }, { "in", micro::rate() }, { "out", micro::rate() } };
  i.recipe = "Forty relay cells S (parrot_neuron), one train of the sensor each (the level sets 20 Hz per train), and ten detector cells D, iaf_psc_exp (C_m 250, tau_m 5, tau_syn_ex 2, E_L -70, V_th -55, V_reset -70, t_ref 2). "
             "Each detector hears 32 of the relays (fixed in-degree), weight 185 pA, delay 1 ms. Six stretches of 1.5 s: independent trains, trains that share a fifth of their spikes, and the same shared spikes, each copy moved by a normal deviate with an SD of 20 ms. "
             "The detectors fire about 8 times a second on the shared spikes, hardly ever on the independent trains, and under 1 Hz on the moved ones.";
  i.note = { "Integrator or coincidence detector",
    "A cell can act as an integrator, adding up its input over a time as long as the gaps between spikes, or as a coincidence detector, whose short integration time lets it answer mainly input that "
    "arrives together. The same mean input rate can then give very different output, depending on how the spikes are spread in time. The synchronous input here is a statistical model: trains of the "
    "same rate that share a fraction of their spikes. Recorded inputs have more structure than that, and the level does not say which mode cortical cells use. The integration interval depends on the synaptic time constants as well as on the membrane time constant. "
    "The model of the input is of the kind that Kuhn and colleagues (2003) study; their paper is about the statistics of such inputs, not about this detector, whose result is the level's own.",
    "Konig P, Engel AK, Singer W (1996) Trends Neurosci 19:130-137, doi:10.1016/s0166-2236(96)80019-1; Kuhn A, Aertsen A, Rotter S (2003) Neural Comput 15:67-101, doi:10.1162/089976603321043702" };
  s.schedule = [ & ]( bool ) { return sched(); };
  s.stimuli = { { "spikes", { { "base_hz", kBaseHz }, { "jitter_ms", 0.0 } } } };
  s.raw = { "spikes" };
  s.cells = { "in" };
  s.reseed = []( Schedule& c, uint64_t seed, std::map< std::string, double >& extra ) {
    std::vector< int > order = { Async, Sync, Jitter, Async, Sync, Jitter };
    uint64_t x = 0x9E3779B97F4A7C15ULL ^ ( seed * 0xBF58476D1CE4E5B9ULL + 7 );
    auto next = [ & ]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    for ( int k = 0; k < 4; ++k ) next();
    for ( size_t k = order.size(); k > 1; --k ) std::swap( order[ k - 1 ], order[ next() % k ] );
    for ( int k = 0; k < kEpochs; ++k )
    {
      extra[ "k" + std::to_string( k ) ] = order[ static_cast< size_t >( k ) ];
      c.segs[ static_cast< size_t >( k ) ].v = order[ static_cast< size_t >( k ) ] == Async ? 0.0 : kSync;
    }
  };
  s.mech_e = []( const Graph& g, Engine& e ) -> std::string {
    const auto IN = g.out_pops( "in" ), OUT = g.out_pops( "out" );
    if ( IN.empty() || OUT.empty() ) return "";
    for ( int p : OUT ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about a spiking cell that answers spikes arriving together: use a spiking cell, not a rate unit.";
    if ( Graph::overlap( IN, OUT ) ) return "'in' and 'out' read the same cells: the input cells and the cell that answers need a population each.";
    if ( chan_kind( g, g.st.inputs, "spikes" ) != "sync_poisson" ) return "The 'spikes' sensor has to be a synchrony input: one train for each cell it feeds, with the same rate and a set synchrony.";
    const auto D = g.in_pops( "spikes" );
    if ( Graph::overlap( D, OUT ) ) return "The cell that answers is fed by the sensor directly. Put input cells in between: the sensor feeds relay cells that only pass its spikes on, and the answering cell listens to them.";
    if ( !Graph::overlap( D, IN ) ) return "The sensor has to feed the cells that 'in' reads.";
    for ( int p : D ) if ( g.pop( p ).model != "parrot_neuron" ) return "The cells the sensor feeds must only pass its spikes on (relay cells): a cell that selects among the spikes before the answering cell changes the input and does not count.";
    if ( e.input_weight( "spikes" ) <= 0.0 ) return "The sensor needs a positive weight to deliver its spikes.";
    if ( !g.edge( IN, OUT, +1 ) ) return "The input cells do not excite the cell that answers: connect them to it with excitatory connections.";
    if ( g.indegree( OUT ) < 8 ) return "Too few inputs converge on the cell that answers: one input cannot arrive together with itself. Many input cells have to converge on it.";
    return "";
  };
  s.judge = []( const Meas& m, std::vector< Crit >& c, std::map< std::string, double >& p ) {
    const Read r = read( m );
    if ( !r.ok ) return;
    const double floor_hz = m.lo( 3.0 ), ceil_hz = m.hi( 0.5 ), match = 0.3, need_close = 0.5;
    const double dev_s = r.in[ Async ] > 0 ? std::fabs( r.in[ Sync ] / r.in[ Async ] - 1.0 ) : 1.0, dev_j = r.in[ Async ] > 0 ? std::fabs( r.in[ Jitter ] / r.in[ Async ] - 1.0 ) : 1.0;
    p[ "async_hz" ] = r.out[ Async ];
    p[ "sync_hz" ] = r.out[ Sync ];
    p[ "jitter_hz" ] = r.out[ Jitter ];
    p[ "in_async_hz" ] = r.in[ Async ];
    p[ "in_sync_hz" ] = r.in[ Sync ];
    p[ "in_jitter_hz" ] = r.in[ Jitter ];
    p[ "rate_mismatch" ] = std::max( dev_s, dev_j );
    p[ "ratio" ] = std::min( 100.0, r.out[ Sync ] / std::max( r.out[ Async ], 0.1 ) );
    const bool matched = dev_s <= match && dev_j <= match && r.in[ Async ] > 0;
    const bool answers = r.out[ Sync ] >= floor_hz;
    const bool silent = r.out[ Async ] <= ceil_hz;
    const bool close = answers && r.out[ Jitter ] <= need_close * r.out[ Sync ];
    c.push_back( { "matched", matched, 0.3, "The input cells do not carry the same rate in the three kinds of stretch: they select among the spikes. They should pass every spike on, and the cell that answers should do the selecting." } );
    c.push_back( { "answers", answers, ramp( r.out[ Sync ], 0.0, floor_hz ), "The cell does not answer spikes that arrive together. Its input has to be able to bring it to threshold within a short time: it should forget what it heard quickly, or each input should be strong enough that several together are enough." } );
    c.push_back( { "silent", silent, silent ? 1.0 : 0.3, "The cell fires on spikes that arrive apart. The same number of spikes spread out in time must not be enough: the cell has to be further from threshold, or has to forget more quickly." } );
    c.push_back( { "close", close, close ? 1.0 : 0.3, "The cell answers about as well when the shared spikes are spread out over some milliseconds. A coincidence detector hears only spikes that are close in time: its memory of an input has to be short." } );
  };
  s.ok_verdict = "The cell hears synchrony: it answers spikes that arrive together, stays silent on the same number of spikes arriving apart, and answers much less when the shared spikes are spread out.";
  s.h1 = "A cell that forgets quickly adds up only spikes that come within a short time of each other. A cell that remembers longer also adds up spikes that are further apart: if its mean drive is high enough, it then answers the rate.";
  s.h2 = "Let the input cells converge on one cell with a short membrane time constant. Set the weights so that the mean input alone stays well under the threshold.";
  s.h2_target = "out";
  s.h3 = "If the cell never fires, make each input stronger. If it fires on asynchronous input too, make each input weaker, or the threshold higher, or the membrane time constant shorter. "
         "If it answers the spread-out input as well as the synchronous input, shorten how long it remembers: its membrane time constant, and the decay time of its synapses too. Raising the rate of the input is not a way out: the rates in the three kinds of stretch are the same.";
  s.metric_name = "answer";
  s.metric_unit = "Hz";
  s.metric_lower = false;
  s.metric = []( const Meas& m ) { return read( m ).out[ Sync ]; };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_p_coincide() { return std::make_unique< SyncWorld >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( p_coincide, 644, "p_coincide.json", make_p_coincide ) }
