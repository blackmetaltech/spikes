// Diagnosis case "dx_p_decide": see DxSpec below for the patient, the findings and the model. The world is the ordinary world of the underlying task p_decide (see dx_common.h); the circuit
// given to the player is circuits/dx_p_decide.json (the reference circuit with the lesion's projections kept in the file at weight 0).
#include "dx_common.h"

namespace spike::tasks
{
std::unique_ptr< Task > make_dx_p_decide();
namespace
{

DxSpec spec()
{
  DxSpec s;
  s.id = "dx_p_decide";
  s.title = "Diagnosis: the decision that never settles";
  s.inner = "p_decide";
  s.chapter = "populations";
  s.vignette = "(A model, not a patient.) A model of a decision circuit is shown trials of two noisy streams of evidence. It has two pools of cells, one for each answer, and a pool of interneurons that "
               "both pools drive and that inhibits both. One connection of the model has been broken.";
  s.symptoms = "The pools fire at low rates and no pool rises far, except in the trials with the very clearest evidence, where one pool climbs, wins and is right. With clear evidence that is a little weaker, "
               "with weak evidence and with no evidence the pools never settle on one answer. The interneurons are silent. Both pools behave alike.";
  s.candidates = { "A>A+B>B", "A>A", "A>I+B>I", "I>A+I>B", "I>A" };
  s.answer = "A>A+B>B";
  s.labels = {
    { "A>A+B>B", "both pools no longer excite themselves" },
    { "A>A", "pool A no longer excites itself, pool B still does" },
    { "A>I+B>I", "the pools no longer excite the interneurons" },
    { "I>A+I>B", "the interneurons no longer inhibit the pools" },
    { "I>A", "the interneurons no longer inhibit pool A" } };
  s.explain = {
    { "A>A+B>B", "Nothing keeps what a pool has heard, so each pool follows its input and little builds up: the pools stay at low rates, only the very clearest evidence makes one pool win, and the interneurons hear too little to fire." },
    { "A>A", "Pool B alone would still be able to build up, so it would win almost every trial that ends in an answer, whatever the evidence. Here both pools behave alike and neither builds up." },
    { "A>I+B>I", "The interneurons would hear nothing and stay silent, as they do here, but then nothing would hold the pools down: both would climb together to the highest rates and neither could win. Here the pools stay low." },
    { "I>A+I>B", "The interneurons would hear the pools and fire hard, but they would no longer inhibit the pools, so both pools would climb together to the highest rates and neither could win. Here the interneurons are silent and the pools stay low." },
    { "I>A", "Pool A would then climb whatever the other pool does and win almost every trial. Here both pools behave alike and stay low." } };
  s.concepts_new = { "diagnosis" };
  s.concepts_used = { "decision_network", "accumulation" };
  s.hint1 = "Pools that stay at low rates and do not settle: what lets a pool keep what it has heard from the evidence?";
  s.hint2 = "Look at the scope of pool A during a trial with clear evidence.";
  s.hint2_target = "A";
  s.note = { "Pools that cannot hold what they heard",
             "In a network model of decisions the slow recurrent excitation inside each pool is what lets evidence build up: with it weakened the pools follow the input and little is held, so "
             "the pools settle only when the evidence is very clear. Three accounts of decisions exist: drift-diffusion (one accumulator with a bound), competing attractor pools (this model) and urgency "
             "(a signal that grows with time). The first two need something that keeps what was heard, and this case removes it from the pools. No patient is known with exactly this lesion. The case is an exercise "
             "on a model, and the model is one account of how decisions are made.",
             "Wang XJ (2002) Neuron 36:955-968, doi:10.1016/s0896-6273(02)01092-9, PMID 12467598; Roitman JD, Shadlen MN (2002) J Neurosci 22:9475-9489, doi:10.1523/JNEUROSCI.22-21-09475.2002, PMID 12417672; "
             "Gold JI, Shadlen MN (2007) Annu Rev Neurosci 30:535-574, doi:10.1146/annurev.neuro.29.051605.113038, PMID 17600525" };
  return s;
}
}  // namespace

std::unique_ptr< Task > make_dx_p_decide() { return std::make_unique< DxTask >( spec() ); }

}  // namespace spike::tasks

namespace spike::tasks { SPIKE_REGISTER_TASK( dx_p_decide, 642, "dx_p_decide.json", make_dx_p_decide ) }
