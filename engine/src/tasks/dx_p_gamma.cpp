// Diagnosis case "dx_p_gamma": see DxSpec below for the patient, the findings and the model. The world is the ordinary world of the underlying task p_gamma (see dx_common.h); the circuit
// given to the player is circuits/dx_p_gamma.json (the reference circuit with the lesion's projections kept in the file at weight 0).
// The findings are measured on the lesioned reference (the table of the lesion runs in docs/circuits/populations.md, "Lesions of the shipped circuit"; pinned in tasks_populations_test.cpp): with
// the interneurons' inhibition of the pyramidal cells cut the pyramidal cells fire at about 135 Hz and the interneurons at about 206 Hz, with no peak in the gamma band; the other candidates give
// other rates (see that table).
#include "dx_common.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_dx_p_gamma();
namespace
{

DxSpec spec()
{
  DxSpec s;
  s.id = "dx_p_gamma";
  s.title = "Diagnosis: the rhythm that is gone";
  s.inner = "p_gamma";
  s.chapter = "populations";
  s.vignette = "(A model, not a patient.) A model of a cortical circuit has pyramidal cells and a smaller group of fast interneurons, all under a steady drive. In its healthy form the population makes "
               "a gamma rhythm. One connection of the model has been broken.";
  s.symptoms = "The population has no rhythm in the gamma band: its spectrum has no peak there. The pyramidal cells fire fast and steadily, many times their healthy rate, and the intervals "
               "between the spikes of a cell vary less than before. The interneurons fire faster still. Both groups answer the drive.";
  s.candidates = { "I>E", "E>I", "I>I", "I>E+I>I", "E>I+I>E" };
  s.answer = "I>E";
  s.labels = {
    { "I>E", "the interneurons no longer inhibit the pyramidal cells" },
    { "E>I", "the pyramidal cells no longer excite the interneurons" },
    { "I>I", "the interneurons no longer inhibit each other" },
    { "I>E+I>I", "the interneurons no longer inhibit anything" },
    { "E>I+I>E", "the loop between the two groups is cut both ways" } };
  s.explain = {
    { "I>E", "Nothing shuts the pyramidal volleys off, so the pyramidal cells fire fast and steadily, and they drive the interneurons hard. The interneurons still inhibit each other, which holds their rate below the top." },
    { "E>I", "The interneurons would hear only the drive and fire slowly, and the pyramidal cells would still be held down a little. Here the interneurons fire fast." },
    { "I>I", "The pyramidal cells would be silenced by interneurons that fire too fast, and would hardly fire at all. Here the pyramidal cells fire fast." },
    { "I>E+I>I", "Both groups would fire fast, but the interneurons would fire at nearly their top rate, as nothing holds them down. Here they fire fast, but not at the top." },
    { "E>I+I>E", "The interneurons would hear only the drive and fire slowly. Here they fire fast." } };
  s.concepts_new = { "diagnosis" };
  s.concepts_used = { "gamma_loop", "recurrent_inhibition" };
  s.hint1 = "A population that fires fast and steadily, with no beat: what ends each volley of a pyramidal cell population?";
  s.hint2 = "Open the scope of the pyramidal cells and compare their rate with what the wiring should give.";
  s.hint2_target = "E";
  s.note = { "Fast and steady, and no rhythm",
             "In a loop model of gamma, the inhibition that the interneurons send back to the pyramidal cells is what ends each volley and makes the pause before the next. Without it the pyramidal cells "
             "fire fast and steadily at this drive (their rate follows the drive, and the intervals between spikes vary less than in the healthy model, though they are not those of a clock), and the population has no rhythm. In models and in slice work, gamma frequency depends on GABA-A inhibition (Traub 1996, Whittington 2000). No patient is known with exactly "
             "this lesion; the case is an exercise on a model, and it is one account of how gamma arises.",
             "Traub RD, Whittington MA, Colling SB, Buzsaki G, Jefferys JG (1996) J Physiol 493:471-484, doi:10.1113/jphysiol.1996.sp021397; Whittington MA, Traub RD, Kopell N, Ermentrout B, Buhl EH (2000) Int J Psychophysiol 38:315-336, doi:10.1016/s0167-8760(00)00173-2; Borgers C, Kopell N (2003) Neural Comput 15:509-538, doi:10.1162/089976603321192059" };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_dx_p_gamma() { return std::make_unique< DxTask >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( dx_p_gamma, 645, "dx_p_gamma.json", make_dx_p_gamma ) }
