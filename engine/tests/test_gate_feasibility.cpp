// Populations P4: feasibility of "p_gate" (selection of one of two equal-rate inputs by rhythm phase), recorded in research/populations.md section 10.
// Two sender populations (relay cells) are driven by sinusoidal_poisson inputs of the same mean rate and depth and the same frequency, at a phase each. A receiver (excitatory cells E, inhibitory cells I)
// hears both senders; the I cells are driven by a fixed reference rhythm (sinusoidal_poisson, same frequency) and inhibit E. A probe raises the mean rate of one sender; the gain of the receiver
// to a sender is its rise in rate. Selection: with the phases of the player the gain to one sender is a multiple of the gain to the other, and with the phases swapped it is the other way round.
//   test_gate_feasibility                 the reference of p_gate; checks the selection and its swap (the CTest)
//   test_gate_feasibility key=value ...   exploration; prints only
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>
#include "nlohmann/json.hpp"
#include "spike/engine.h"

using nlohmann::json;
using namespace spike;

namespace
{
// The defaults are the reference of p_gate (circuits/p_gate.json): with no arguments the run checks the selection and its swap.
std::map< std::string, double > P = { { "ns", 100 }, { "ne", 100 }, { "ni", 20 }, { "freq", 40 }, { "rate", 2 }, { "amp", 100 }, { "probe", 10 }, { "pa", 90 }, { "pb", 270 },
  { "w_se", 2.4 }, { "deg_se", 50 }, { "w_ie", 60.0 }, { "deg_ie", 20 }, { "ref_rate", 300 }, { "ref_amp", 300 }, { "ref_phase", 0 }, { "w_ref", 12.0 }, { "tau_in", 3.0 }, { "tau_ex", 2.0 },
  { "vth", -50.0 }, { "seed", 7 }, { "epoch", 2500 }, { "drop", 300 }, { "reps", 1 }, { "w_ee", 0.0 }, { "gl", 50.0 }, { "pfrac", 0.3 } };

json circuit()
{
  auto cell = [ & ]( const char* id, int n, const char* model ) {
    const double gl = std::string( id ) == "E" ? P[ "gl" ] : 25.0;
    json c = { { "id", id }, { "n", n }, { "model", model } };
    if ( std::string( model ) == "iaf_cond_exp" )
      c[ "params" ] = { { "C_m", 250.0 }, { "g_L", gl }, { "E_L", -70.0 }, { "V_th", P[ "vth" ] }, { "V_reset", -60.0 }, { "t_ref", 2.0 }, { "E_ex", 0.0 }, { "E_in", -80.0 }, { "tau_syn_ex", P[ "tau_ex" ] }, { "tau_syn_in", P[ "tau_in" ] }, { "V_m", -70.0 } };
    else c[ "params" ] = json::object();
    return c;
  };
  json c = { { "schema_version", 1 }, { "resolution_ms", 0.1 }, { "seed", static_cast< uint64_t >( P[ "seed" ] ) } };
  c[ "populations" ] = json::array( { cell( "SA", static_cast< int >( P[ "ns" ] ), "parrot_neuron" ), cell( "SB", static_cast< int >( P[ "ns" ] ), "parrot_neuron" ), cell( "E", static_cast< int >( P[ "ne" ] ), "iaf_cond_exp" ), cell( "I", static_cast< int >( P[ "ni" ] ), "iaf_cond_exp" ) } );
  auto proj = [ & ]( const char* pre, const char* post, int k, double w ) {
    return json{ { "pre", pre }, { "post", post }, { "rule", "fixed_indegree" }, { "indegree", k }, { "synapse", { { "weight", w }, { "delay", 1.0 } } } };
  };
  json pr = json::array();
  pr.push_back( proj( "SA", "E", static_cast< int >( P[ "deg_se" ] ), P[ "w_se" ] ) );
  pr.push_back( proj( "SB", "E", static_cast< int >( P[ "deg_se" ] ), P[ "w_se" ] ) );
  pr.push_back( proj( "I", "E", static_cast< int >( P[ "deg_ie" ] ), -P[ "w_ie" ] ) );
  if ( P[ "w_ee" ] != 0 ) pr.push_back( proj( "E", "E", 10, P[ "w_ee" ] ) );
  c[ "projections" ] = pr;
  auto sin_in = [ & ]( const char* name, const char* tgt, double rate, double amp, double phase, double w ) {
    return json{ { "name", name }, { "kind", "sinusoidal_poisson" }, { "targets", json::array( { tgt } ) }, { "weight", w }, { "rate", rate }, { "amplitude", amp }, { "freq_hz", P[ "freq" ] }, { "phase", phase } };
  };
  c[ "inputs" ] = json::array( { sin_in( "sa", "SA", P[ "rate" ], P[ "amp" ], P[ "pa" ], 1.0 ), sin_in( "sb", "SB", P[ "rate" ], P[ "amp" ], P[ "pb" ], 1.0 ), sin_in( "ref", "I", P[ "ref_rate" ], P[ "ref_amp" ], P[ "ref_phase" ], P[ "w_ref" ] ) } );
  c[ "outputs" ] = json::array( { { { "name", "e" }, { "kind", "rate" }, { "neurons", json::array( { "E" } ) } }, { { "name", "i" }, { "kind", "rate" }, { "neurons", json::array( { "I" } ) } } } );
  return c;
}
}  // namespace

int main( int argc, char** argv )
{
  for ( int k = 1; k < argc; ++k )
  {
    const std::string a = argv[ k ];
    const size_t eq = a.find( '=' );
    if ( eq == std::string::npos ) continue;
    if ( !P.count( a.substr( 0, eq ) ) ) { std::printf( "unknown key %s\n", a.substr( 0, eq ).c_str() ); return 2; }
    P[ a.substr( 0, eq ) ] = std::atof( a.substr( eq + 1 ).c_str() );
  }
  const auto wall0 = std::chrono::steady_clock::now();
  Engine eng;
  if ( !eng.load( circuit().dump() ) ) { std::printf( "load error: %s\n", eng.error().c_str() ); return 1; }
  const int ne = static_cast< int >( P[ "ne" ] ), ns = static_cast< int >( P[ "ns" ] ), ni = static_cast< int >( P[ "ni" ] );
  const int e0 = 2 * ns, i0 = 2 * ns + ne;
  double t = 0;
  // epochs: (phases: 0 own, 1 swapped) x (probe: none, A, B)
  const char* pn[] = { "none", "A up", "B up" };
  double ge[ 2 ][ 3 ];
  for ( int cfg = 0; cfg < 2; ++cfg )
  {
    eng.set_input_param( "sa", "phase", cfg == 0 ? P[ "pa" ] : P[ "pb" ] );
    eng.set_input_param( "sb", "phase", cfg == 0 ? P[ "pb" ] : P[ "pa" ] );
    for ( int pr = 0; pr < 3; ++pr )
    {
      double se = 0, si = 0;
      int n = 0;
      for ( int rep = 0; rep < static_cast< int >( P[ "reps" ] ); ++rep )
      {
        for ( int sd = 0; sd < 2; ++sd )   // the message: the whole wave of one sender is scaled up (its shape, and so its peakiness, stays)
        {
          const bool up = pr == sd + 1;
          const double f = up && P[ "pfrac" ] > 0 ? 1.0 + P[ "pfrac" ] : 1.0;
          eng.set_input( sd == 0 ? "sa" : "sb", P[ "rate" ] * f + ( up && P[ "pfrac" ] <= 0 ? P[ "probe" ] : 0.0 ) );
          if ( P[ "pfrac" ] > 0 ) eng.set_input_param( sd == 0 ? "sa" : "sb", "amplitude", P[ "amp" ] * f );
        }
        eng.step( P[ "epoch" ] );
        if ( !eng.last_step_ok() ) { std::printf( "step error %s\n", eng.error().c_str() ); return 1; }
        double sab = 0, sbb = 0;
        for ( const Spike& s : eng.drain_spikes() )
        {
          if ( s.t_ms - t < P[ "drop" ] ) continue;
          if ( s.neuron >= e0 && s.neuron < e0 + ne ) se += 1;
          else if ( s.neuron >= i0 && s.neuron < i0 + ni ) si += 1;
          else if ( s.neuron < ns ) sab += 1;
          else if ( s.neuron < 2 * ns ) sbb += 1;
        }
        t += P[ "epoch" ];
        const double dur = ( P[ "epoch" ] - P[ "drop" ] ) / 1000.0;
        (void) sab; (void) sbb;
        ge[ cfg ][ pr ] = ( se += 0 ) / dur / ne;
        n++;
        std::printf( "  cfg %d %-5s E %6.2f Hz  I %6.2f Hz  senders %5.1f / %5.1f Hz\n", cfg, pn[ pr ], se / dur / ne, si / dur / ni, sab / dur / ns, sbb / dur / ns );
      }
    }
  }
  std::printf( "gain (own phases)    A %6.2f  B %6.2f   ratio A/B %6.2f\n", ge[ 0 ][ 1 ] - ge[ 0 ][ 0 ], ge[ 0 ][ 2 ] - ge[ 0 ][ 0 ], ( ge[ 0 ][ 1 ] - ge[ 0 ][ 0 ] ) / std::max( 0.05, ge[ 0 ][ 2 ] - ge[ 0 ][ 0 ] ) );
  std::printf( "gain (swapped)       A %6.2f  B %6.2f   ratio A/B %6.2f\n", ge[ 1 ][ 1 ] - ge[ 1 ][ 0 ], ge[ 1 ][ 2 ] - ge[ 1 ][ 0 ], ( ge[ 1 ][ 1 ] - ge[ 1 ][ 0 ] ) / std::max( 0.05, ge[ 1 ][ 2 ] - ge[ 1 ][ 0 ] ) );
  std::printf( "wall %.2f s\n", std::chrono::duration< double >( std::chrono::steady_clock::now() - wall0 ).count() );
  if ( argc > 1 ) return 0;   // exploration with other values: print only
  const double oa = ge[ 0 ][ 1 ] - ge[ 0 ][ 0 ], ob = ge[ 0 ][ 2 ] - ge[ 0 ][ 0 ], sa = ge[ 1 ][ 1 ] - ge[ 1 ][ 0 ], sb = ge[ 1 ][ 2 ] - ge[ 1 ][ 0 ];
  const bool ok = oa > 5.0 && ob < 0.35 * oa && sb > 5.0 && sa < 0.35 * sb;
  std::printf( "%s: the reference selects sender A at its phases and sender B with the phases swapped\n", ok ? "PASS" : "FAIL" );
  return ok ? 0 : 1;
}
