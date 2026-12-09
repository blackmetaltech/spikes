// Micro-puzzle "p_gamma" (populations chapter, concept "gamma_loop"): pyramidal cells and fast interneurons make a rhythm of their own under a constant drive.
//
// WORLD (one run; sensor 'drive' is a constant Poisson input, motor 'e' reads the pyramidal cells and motor 'i' the interneurons). The drive is level (the same rate on every cell for the
// whole run, nothing in it keeps time); the first 500 ms are dropped, the rest is analysed. Quick: 2 s analysed; full: 3 s. Then two checks of the loop run on the same network, one after the other: the projections from the interneurons to the pyramidal
// cells are switched off (150 ms to settle, 600 ms analysed), then they are given back and the projections from the pyramidal cells to the interneurons are switched off (the same).
// The weights are given back at the end of the run.
// SCORING (E: the population rate of the pyramidal cells in 1 ms bins; the spectrum is Welch's, segments of 512 ms)
//   rhythm    the largest peak of the E spectrum between 4 and 150 Hz lies between 30 and 80 Hz                                      the gamma band (a sharp slower rhythm has its fundamental there, not its harmonics)
//   clear     that peak stands well above the median power of the spectrum                                                              a clear rhythm, not a bump in noise
//   sparse    the pyramidal cells fire a few times a second and the rhythm is several times faster than a cell fires                    the cells take turns; the rhythm belongs to the population
//   irregular the inter-spike intervals of single pyramidal cells vary (coefficient of variation well above that of a clock)           firing is irregular while the population is rhythmic
//   loop      with either link of the loop switched off there is no gamma peak left (segments of 256 ms, a peak of 30 to 80 Hz over 10 times the median)   the loop makes the rhythm, not a group of cells that keeps time
//   engaged   hardly any pyramidal cell is silent and the interneurons fire                                                             the whole population takes part
// Not scored: the lag of the interneurons behind the pyramidal cells (part "lag_ms", about 1.5 ms in the reference: set by the 1 ms delay, so it does not tell a loop from other rhythms), and the phase locking of the pyramidal spikes to the rhythm (the LFP proxy is made from those same spikes, so it is partly built in: research/populations.md section 2).
// MECHANISM (Engine::structure()): spiking cells; every input is a constant one (poisson or dc: a rhythm that is put in by the input is not made by the cells); the drive reaches the pyramidal
// cells; the pyramidal cells excite the interneurons and the interneurons inhibit the pyramidal cells (an excitatory to inhibitory to excitatory loop). That the loop makes the rhythm is
// not read from the wiring (a token weight, or a group of cells that fire on a clock, passes any wiring test): the two checks of the loop above do it.
// Biology: Whittington et al. 2000, Traub et al. 1996, Borgers and Kopell 2003, Brunel and Wang 2003 (the loop and its frequency); Buzsaki and Wang 2012. What the rhythm is for is not scored.
#include "pop_sync.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_p_gamma();
namespace
{
using namespace bestiary;
using namespace tl;
using namespace pop;

constexpr double kWarmMs = 500, kQuickRunMs = 2500, kFullRunMs = 3500, kDriveHz = 1500;
constexpr double kSettleMs = 150, kProbeMs = 600, kProbeSegment = 256, kProbeProminence = 10.0;   // each check of the loop: settle, then analyse
constexpr double kChecksMs = 2 * ( kSettleMs + kProbeMs );
constexpr double kFullMs = kFullRunMs + kChecksMs;

Schedule sched( bool quick )
{
  Schedule s;
  const double run = quick ? kQuickRunMs : kFullRunMs;
  s.dur = run + kChecksMs;
  s.segs.push_back( { "drive", 0, s.dur, kDriveHz } );
  s.wins.push_back( { "run", kWarmMs, run } );
  s.wins.push_back( { "cut_ie", run + kSettleMs, run + kSettleMs + kProbeMs } );
  s.wins.push_back( { "cut_ei", run + 2 * kSettleMs + kProbeMs, s.dur } );
  return s;
}

struct Read
{
  Peak pk;
  double e_hz = 0, i_hz = 0, cv = -1, silent = 1, lag = 0;
  size_t e_cells = 0;
};
Read read( const Meas& m )
{
  Read r;
  const Win* w = m.win( "run" );
  if ( !w ) return r;
  const auto e = rate_series( m, "e", w->t0, w->t1 ), i = rate_series( m, "i", w->t0, w->t1 );
  r.pk = spectrum_peak( e, 4.0, 150.0 );
  r.e_hz = m.hz( "e", "run" );
  r.i_hz = m.hz( "i", "run" );
  const auto by = spikes_by_cell( m, "e", w->t0, w->t1 );
  r.cv = mean_cv( by, 4 );
  const double cells = m.pool.count( "e" ) ? m.pool.at( "e" ) : 0.0;
  r.e_cells = static_cast< size_t >( cells );
  r.silent = cells > 0 ? 1.0 - static_cast< double >( by.size() ) / cells : 1.0;
  r.lag = follow_lag( e, i, 8 );
  return r;
}

/// One check of the loop: the peak of the pyramidal population rate (segments of 256 ms) while a link of the loop is switched off. `rhythm` is a gamma peak that is still there.
struct Check
{
  Peak pk;
  bool seen = false, rhythm = false;
};
Check read_check( const Meas& m, const char* win )
{
  Check c;
  const Win* w = m.win( win );
  if ( !w || m.dur < w->t1 - 1e-6 ) return c;
  c.seen = true;
  c.pk = spectrum_peak( rate_series( m, "e", w->t0, w->t1 ), 4.0, 150.0, static_cast< int >( kProbeSegment ) );
  c.rhythm = c.pk.hz >= 30.0 && c.pk.hz <= 80.0 && c.pk.prominence >= kProbeProminence;
  return c;
}

/// The scripted world that also publishes what the three instruments of the lab draw (every 100 ms of model time, once a spectrum segment is there): the spectrum of the pyramidal population
/// (spec_*), the band-passed rate with its phase, the LFP proxy of the last 400 ms (lfp_*), the spike-phase histograms of the pyramidal cells and of the interneurons with their locking values
/// (phe_*, phi_*), and the running numbers of the judge (peak_hz, prominence, e_rate_hz, i_rate_hz, cv). All of it is computed with spike/populations.h from what the run has recorded.
class GammaWorld : public Scripted
{
public:
  explicit GammaWorld( Spec s ) : Scripted( std::move( s ) ) {}

  void reset( uint64_t seed ) override
  {
    Scripted::reset( seed );
    phase_ = 0;   // (a link still switched off on an engine that is used again is given back at the first step: see check_step)
  }

protected:
  double run_end() const { return cur_.dur - kChecksMs; }

  void drive( Engine& e, double dt ) override
  {
    Scripted::drive( e, dt );
    check_step( e, t_ < run_end() ? 0 : ( t_ < run_end() + kSettleMs + kProbeMs ? 1 : 2 ) );
  }
  void observe( Engine& e, double dt ) override
  {
    Scripted::observe( e, dt );
    if ( finished() ) check_step( e, 0 );
  }

  /// The checks of the loop: phase 1 switches off every projection from the cells 'i' reads to the cells 'e' reads, phase 2 every one from 'e' to 'i'; phase 0 gives the weights back.
  void check_step( Engine& e, int phase )
  {
    if ( phase == phase_ && !( phase == 0 && !cut_.empty() ) ) return;
    phase_ = phase;
    const auto E = g_.out_pops( "e" ), I = g_.out_pops( "i" );
    auto among = []( const std::vector< int >& v, int p ) { return std::find( v.begin(), v.end(), p ) != v.end(); };
    std::set< int > want;
    for ( const auto& pr : g_.st.projections )
      if ( ( phase == 1 && among( I, pr.pre_index ) && among( E, pr.post_index ) ) || ( phase == 2 && among( E, pr.pre_index ) && among( I, pr.post_index ) ) ) want.insert( pr.index );
    for ( int k : std::set< int >( cut_ ) )
      if ( !want.count( k ) && e.scale_projection( k, 1.0 ) ) cut_.erase( k );
    for ( int k : want )
      if ( !cut_.count( k ) && e.scale_projection( k, 0.0 ) ) cut_.insert( k );
  }

  void on_observe() override
  {
    readouts_[ "warm_ms" ] = kWarmMs;
    readouts_[ "run_ms" ] = run_end();
    readouts_[ "check" ] = phase_;   // 0: the analysed run, 1: the interneurons' inhibition is off, 2: the pyramidal cells' excitation is off
    const long t = static_cast< long >( t_ + 0.5 );
    if ( t > static_cast< long >( run_end() ) || t < static_cast< long >( kWarmMs ) + 512 || t % 100 != 0 ) return;   // (the instruments show the analysed run, not the checks)
    Meas m = measure();
    m.wins = { { "run", kWarmMs, static_cast< double >( t ) } };
    const auto e = rate_series( m, "e", kWarmMs, static_cast< double >( t ) );
    const Read r = read( m );
    readouts_[ "peak_hz" ] = r.pk.hz;
    readouts_[ "prominence" ] = std::min( 1000.0, r.pk.prominence );
    readouts_[ "e_rate_hz" ] = r.e_hz;
    readouts_[ "i_rate_hz" ] = r.i_hz;
    readouts_[ "cv" ] = r.cv;
    // spectrum, 0 to 150 Hz
    const populations::Spectrum sp = populations::welch_spectrum( e, 1000.0, 512 );
    int n = 0;
    for ( size_t k = 0; k < sp.freq_hz.size() && sp.freq_hz[ k ] <= 150.0; ++k, ++n ) readouts_[ "spec_" + std::to_string( k ) ] = sp.power[ k ];
    readouts_[ "spec_n" ] = n;
    readouts_[ "spec_df" ] = sp.df_hz;
    // LFP proxy: the band-passed population rate, zero lag, the last 400 ms without the last 50 (the end of an FFT band-pass is not reliable)
    const auto lfp = populations::bandpass_zero_phase( e, 1000.0, 30.0, 80.0 );
    const long end = static_cast< long >( lfp.size() ) - 50, start = std::max( 0L, end - 400 );
    int q = 0;
    for ( long k = start; k < end; k += 2, ++q ) readouts_[ "lfp_" + std::to_string( q ) ] = lfp[ static_cast< size_t >( k ) ];
    readouts_[ "lfp_n" ] = q;
    readouts_[ "lfp_t0" ] = kWarmMs + static_cast< double >( start );
    readouts_[ "lfp_dt" ] = 2.0;
    // spike phase against that rhythm (the first and the last 100 ms of the record are left out)
    const auto ph = populations::analytic_phase( e, 1000.0, 30.0, 80.0 );
    if ( ph.size() > 300 )
    {
      const std::vector< double > mid( ph.begin() + 100, ph.end() - 100 );
      const double t0 = kWarmMs + 100.0;
      for ( const char* key : { "e", "i" } )
      {
        std::vector< double > times;
        for ( const auto& [ cell, v ] : spikes_by_cell( m, key, kWarmMs, static_cast< double >( t ) ) ) times.insert( times.end(), v.begin(), v.end() );
        const auto h = populations::spike_phase_histogram( times, mid, t0, 1.0, 12 );
        const std::string k = std::string( "ph" ) + key + "_";
        for ( size_t b = 0; b < h.counts.size(); ++b ) readouts_[ k + std::to_string( b ) ] = h.counts[ b ];
        readouts_[ k + "n" ] = h.n;
        readouts_[ k + "plv" ] = h.plv;
        readouts_[ k + "mean" ] = h.mean_phase;
      }
    }
  }

  int phase_ = 0;
  std::set< int > cut_;   // the projections that are switched off now
};

Spec spec()
{
  Spec s;
  auto& i = s.info;
  i.id = "p_gamma";
  i.title = "A rhythm from a loop";
  i.brief = "A constant drive arrives on the 'drive' sensor: the same rate on every cell for the whole run, with no beat in it. Build a population of pyramidal cells and a smaller one of fast interneurons so that "
            "the population makes a rhythm of its own. The pyramidal cells excite the interneurons, and the interneurons inhibit the pyramidal cells and each other: each volley of pyramidal spikes calls up "
            "inhibition that shuts them off, and when the inhibition fades the next volley begins. 'e' reads the pyramidal cells and 'i' the interneurons. The rhythm should lie in the gamma band, "
            "and it should be clear in the spectrum of the pyramidal population. A single pyramidal cell should still fire only now and then and at irregular intervals: it takes part in the rhythm "
            "on some cycles and skips others. A circuit that is given a rhythm by its input, or whose cells just fire fast, does not count. After the run the level switches off, one after the other, "
            "the inhibition of the pyramidal cells and their excitation of the interneurons, to check that the loop is what keeps the time: the rhythm has to go when either link goes.";
  i.chapter = "populations";
  i.view = "lfp";
  i.sensors = { "drive" };
  i.motors = { "e", "i" };
  i.duration_ms = kFullMs;
  i.concepts_new = { "gamma_loop" };
  i.concepts_used = { "wilson_cowan", "recurrent_inhibition" };
  i.par_neurons = 500;
  i.default_model = "iaf_cond_exp";
  i.kinds = { { "drive", in_kind( "poisson", kDriveHz, 6.0 ) }, { "e", micro::rate() }, { "i", micro::rate() } };
  i.recipe = "Pyramidal cells E (400) and interneurons I (100), iaf_cond_exp (C_m 250, E_L -70, V_th -50, V_reset -60, t_ref 2, E_ex 0, E_in -80, tau_syn_in 8). E: g_L 28, tau_syn_ex 2. I: g_L 25, tau_syn_ex 1. "
             "Fixed in-degree connections, delay 1 ms: E to I with 160 inputs at 5.5 nS, I to E with 40 inputs at -5, I to I with 40 inputs at -3. The drive is a Poisson input, weight 6 nS on every cell of E and I; "
             "the level sets 1500 Hz per cell. The population rhythm sits near 48 Hz, a pyramidal cell fires about 7 times a second and an interneuron about 33. After the analysed run the I to E projections "
             "and then the E to I projections are switched off for 0.75 s each (150 ms to settle, 600 ms analysed) and given back at the end: with either one off the rate goes up or the peak falls under 10 times the median.";
  i.note = { "A rhythm made by a loop",
    "Pyramidal cells excite fast interneurons, and the interneurons inhibit the pyramidal cells. A volley of pyramidal spikes calls up inhibition, the inhibition silences the pyramidal cells for a few "
    "milliseconds, and when it fades they fire together again: the population has a rhythm although its drive is steady and each cell fires only now and then. The frequency depends on how fast "
    "the inhibition rises and decays and on the drive. What gamma does in the brain is debated, and critics point out that gamma power is often low and varies with the stimulus; "
    "this level only shows that an excitatory-inhibitory loop is enough to make a population rhythm. The level calls the 30 to 80 Hz band gamma; conventions differ (Buzsaki and Wang use 30 to 90 Hz, "
    "the abstract of Whittington and colleagues 12 to 80 Hz). The LFP proxy in the lab is the pyramidal population rate, passed through a zero-phase filter offline (30 to 80 Hz), so it is made from the pyramidal "
    "spikes themselves and the phase locking of those spikes to it is partly built in. After the run the level switches off each link of the loop in turn: with either one gone the gamma peak must be gone.",
    "Whittington MA, Traub RD, Kopell N, Ermentrout B, Buhl EH (2000) Int J Psychophysiol 38:315-336, doi:10.1016/s0167-8760(00)00173-2; Brunel N, Wang XJ (2003) J Neurophysiol 90:415-430, doi:10.1152/jn.01095.2002; "
    "Buzsaki G, Wang XJ (2012) Annu Rev Neurosci 35:203-225, doi:10.1146/annurev-neuro-062111-150444" };
  s.schedule = [ & ]( bool quick ) { return sched( quick ); };
  s.raw = { "drive" };
  s.cells = { "e", "i" };
  s.mech_e = []( const Graph& g, Engine& e ) -> std::string {
    const auto E = g.out_pops( "e" ), I = g.out_pops( "i" );
    if ( E.empty() || I.empty() ) return "";
    for ( int p : E ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about a rhythm of spiking cells: use spiking cells, not rate units.";
    for ( int p : I ) if ( is_rate_model( g.pop( p ).model ) ) return "This level is about a rhythm of spiking cells: use spiking cells, not rate units.";
    if ( Graph::overlap( E, I ) ) return "'e' and 'i' read the same cells: the pyramidal cells and the interneurons need a population each.";
    for ( const auto& c : g.st.inputs )
      if ( c.kind != "poisson" && c.kind != "dc" )
        return "The drive has to be steady. An input that beats, or that carries a pattern of its own, puts the rhythm in from outside; here the rhythm has to be made by the cells.";
    if ( e.input_weight( "drive" ) <= 0.0 ) return "The drive has to excite the cells: give the sensor a positive weight.";
    const auto D = g.in_pops( "drive" );
    if ( !Graph::overlap( D, E ) ) return "The drive has to reach the pyramidal cells: connect the 'drive' sensor to the cells that 'e' reads.";
    if ( !g.edge( E, I, +1 ) ) return "The interneurons are not driven by the pyramidal cells. The rhythm comes from a loop: the pyramidal cells have to excite the interneurons.";
    if ( !g.edge( I, E, -1 ) ) return "The interneurons do not inhibit the pyramidal cells. The rhythm comes from a loop: the interneurons have to inhibit the pyramidal cells so that each volley shuts itself off.";
    return "";
  };
  s.judge = []( const Meas& m, std::vector< Crit >& c, std::map< std::string, double >& p ) {
    const Win* w = m.win( "run" );
    if ( !w ) return;
    const Read r = read( m );
    const double need_prom = m.tol > 1.2 ? 15.0 : ( m.tol < 0.9 ? 25.0 : 20.0 );
    const double need_ratio = m.tol > 1.2 ? 2.5 : 3.0;
    const double need_cv = m.tol > 1.2 ? 0.5 : ( m.tol < 0.9 ? 0.6 : 0.55 );
    p[ "peak_hz" ] = r.pk.hz;
    p[ "prominence" ] = std::min( 1000.0, r.pk.prominence );
    p[ "e_rate_hz" ] = r.e_hz;
    p[ "i_rate_hz" ] = r.i_hz;
    p[ "cv" ] = r.cv;
    p[ "silent_share" ] = r.silent;
    p[ "lag_ms" ] = r.lag;
    const bool in_band = r.pk.hz >= 30.0 && r.pk.hz <= 80.0;
    const bool clear = in_band && r.pk.prominence >= need_prom;
    const bool sparse = r.e_hz >= 1.0 && r.e_hz <= 10.0 && r.pk.hz > 0 && r.pk.hz >= need_ratio * r.e_hz;
    const bool irregular = r.cv >= need_cv;
    const bool engaged = r.silent <= 0.1 && r.i_hz >= 5.0;
    const Check ie = read_check( m, "cut_ie" ), ei = read_check( m, "cut_ei" );
    p[ "cut_ie_peak_hz" ] = ie.pk.hz;
    p[ "cut_ie_prominence" ] = std::min( 1000.0, ie.pk.prominence );
    p[ "cut_ei_peak_hz" ] = ei.pk.hz;
    p[ "cut_ei_prominence" ] = std::min( 1000.0, ei.pk.prominence );
    const bool loop = ie.seen && ei.seen && !ie.rhythm && !ei.rhythm;
    const std::string loop_msg = ie.rhythm ? "The gamma rhythm stays when the inhibition of the pyramidal cells by the interneurons is switched off for a moment, so that inhibition is not what keeps the time. Something else beats: a group of cells that fire on a clock, or an input. The rhythm has to come from the loop."
                                           : "The gamma rhythm stays when the excitation of the interneurons by the pyramidal cells is switched off for a moment, so the interneurons are not answering the pyramidal cells. The rhythm has to come from the loop.";
    c.push_back( { "rhythm", in_band, in_band ? 1.0 : 0.2, "The population has no rhythm in the gamma band: its spectrum has no peak in that band that rises above the rest." } );
    c.push_back( { "clear", clear, clear ? 1.0 : ramp( r.pk.prominence, 1.0, need_prom ), "There is a peak in the gamma band, but it does not stand out of the noise. A rhythm made by a loop is sharp: the same cycle repeats volley after volley." } );
    c.push_back( { "sparse", sparse, sparse ? 1.0 : 0.3, "The pyramidal cells do not fire sparsely: either they fire fast and almost without a break, or hardly at all. Each cell should fire a few times a second, many times less often than the rhythm beats." } );
    c.push_back( { "irregular", irregular, irregular ? 1.0 : ramp( r.cv, 0.0, need_cv ), "The single pyramidal cells fire like clocks. In this rhythm each cell takes part on some cycles and skips others, so the intervals between its spikes vary." } );
    c.push_back( { "engaged", engaged, engaged ? 1.0 : 0.3, "Part of the population stays silent, or the interneurons do not fire. Every pyramidal cell should take part, and the interneurons should be active." } );
    c.push_back( { "loop", loop, loop ? 1.0 : 0.3, loop_msg } );
  };
  s.ok_verdict = "The cells make a gamma rhythm of their own under a steady drive: a clear peak in the spectrum, with the pyramidal cells firing sparsely and irregularly and the interneurons answering them.";
  s.h1 = "A volley of pyramidal spikes can call up inhibition that shuts the volley off. When the inhibition fades the next volley begins.";
  s.h2 = "Let the pyramidal cells excite the interneurons, let the interneurons inhibit the pyramidal cells, and let the interneurons inhibit each other. Give the drive to both groups.";
  s.h2_target = "i";
  s.h3 = "If there is no rhythm, strengthen the excitation of the interneurons or their inhibition of the pyramidal cells a little at a time. If the pyramidal cells fire fast and steadily, the inhibition is too weak or too late. "
         "If they hardly fire, the drive or the inhibition is too strong. In these cells the interneurons need inhibition from each other too: without it they fire so fast that the pyramidal cells are silenced. "
         "Cutting a connection of the loop in the lesion lab shows what it does.";
  s.metric_name = "peak";
  s.metric_unit = "Hz";
  s.metric_lower = false;
  s.metric = []( const Meas& m ) { return read( m ).pk.hz; };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_p_gamma() { return std::make_unique< GammaWorld >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( p_gamma, 643, "p_gamma.json", make_p_gamma ) }
