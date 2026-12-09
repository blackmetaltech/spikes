// Task "p_gate" (populations chapter, concept "phase_gating"): a receiver that hears one of two senders of the same rate, chosen by the phase of the senders' rhythm against a rhythm of its own inhibition.
//
// A MODEL, NOT A CLAIM ABOUT THE BRAIN. Communication through coherence (Fries 2005, 2015) says that the phase of a rhythm decides which input a receiver hears. The evidence is contested (Ray and Maunsell
// 2015), and this level shows only that a circuit CAN do it: the same two senders, at the same rates, are heard in turn when their phases are swapped. It does not say that the brain does this.
//
// WORLD (six epochs of 2500 ms; sensors 'sa' and 'sb' are sinusoidal_poisson inputs, one train for each relay cell they feed, a 40 Hz wave of the same mean rate and the same depth; 'ref' is the reference rhythm
// of the receiver's inhibition, a 40 Hz wave the level owns; motor 'out' reads the receiver cells). The level owns the rate, the depth and the frequency of all three and the phase of 'ref'. The player sets
// the phase of 'sa' and 'sb' (the sensors' phase control in the lab: it is read from the circuit when the run starts) and wires the receiver.
// Every epoch has a phase setting and a message: the setting is the player's (sa at its phase, sb at its phase) or the swapped one (sa at the phase of sb, sb at the phase of sa); the message is no message,
// a rise of sender a, or a rise of sender b (the whole wave of that sender, rate and depth, is 30 percent larger). Baseline rates are equal in every epoch; the message is what the receiver should pass on or not.
// The six epochs come in an order drawn from the episode seed. The first 300 ms of an epoch are dropped; the rate of 'out' is read over the rest.
// GAIN: the rise of the rate of 'out' over the epoch with no message and the same setting. Gain a: message on sender a; gain b: message on sender b.
// SCORING (per setting; the selected sender is the one with the larger gain)
//   answers   the gain of the selected sender is at least a floor, at both settings                                                       the receiver hears a sender
//   selects   the gain of the other sender is at most a fraction of the selected one's, at both settings                                  it hears one of them, not both
//   follows   the selected sender at the swapped setting is the other one                                                                 the phase decides, not the wiring or the rate
// MECHANISM (Engine::structure()): the senders are sinusoidal_poisson inputs that feed relay cells (parrot), a population each; both reach the receiver by excitatory connections; the reference rhythm
// drives cells (not the receiver) that inhibit the receiver. A receiver that hears only one sender, no inhibition from the reference, or the same cells for both senders is no solution.
// Biology: Fries 2005, 2015 (the claim); Ray and Maunsell 2015 (the critics); Akam and Kullmann 2010, 2014 (a model with this gating).
#include "pop_sync.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_p_gate();
namespace
{
using namespace bestiary;
using namespace tl;
using namespace pop;

constexpr double kEpochMs = 2500, kDropMs = 300, kRate = 2.0, kAmp = 100.0, kFreq = 40.0, kMessage = 0.3, kRefRate = 300.0, kRefAmp = 300.0;
constexpr int kEpochs = 6;
const double kPi = 3.14159265358979323846;

Schedule sched()
{
  Schedule s;
  s.dur = kEpochMs * kEpochs;
  for ( int k = 0; k < kEpochs; ++k )
  {
    const double t0 = k * kEpochMs;
    s.segs.push_back( { "ref", t0, t0 + kEpochMs, 0.0 } );
    s.wins.push_back( { "e" + std::to_string( k ), t0 + kDropMs, t0 + kEpochMs } );
  }
  return s;
}
/// The setting (0 the player's phases, 1 swapped) and the message (0 none, 1 sender a, 2 sender b) of epoch k, drawn by the episode.
int setting_of( const Meas& m, int k )
{
  const auto it = m.extra.find( "s" + std::to_string( k ) );
  return it == m.extra.end() ? 0 : static_cast< int >( it->second + 0.5 );
}
int message_of( const Meas& m, int k )
{
  const auto it = m.extra.find( "m" + std::to_string( k ) );
  return it == m.extra.end() ? 0 : static_cast< int >( it->second + 0.5 );
}

struct Read
{
  double hz[ 2 ][ 3 ] = { { 0, 0, 0 }, { 0, 0, 0 } };   // rate of 'out' per cell by setting and message
  int done = 0;
  double gain( int s, int who ) const { return hz[ s ][ who + 1 ] - hz[ s ][ 0 ]; }   // who 0: sender a, 1: sender b
};
Read read( const Meas& m )
{
  Read r;
  for ( int k = 0; k < kEpochs; ++k )
  {
    const Win* w = m.win( "e" + std::to_string( k ) );
    if ( !w || m.dur < w->t1 - 1e-6 ) continue;
    r.hz[ setting_of( m, k ) ][ message_of( m, k ) ] = m.hz( "out", w->key );
    ++r.done;
  }
  return r;
}
double wrap( double a )
{
  while ( a > kPi ) a -= 2 * kPi;
  while ( a <= -kPi ) a += 2 * kPi;
  return a;
}

/// The scripted world that changes the senders' phases and strength from epoch to epoch, reads the player's phases, and publishes what the lab draws.
class GateWorld : public Scripted
{
public:
  explicit GateWorld( Spec s ) : Scripted( std::move( s ) ) {}
  void reset( uint64_t seed ) override
  {
    Scripted::reset( seed );
    epoch_ = -1;
    pha_ = phb_ = 0;
  }

protected:
  /// The layout, the player's phases (degrees), each finished epoch (setting, message, rate of 'out'), the gains once a setting has its three epochs, and the spike-phase histogram of 'out'
  /// against the reference rhythm (12 bins, 0 is the peak of the reference) over the finished epochs, with the phase of each sender's peak against it.
  void on_observe() override
  {
    readouts_[ "epoch_ms" ] = kEpochMs;
    readouts_[ "drop_ms" ] = kDropMs;
    readouts_[ "epochs_total" ] = kEpochs;
    readouts_[ "freq_hz" ] = kFreq;
    readouts_[ "message" ] = kMessage;
    readouts_[ "phase_a" ] = pha_;
    readouts_[ "phase_b" ] = phb_;
    readouts_[ "ref_phase" ] = 0.0;
    const int cur = std::min( static_cast< int >( t_ / kEpochMs ), kEpochs - 1 );   // the epoch that is running: its setting and its message
    readouts_[ "cur_setting" ] = setting_of( meas_, cur );
    readouts_[ "cur_message" ] = message_of( meas_, cur );
    const long t = static_cast< long >( t_ + 0.5 );
    if ( t % static_cast< long >( kEpochMs ) != 0 || t == 0 || t > static_cast< long >( kEpochMs ) * kEpochs ) return;
    const int done = static_cast< int >( t / static_cast< long >( kEpochMs ) );
    readouts_[ "epochs_done" ] = done;
    const Meas m = measure();
    const int k = done - 1;
    const Win* w = m.win( "e" + std::to_string( k ) );
    if ( !w ) return;
    const std::string key = "ep" + std::to_string( k ) + "_";
    readouts_[ key + "setting" ] = setting_of( m, k );
    readouts_[ key + "message" ] = message_of( m, k );
    readouts_[ key + "hz" ] = m.hz( "out", w->key );
    const Read r = read( m );
    for ( int s = 0; s < 2; ++s )
    {
      bool all = true;
      for ( int j = 0; j < 3; ++j )
      {
        bool have = false;
        for ( int q = 0; q < done; ++q ) have = have || ( setting_of( m, q ) == s && message_of( m, q ) == j );
        all = all && have;
      }
      if ( !all ) continue;
      readouts_[ std::string( "gain_" ) + ( s == 0 ? "own" : "swap" ) + "_a" ] = r.gain( s, 0 );
      readouts_[ std::string( "gain_" ) + ( s == 0 ? "own" : "swap" ) + "_b" ] = r.gain( s, 1 );
    }
    // spike phase of the receiver against the reference: phase = 2 pi f t - pi / 2 (the wave sin(2 pi f t) peaks at phase 0), a sample every millisecond over the whole record
    std::vector< double > ph;
    const long n = static_cast< long >( done * kEpochMs );
    for ( long q = 0; q < n; ++q ) ph.push_back( wrap( 2.0 * kPi * kFreq * static_cast< double >( q ) / 1000.0 - kPi / 2.0 ) );
    std::vector< double > times;
    for ( int q = 0; q < done; ++q )
    {
      const Win* wq = m.win( "e" + std::to_string( q ) );
      if ( !wq ) continue;
      for ( const auto& [ cell, v ] : spikes_by_cell( m, "out", wq->t0, wq->t1 ) ) times.insert( times.end(), v.begin(), v.end() );
    }
    const auto h = populations::spike_phase_histogram( times, ph, 0.0, 1.0, 12 );
    for ( size_t b = 0; b < h.counts.size(); ++b ) readouts_[ "pho_" + std::to_string( b ) ] = h.counts[ b ];
    readouts_[ "pho_n" ] = h.n;
    readouts_[ "pho_plv" ] = h.plv;
    readouts_[ "pho_mean" ] = h.mean_phase;
  }
  void drive( Engine& e, double ) override
  {
    if ( !kicked_ )
    {
      kicked_ = true;
      // what the player chose (degrees), before the level takes over the rest
      pha_ = e.input_param( "sa", "phase" );
      phb_ = e.input_param( "sb", "phase" );
      if ( !std::isfinite( pha_ ) ) pha_ = 0;
      if ( !std::isfinite( phb_ ) ) phb_ = 0;
      for ( const auto& [ ch, params ] : s_.stimuli )
        for ( const auto& [ key, v ] : params ) e.set_input_param( ch, key, v );
    }
    const int k = std::min( static_cast< int >( t_ / kEpochMs ), kEpochs - 1 );
    if ( k == epoch_ ) return;
    epoch_ = k;
    const int setting = setting_of( meas_, k ), msg = message_of( meas_, k );
    e.set_input_param( "sa", "phase", setting == 0 ? pha_ : phb_ );
    e.set_input_param( "sb", "phase", setting == 0 ? phb_ : pha_ );
    for ( int who = 0; who < 2; ++who )
    {
      const double f = msg == who + 1 ? 1.0 + kMessage : 1.0;
      const char* ch = who == 0 ? "sa" : "sb";
      e.set_input_param( ch, "rate", kRate * f );
      e.set_input_param( ch, "amplitude", kAmp * f );
    }
  }

private:
  int epoch_ = -1;
  double pha_ = 0, phb_ = 0;
};

Spec spec()
{
  Spec s;
  auto& i = s.info;
  i.id = "p_gate";
  i.title = "Which sender is heard";
  i.brief = "Two senders, 'sa' and 'sb', send spikes at the same rate, in waves of 40 beats a second. They differ only in the phase of the wave, and you set each one's phase in the lab. A reference rhythm, 'ref', "
            "beats at the same pace; it is the rhythm of the receiver's own inhibition. Build the receiver: cells that listen to both senders, and inhibitory cells that the reference drives and that inhibit them. "
            "Now and then one sender sends a little more than the other, a message, and 'out' reads the receiver. The receiver should pass on the message of one sender and ignore the message of the other. "
            "When the level swaps the phases of the two senders, it should hear the other one. A receiver that hears only one sender, or one that hears both, does not count. "
            "This is a model of one account of how rhythms might route information. The account is debated, and the level shows that a circuit can do it, not that the brain does.";
  i.chapter = "populations";
  i.view = "gate";
  i.sensors = { "sa", "sb", "ref" };
  i.motors = { "out" };
  i.duration_ms = kEpochMs * kEpochs;
  i.concepts_new = { "phase_gating" };
  i.concepts_used = { "gamma_loop", "coincidence" };
  i.par_neurons = 320;
  i.default_model = "iaf_cond_exp";
  auto wave = []( double weight, bool free_phase ) {
    auto k = in_kind( "sinusoidal_poisson", 0.0, weight );
    k.free_phase = free_phase;
    return k;
  };
  i.kinds = { { "sa", wave( 1.0, true ) }, { "sb", wave( 1.0, true ) }, { "ref", wave( 12.0, false ) }, { "out", micro::rate() } };
  i.recipe = "Relay cells SA and SB (parrot_neuron, 100 each), one train of 'sa' and 'sb' each (weight 1; the level sets 2 Hz mean and 100 Hz depth at 40 Hz, and you set the phase: 90 and 270 degrees). "
             "Receiver cells E (100) and inhibitory cells G (20), iaf_cond_exp (C_m 250, E_L -70, V_th -50, V_reset -60, t_ref 2, E_ex 0, E_in -80). E: g_L 50, tau_syn_in 3. G: g_L 25. "
             "'ref' drives G (weight 12 nS; the level sets 300 Hz mean and 300 Hz depth at 40 Hz). SA to E and SB to E: 50 inputs at 2.4 nS, G to E: 20 inputs at -60 nS, delay 1 ms. "
             "A message raises a sender by a third. The receiver's rate rises by about 5 Hz for the sender whose peaks fall in the quiet part of the inhibition, and hardly at all for the other.";
  i.note = { "Which input is heard",
    "One account says that a rhythm in the receiving area opens a window in every cycle, when its inhibition is low, and that an input is heard when its spikes arrive in that window. "
    "Two senders with the same rate then differ in what the receiver hears only by the phase of their rhythms, and swapping the phases swaps the sender that is heard. This is the idea of "
    "communication through coherence. The evidence for it is disputed: critics find that the rhythms in recordings are too irregular and too weak to act as a clock, and that other things change "
    "with the rhythm too. This level is a model with a clock of its own, fixed by the level, and it shows what a circuit can do with it. It does not show what the brain does.",
    "Fries P (2005) Trends Cogn Sci 9:474-480, doi:10.1016/j.tics.2005.08.011; Fries P (2015) Neuron 88:220-235, doi:10.1016/j.neuron.2015.09.034; Ray S, Maunsell JHR (2015) Trends Cogn Sci 19:78-85, doi:10.1016/j.tics.2014.12.002" };
  s.kind = "task";
  s.schedule = [ & ]( bool ) { return sched(); };
  s.stimuli = { { "sa", { { "rate", kRate }, { "amplitude", kAmp }, { "freq_hz", kFreq } } }, { "sb", { { "rate", kRate }, { "amplitude", kAmp }, { "freq_hz", kFreq } } },
    { "ref", { { "rate", kRefRate }, { "amplitude", kRefAmp }, { "freq_hz", kFreq }, { "phase", 0.0 } } } };
  s.raw = { "sa", "sb", "ref" };
  s.cells = { "out" };
  s.reseed = []( Schedule& c, uint64_t seed, std::map< std::string, double >& extra ) {
    std::vector< int > order = { 0, 1, 2, 3, 4, 5 };   // epoch = setting * 3 + message
    uint64_t x = 0x9E3779B97F4A7C15ULL ^ ( seed * 0xBF58476D1CE4E5B9ULL + 11 );
    auto next = [ & ]() { x ^= x << 13; x ^= x >> 7; x ^= x << 17; return x; };
    for ( int k = 0; k < 4; ++k ) next();
    for ( size_t k = order.size(); k > 1; --k ) std::swap( order[ k - 1 ], order[ next() % k ] );
    for ( int k = 0; k < kEpochs; ++k )
    {
      const int setting = order[ static_cast< size_t >( k ) ] / 3, msg = order[ static_cast< size_t >( k ) ] % 3;
      extra[ "s" + std::to_string( k ) ] = setting;
      extra[ "m" + std::to_string( k ) ] = msg;
      auto& g = c.segs[ static_cast< size_t >( k ) ];
      g.ch = msg == 1 ? "sa" : ( msg == 2 ? "sb" : "ref" );
      g.v = kMessage;
    }
  };
  s.mech_e = []( const Graph& g, Engine& e ) -> std::string {
    const auto OUT = g.out_pops( "out" );
    if ( OUT.empty() ) return "";
    for ( int p : OUT ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about spiking cells that listen to two senders: use a spiking cell, not a rate unit.";
    for ( const char* ch : { "sa", "sb", "ref" } )
      if ( chan_kind( g, g.st.inputs, ch ) != "sinusoidal_poisson" ) return std::string( "The '" ) + ch + "' sensor has to be a rhythm input (a wave of spikes with a frequency and a phase).";
    const auto SA = g.in_pops( "sa" ), SB = g.in_pops( "sb" ), REF = g.in_pops( "ref" );
    if ( SA.empty() || SB.empty() || REF.empty() ) return "";
    if ( Graph::overlap( SA, SB ) ) return "Both senders feed the same cells: the two senders need cells of their own, so that the receiver can hear one of them and not the other.";
    if ( Graph::overlap( SA, OUT ) || Graph::overlap( SB, OUT ) ) return "A sender feeds the receiver directly. Put relay cells in between: each sender feeds cells that only pass its spikes on, and the receiver listens to them.";
    for ( int p : SA ) if ( g.pop( p ).model != "parrot_neuron" ) return "The cells a sender feeds must only pass its spikes on (relay cells): a cell that selects among the spikes before the receiver does not count.";
    for ( int p : SB ) if ( g.pop( p ).model != "parrot_neuron" ) return "The cells a sender feeds must only pass its spikes on (relay cells): a cell that selects among the spikes before the receiver does not count.";
    if ( Graph::overlap( REF, OUT ) ) return "The reference rhythm feeds the receiver directly. It is the rhythm of the receiver's inhibition: let it drive inhibitory cells, and let those cells inhibit the receiver.";
    if ( Graph::overlap( REF, SA ) || Graph::overlap( REF, SB ) ) return "The reference rhythm feeds a sender's cells. It belongs to the receiver: it should drive the cells that inhibit the receiver.";
    for ( int p : REF ) if ( is_rate_model( g.pop( p ).model ) ) return "The cells the reference drives must be spiking cells.";
    for ( const char* ch : { "sa", "sb", "ref" } )
      if ( e.input_weight( ch ) <= 0.0 ) return std::string( "The '" ) + ch + "' sensor needs a positive weight to deliver its spikes.";
    if ( !g.edge( SA, OUT, +1 ) ) return "The receiver does not hear sender a: connect its relay cells to the receiver with excitatory connections.";
    if ( !g.edge( SB, OUT, +1 ) ) return "The receiver does not hear sender b: connect its relay cells to the receiver with excitatory connections. It has to hear both, and let the rhythm choose.";
    if ( !g.edge( REF, OUT, -1 ) ) return "The reference rhythm does not inhibit the receiver: the cells it drives have to inhibit the receiver, so that its inhibition beats with the reference.";
    return "";
  };
  s.judge = []( const Meas& m, std::vector< Crit >& c, std::map< std::string, double >& p ) {
    const Read r = read( m );
    if ( r.done < kEpochs ) return;
    const double floor_hz = m.lo( 5.0 ), frac = m.hi( 0.35 );
    int sel[ 2 ];
    double hi[ 2 ], lo[ 2 ];
    for ( int s = 0; s < 2; ++s )
    {
      const double ga = r.gain( s, 0 ), gb = r.gain( s, 1 );
      sel[ s ] = ga >= gb ? 0 : 1;
      hi[ s ] = std::max( ga, gb );
      lo[ s ] = std::min( ga, gb );
      const std::string t = s == 0 ? "own" : "swap";
      p[ "gain_" + t + "_a" ] = ga;
      p[ "gain_" + t + "_b" ] = gb;
      p[ "ratio_" + t ] = hi[ s ] > 0.05 ? std::max( 0.0, lo[ s ] ) / hi[ s ] : 9.0;
    }
    p[ "base_own_hz" ] = r.hz[ 0 ][ 0 ];
    p[ "base_swap_hz" ] = r.hz[ 1 ][ 0 ];
    const bool answers = hi[ 0 ] >= floor_hz && hi[ 1 ] >= floor_hz;
    const bool selects = answers && lo[ 0 ] <= frac * hi[ 0 ] && lo[ 1 ] <= frac * hi[ 1 ];
    const bool follows = answers && sel[ 0 ] != sel[ 1 ];
    c.push_back( { "answers", answers, ramp( std::min( hi[ 0 ], hi[ 1 ] ), 0.0, floor_hz ), "The receiver does not pass on a message from either sender, at least with one setting of the phases. Its cells need enough input from the sender whose wave falls in the quiet part of the inhibition to fire more when that sender sends more." } );
    c.push_back( { "selects", selects, selects ? 1.0 : 0.3, "The receiver passes on the messages of both senders about equally. The inhibition has to be strong enough, and brief enough, to shut out the sender whose wave falls in the loud part of the cycle, and the two senders must differ in phase." } );
    c.push_back( { "follows", follows, follows ? 1.0 : 0.3, "When the phases are swapped the receiver still hears the same sender. Then the wiring chooses, not the phase. The receiver has to treat the two senders alike, and let the inhibition from the reference rhythm decide which one gets through." } );
  };
  s.ok_verdict = "The receiver hears the sender whose rhythm falls in the quiet part of its inhibition, ignores the other, and hears the other one when the phases are swapped, at the same rates.";
  s.h1 = "Inhibition that beats leaves a quiet moment in every cycle. A spike that arrives in the quiet moment gets through, and one that arrives in the loud moment does not.";
  s.h2 = "Let the reference drive a group of inhibitory cells, and let them inhibit the receiver. Wire both senders to the receiver alike. Then set the phase of each sender, so that one wave falls in the quiet part and the other in the loud part.";
  s.h2_target = "ref";
  s.h3 = "If the receiver hears both senders, make the inhibition stronger, or make its synapses faster so that it fades between beats. If it hears neither, make the connections from the relay cells stronger. "
         "If it hears the same sender after the swap, the two senders are not wired alike, or their phases are too close. The phases that work are about half a cycle apart, and the wave has to peak where the inhibition is low: try a few settings and watch where the receiver's spikes fall in the cycle.";
  s.metric_name = "selectivity";
  s.metric_unit = "";
  s.metric_lower = false;
  s.metric = []( const Meas& m ) {
    const Read r = read( m );
    if ( r.done < kEpochs ) return 0.0;
    double v = 1e9;
    for ( int q = 0; q < 2; ++q )
    {
      const double hi = std::max( r.gain( q, 0 ), r.gain( q, 1 ) ), lo = std::min( r.gain( q, 0 ), r.gain( q, 1 ) );
      v = std::min( v, hi > 0.05 ? std::min( 20.0, hi / std::max( lo, 0.25 ) ) : 0.0 );
    }
    return v;
  };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_p_gate() { return std::make_unique< GateWorld >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( p_gate, 646, "p_gate.json", make_p_gate ) }
