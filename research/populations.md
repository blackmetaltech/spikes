# Populations research: decision, gamma, coincidence, gating

Research for the Populations chapter (`docs/superpowers/specs/2026-12-09-populations-design.md`), iteration P1. The engine inputs, the `lfp_proxy` output and the analysis functions named below are in the engine now (`docs/CIRCUIT-FORMAT.md`, `engine/include/spike/populations.h`).

Conventions
- **[V]**: the claim was checked against the PubMed record (title and abstract) of the cited paper on 2026-12-09. Abstract level only: no full text was read.
- **[run]**: a number printed by `engine/tests/test_populations_feasibility.cpp` (quoted as printed) or by another test in this repository.
- **[not run]**: nothing was simulated for it in P1.
- A claim that no verified paper supports is not cited. It is listed under "Not cited".
- The thirteen sources are in `research/populations-citations.json` (PMID and DOI). Every record was read in PubMed, and every DOI was checked against Crossref with the checker's own comparison (`tools/citations/check.py`, title, first author, year, volume, page): 13 of 13 ok. Kuhn et al. 2003 is also in the game registry `catalog/citations.json` because `docs/CIRCUIT-FORMAT.md` cites it.
- One correction while checking: Traub et al. 1996 is titled "Analysis of gamma rhythms in the rat hippocampus in vitro and in vivo" (a first draft had "and in a model").

## 1. Decision by accumulation

**What is known [V].** Roitman and Shadlen 2002 recorded area LIP in monkeys during a random-dot motion task with reaction time. Accuracy and speed both rose with motion strength. LIP rates ramped during the decision, steeper for stronger motion and shorter reaction times, and a threshold level of LIP activity seemed to mark the end of the decision. Wang 2002 built a cortical network model where slow recurrent excitation and feedback inhibition give attractor dynamics that amplify the difference between conflicting inputs and make a binary choice; the model accounts for the psychometric function and the reaction times, and the slow integration is attributed to NMDA-mediated recurrent excitation. Gold and Shadlen 2007 review the field: deliberation and commitment are shared elements of simple decisions.

**Cells.** Two pools of excitatory cells, one per choice, and one pool of inhibitory cells. Each pool gets its own evidence stream.

**Wiring.** Each pool excites itself (the slow part). Both pools excite the interneurons, and the interneurons inhibit both pools. A pool gets no input from the other stream. This is the wiring `p_decide` reads from `Engine::structure()`.

**Scorable behaviour.**
- The pool that gets the stronger stream ramps and crosses a bound; the ramp slope grows with coherence (Roitman and Shadlen 2002 [V]).
- Accuracy rises with coherence and the time to commit lengthens as coherence falls.
- At coherence 0 the choice has no strong bias (a coin flip in the limit). The check can only reject a strong favourite, see section 6.3.
- Tools in P1: `pool_ramp` (slope, fit quality), `commit_time` (first time a pool holds above a bound), `evidence_poisson` (the stimulus).

**Minimum circuit.** Two self-exciting pools and an interneuron pool. A relay with no recurrent connection follows the input and has an integration time near the membrane time constant, so it fails the ramp check; a hard threshold on the input difference fails because it does not integrate over time (the spec's anti-goal).

**NEST can.** Conductance-based integrate-and-fire cells (`iaf_cond_exp`, `iaf_cond_alpha`) with a long excitatory time constant stand in for NMDA recurrence. `ht_neuron` and `aeif_cond_beta_multisynapse` have explicit NMDA ports.

**NEST cannot, or not cheaply.** The voltage-dependent NMDA block is only in those two models. Cell counts are limited by the 20000-neuron budget and the time budget of a check.

**[run in P2].** A decision network was simulated in P2 (section 6.3): the pools reach a bound, the psychometric curve rises and the reaction time falls with coherence, in short trials.

**Lesions.** Weaken self-excitation (`dx_p_decide`): no commitment, chance accuracy at low coherence, short flat reaction time. Cut the inhibition: both pools ramp together and there is no winner.

**Contested [V for the accounts named].** Wang 2002 is an attractor account. Roitman and Shadlen 2002 (PMID 12417672, abstract read in PubMed) report that LIP neurons integrate signals and accumulate evidence, and that a threshold level of LIP activity appears to mark the completion of the decision: that is the bounded-accumulator (drift-diffusion) reading. Gold and Shadlen 2007 (PMID 17600525) review decision formation, deliberation and commitment, in general. The notebooks of `p_accumulate`, `p_decide` and `dx_p_decide` name drift-diffusion (a bounded accumulator), competing attractor pools and urgency, and cite these three papers. Urgency has no source checked here and is not cited.

## 2. Gamma from an excitatory-inhibitory loop (PING)

**What is known [V].**
- Whittington et al. 2000: oscillations of 12 to 80 Hz are tied to the behaviour of inhibitory interneurons; the review covers laboratory models, network simulations and mathematical analysis.
- Traub et al. 1996: a model of 1024 CA3 pyramidal cells and 256 interneurons; the gamma frequency depended on the GABA-A conductance and decay time of the interneuron-to-interneuron connections and on the drive to the interneurons; the pyramidal cells get rhythmic synchronised IPSPs.
- Börgers and Kopell 2003: networks of E and I cells synchronise even with sparse random connectivity if the number of inputs per cell is large enough; strengthening E to I helps, strengthening I to E does not, and faster inhibitory decay gives tighter synchrony.
- Brunel and Wang 2003: coherent fast oscillations with irregular sparse spiking of single cells; the frequency depends on synaptic delay and rise time and on the E-I balance; a network with both cell types uses the slower E-I feedback loop, in the gamma range, when excitation is faster than inhibition or the E/I ratio is higher.
- Buzsáki and Wang 2012: gamma rhythm is tied to perisomatic inhibition, gamma concurs with irregular firing of single cells, the frequency depends on the mechanism, and power should be told apart from true oscillation.

**Cells.** Pyramidal cells (E) and fast interneurons (I).

**Wiring.** E excites I, I inhibits E, I inhibits I. The drive is constant: a Poisson train with a fixed rate to every cell. The rhythm must come from the loop.

**Scorable behaviour.**
- A population rhythm in 30 to 80 Hz under constant drive: a clear peak of the E population rate spectrum (`welch_spectrum`, `peak_frequency`).
- Sparse firing: a mean pyramidal rate well below the rhythm frequency.
- Irregular firing: the coefficient of variation of the inter-spike interval of single cells.
- Pyramidal spikes at the peak of the rhythm, interneuron spikes just after (`spike_phase_histogram`).

**Minimum circuit.** The one in the feasibility run below: 800 E, 200 I, E to I, I to E, I to I, constant Poisson drive.

**NEST can.** `iaf_cond_exp` with `tau_syn_ex` 2 ms and `tau_syn_in` 8 ms, `fixed_indegree` connections, delays of 1 ms. All of it works in the engine as it is.

**NEST cannot, or not here.** No dendrites, so no perisomatic versus dendritic inhibition. No gap junctions between interneurons in the circuit used (the engine has `gap_junction` but it was not used). Single-cell parameters are those of a point neuron.

**Lesions.** Cut E to I, or cut I to E: the rhythm goes and the pyramidal cells fire fast and tonically (see the numbers). The level `dx_p_gamma` uses one of these.

**Contested [V].** Ray and Maunsell 2015 point to low and inconsistent gamma power, dependence on stimulus features, conduction delays and contamination by spike-related activity that makes the phase hard to estimate; gamma may be a useful sign of E-I interaction but whether it gives a mechanism for information processing is "an open question". Whittington 2000 and Buzsáki and Wang 2012 do not settle what gamma is for either. `p_gamma` scores only that the loop makes the rhythm.

**A caveat that comes from the same point.** In the feasibility run the LFP proxy is built from the pyramidal spikes, so the phase locking of those same spikes to it (0.91) is partly built in. The locking of the interneuron spikes to it (0.98) is not self-made. The notebook and the instrument must say this; the level should score the spectrum and the sparse irregular firing, not the pyramidal phase locking.

## 3. Synchrony as a signal: coincidence detection

**What is known [V].** König, Engel and Singer 1996: a neuron acts as a temporal integrator if its integration interval is as long as the mean inter-spike interval or longer, and as a coincidence detector if the interval is short, relaying preferentially synchronised input; they argue coincidence detection may be the prevalent mode of cortical neurons. Kuhn, Aertsen and Rotter 2003 built two statistical models of spiking populations with the same rates and the same pairwise correlations but different higher-order structure: one with clusters of spikes synchronised over the whole population, one where the size of the clusters is on average proportional to the pairwise correlation. The output rate of a rate neuron and of a conductance-based integrate-and-fire neuron depended on that structure, not only on rate and correlation.

**What `sync_poisson` is.** The second of those ensembles: a multiple interaction process. A mother Poisson process at `base_hz / s`, each event copied into each train with probability `s`. The abstract confirms the cluster-size property; it does not give the construction, which is the usual definition of the process (not checked in the full text). The test `test_population_inputs` measures what matters for the level: the rate per train stays at `base_hz` and the pairwise count correlation is `s` (for example 0.30 gives 0.26 to 0.34 in the test).

**Cells.** N input trains (parrot relays), one downstream cell.

**Scorable behaviour.** The downstream cell answers synchronous input more than asynchronous input at the same mean input rate.

**Minimum circuit.** One `iaf_psc_exp` cell with a short membrane time constant and a threshold above what the mean input alone reaches.

**NEST can.** Everything here. `iaf_psc_exp`, `iaf_cond_exp` and the parrot relay are in the engine.

**NEST cannot.** The input is a statistical model, not recorded cortex. Real inputs have more structure than a pairwise-and-cluster model.

**Lesions.** Raise the threshold or the membrane time constant until the cell is silent for both; or raise the drive until the cell fires for both.

## 4. Communication through coherence (and its critics)

**What is known [V].** Fries 2005: neuronal groups that oscillate have rhythmic excitability fluctuations that make temporal windows for communication; only coherently oscillating groups interact effectively. Fries 2015: gamma-band synchronisation modulates excitation fast enough to escape the following inhibition and so activates postsynaptic neurons effectively; an attended stimulus shows stronger and higher-frequency gamma synchronisation and selectively entrains the postsynaptic cells, shutting out competing inputs. Ray and Maunsell 2015 (above) are the critics.

**Cells.** Two senders with rhythmic output, one receiver with rhythmic inhibition.

**Wiring and scorable behaviour (design).** The level supplies the reference rhythm as a `sinusoidal_poisson` drive on the receiver's inhibitory cells. The player sets the senders' phases and the receiver's wiring. The check swaps the sender phases at equal rates, so a rate-based or one-sided wiring fails.

**NEST can.** `sinusoidal_poisson` already exists (`set_input_param` sets the phase between steps).

**[run in P4, section 10].** Whether a phase swap changes the receiver's response in a spiking model was the P4 question, and it does (section 10): the level is built.

**What the level may say.** It shows what is possible in a model. It does not say what the brain does.

## 5. What the engine now offers

| Need | In the engine | Test |
|---|---|---|
| Evidence | input `evidence_poisson`: stream A at `base (1 + c)`, stream B at `base (1 - c)`, `c` signed, set between trials | `test_population_inputs` |
| Synchrony | input `sync_poisson`: mean rate fixed, pairwise synchrony `s` set between steps, optional jitter | `test_population_inputs` |
| Rhythm | existing `sinusoidal_poisson` (no new input) | `test_spike_inputs` |
| LFP | output `lfp_proxy`: 1 ms bins, band-pass (default 30 to 80 Hz, settable), causal phase | `test_lfp_proxy` |
| Analysis | `spike/populations.h`: rate bins, Welch spectrum, zero-phase band-pass and phase, phase histogram and locking value, shuffle-corrected correlogram, ramp slope, commit time | `analysis_populations_test` |

Limits to know about:
- The mean rate of a run of `sync_poisson` scatters by about `sqrt(base_hz / (s T))` (Poisson in the mother events): 5.5 % over 5 s at `s = 0.3`, 100 trains, 20 Hz. A check must not judge the rate of one short strongly synchronous run to a tight tolerance.
- When a stream rate changes between steps, spikes that were already in flight (one input delay, 0.1 ms) still arrive: a stream set to 0 is silent from the second millisecond.
- `lfp_proxy` is causal. Its band signal lags the rate by a few milliseconds. It is the right thing to draw and to read at run time; use `analytic_phase` for a zero-lag analysis.
- Welch bins are `fs / segment` wide: 1.95 Hz at 512 samples of 1 ms. A peak is read to that grid.

## 6. Feasibility runs in NEST [run]

Source: `engine/tests/test_populations_feasibility.cpp` (about 47 s wall time on a shared machine, one thread).

### 6.1 PING network

Cells `iaf_cond_exp`: `C_m` 250 pF, `g_L` 25 nS (membrane time constant 10 ms), `E_L` -70, `V_th` -50, `V_reset` -60 mV, `t_ref` 2 ms, `E_ex` 0, `E_in` -80 mV, `tau_syn_ex` 2 ms, `tau_syn_in` 8 ms. 800 E and 200 I. Connections `fixed_indegree`, delay 1 ms, conductance weights in nS: E to I indegree 160 weight 6; I to E indegree 40 weight -8; I to I indegree 40 weight -5; no E to E. Drive: each cell gets its own Poisson train at 1500 Hz, constant, with weight 6 nS onto E and 3 nS onto I. 4.5 s run, first 0.5 s dropped. The output is `lfp_proxy` of E.

| seed | E rate | I rate | spectrum peak | peak / median power | CV of ISI | silent E cells | spike-phase locking E (mean phase) | I (mean phase) |
|---|---|---|---|---|---|---|---|---|
| 7 | 4.66 Hz | 30.9 Hz | 43.0 Hz | 99 | 0.87 | 0 | 0.91 (0.02 rad) | 0.98 (0.48 rad) |
| 11 | 4.64 | 31.0 | 43.0 | 110 | 0.88 | 0 | 0.91 (0.02) | 0.97 (0.49) |
| 12 | 4.67 | 31.4 | 43.0 | 142 | 0.87 | 0 | 0.91 (0.02) | 0.97 (0.48) |
| 13 | 4.68 | 31.7 | 43.0 | 151 | 0.87 | 0 | 0.91 (0.02) | 0.97 (0.48) |
| 14 | 4.60 | 31.0 | 43.0 | 131 | 0.88 | 0 | 0.91 (0.02) | 0.98 (0.49) |

Reading it:
- **Sparse and irregular firing is reached.** A pyramidal cell fires about 4.7 times a second, the rhythm is 43 Hz (9 times faster than a cell fires), the CV is 0.87 and no cell is silent. The fallback in the design (drop the sparse criterion to a hint) is not needed with these cells.
- **It is a loop rhythm.** Interneurons fire after the pyramidal cells (0.48 rad is about 1.8 ms at 43 Hz). Cutting E to I: E rate 83.4 Hz, I 4.3 Hz, peak/median power 2.3 (no rhythm). Cutting I to E: E 145.3 Hz, I 289.7 Hz, peak/median 3.5. Both are fast tonic firing.
- **The rhythm sits in a window of drive.** Interneuron drive 3 nS gives 43 Hz, 2 nS gives 39 Hz at peak/median 302, 4 nS gives 51 Hz at 16. The E drive was the knob for sparseness (see the failures). These came from the exploration runs that led to the table (same cells and wiring, `T` 4.5 s, seed 7); only the table above is in the committed test.
- **Run cost.** 6 s of wall time for 4.5 s of model time with 1000 cells on one thread. A level check has to be shorter: fewer cells or about 2 s of model time. This is for P3 to settle against the time budget.
- **Phase locking of the pyramidal spikes is partly built in** (section 2): the proxy is made from them.

### 6.2 Coincidence detector

100 parrot relays carry the trains of a `sync_poisson` input at 20 Hz each. All 100 connect to one `iaf_psc_exp` cell: `C_m` 250 pF, `E_L` = `V_reset` -70 mV, `V_th` -55 mV (15 mV above rest), `t_ref` 2 ms, `tau_syn_ex` 2 ms, delay 1 ms. The weight is set from the membrane time constant so that the mean input alone depolarises the cell by a chosen amount. 10 s per run, mean of three seeds. The measured input rate was 20.0 Hz per train for the asynchronous, the synchronous and the jittered input (mean of three seeds).

| cell | async (s = 0) | s = 0.1 | s = 0.1 with 2 ms jitter |
|---|---|---|---|
| `tau_m` 10 ms, mean depolarisation 8 mV | 0.00 Hz | 6.03 Hz | 5.33 Hz |
| `tau_m` 5 ms, 8 mV | 0.03 | 16.70 | |
| `tau_m` 20 ms, 8 mV | 0.00 | 1.13 | |
| `tau_m` 50 ms, 8 mV | 0.00 | 0.00 | |
| `tau_m` 100 ms, 8 mV | 0.00 | 0.00 | |
| `tau_m` 10 ms, 14 mV (mean drive near threshold) | 20.1 | 32.7 | |

Reading it:
- **A coincidence detector exists and is easy to build:** silent on asynchronous input, 6 Hz on synchronous input at the same mean rate. The response falls as the membrane time constant grows (16.7, 6.0, 1.1, 0 Hz for 5, 10, 20, 50 ms).
- **The design's expectation about the "high-gain integrator" did not hold in this form.** The design says such a cell keeps its response ratio near one. In these runs a slow cell with a modest mean drive is silent for both inputs, so the ratio is 0/0, not near one. A ratio near one (1.6 here) appears only for a cell that fires on the mean drive alone (14 mV of 15). So a response ratio cannot be the criterion on its own: with async 0.00 Hz it is infinite. **Recommendation for P3:** score the synchronous response above a floor (for example at least 3 Hz) and the asynchronous response below a ceiling (for example under 0.5 Hz) at matched input rate, and keep the ratio as a hint only. The two cheap circuits that must fail are then a slow cell (silent for both) and a mean-driven cell (fires for both).
- **The jitter has a weak effect at 2 ms** (6.03 to 5.33 Hz). A larger jitter (10 ms or more) is needed to show that the answer needs the spikes to be close in time; the level should try it before it claims this.

**The shipped level `p_coincide` [run].** The table above is for 100 relays, s = 0.1 and a jitter of 2 ms. The level has 40 relays, s = 0.2 and a jitter that is a normal deviate with an SD of 20 ms, drawn on its own for each copy of a shared spike; the detectors are `iaf_psc_exp` with `tau_m` 5 ms, 32 relays each at 185 pA; two epochs of each kind, 1.4 s analysed per epoch (8.4 s in all). Rates of the answering cell by kind, standard mode, seeds 1, 2, 3 and 101 (`spike-run --task p_coincide --seeds 1,2,3,101`):

| kind | seed 1 | seed 2 | seed 3 | seed 101 |
|---|---|---|---|---|
| synchronous | 6.43 Hz | 9.50 | 6.82 | 8.86 |
| jittered (SD 20 ms) | 0.46 | 0.14 | 0.46 | 0.68 |
| independent | 0.00 | 0.11 | 0.04 | 0.00 |

So the moved input gives under 1 Hz, and the jitter at 20 ms does what 2 ms did not: it takes the answer away.

### 6.3 Decision network (P2) [run]

Source: `engine/tests/test_decision_feasibility.cpp` (about 5.5 s wall time for 60 trials and 45 s of model time, one thread; the same file with `key=value` arguments is the exploration tool). The levels `p_accumulate` and `p_decide` (`engine/src/tasks/`) run this network.

Cells `iaf_cond_exp` as in 6.1 (`C_m` 250 pF, `g_L` 25 nS, membrane time constant 10 ms, `E_ex` 0, `E_in` -80 mV), `tau_syn_ex` 40 ms in the two decision pools (the slow part: it stands for NMDA recurrence) and 5 ms in the interneurons. Pools A and B of 40 cells each and an interneuron pool I of 20. `pairwise_bernoulli` in the test (the reference circuit file uses `fixed_indegree` with the same mean in-degree), delay 1 ms: A to A and B to B at p 0.5 and 0.3 nS; A to I and B to I at p 0.5 and 1.5 nS; I to A and I to B at p 0.5 and -4 nS. No connection between A and B. `evidence_poisson` at base 40 Hz, one train per cell, weight 3 nS: stream A to pool A, stream B to pool B. A trial is a reset (every cell held at -800 pA for 80 ms, evidence off), a silent gap of 70 ms, then 600 ms of evidence. A pool commits when its rate is at least 20 Hz per cell for 60 ms (20 ms bins) while the other pool is under half of it. Twelve trials per coherence, the stronger stream alternating.

| coherence | trials | commit | right (of committed) | reaction time |
|---|---|---|---|---|
| 0 | 12 | 0.83 | share of A choices 0.80 | 356 ms |
| 0.04 | 12 | 1.00 | 0.92 | 328 ms |
| 0.12 | 12 | 1.00 | 1.00 | 182 ms |
| 0.30 | 12 | 1.00 | 1.00 | 133 ms |
| 0.70 | 12 | 1.00 | 1.00 | 65 ms |

Reading it:
- **The psychometric and the reaction-time shape both come out.** Accuracy rises from 0.92 at coherence 0.04 to 1.00 from 0.12 (this table is the exploration circuit; the level's reference circuit, measured later over 36 seeds, is right on about 7 in 10 of the 0.04 trials, a non-committing trial counted as wrong, and on all but about 1 in 25 runs of the 0.12 trials); the time to commit falls from 356 ms (no evidence) and 328 ms (0.04) to 65 ms at 0.70. The pool that gets the stronger stream climbs to about 85 to 95 Hz per cell and the other is held near 0.
- **At coherence 0 the pools still commit** in most trials, by noise, and the choice is not biased in this circuit (symmetric wiring). In the level the scoring is a two-sided exact binomial test at probability 1/2 on the committed zero-coherence trials: 24 trials in the full episode and 10 in the quick one. A bias that the test catches is strong: with 24 trials about 20 of 24 choices (83 percent) are needed at p below 0.005, so a mild bias (pool A excites itself 1.15 times harder, or is inhibited 0.8 times as much) is not detected and passes the level; at 1.3 times the bias also breaks accuracy at high coherence (measured, `engine/tests/cheap_rows_p.inc`).
- **Cost.** Wall time is about 0.12 s of wall time per second of model time for 100 cells on one thread. One quick check of `p_decide` is 28 trials (10 at 0, 4 at 0.04, 8 at 0.12, 3 each at 0.3 and 0.7; 21 s of model time, about 2.7 s of wall time); the full episode is 48 trials, 36 s of model time and about 5 s. `p_accumulate` is three trials (2.3 s of model time, about 0.25 s of wall time).
- **Reset and gap.** With these cells the reset and the 70 ms gap leave no spike in the last 30 ms before the evidence (`tasks_populations_test` counts them on the quick episode: 0). With `tau_syn_ex` 100 ms and the same reset the pools restarted high (above 100 Hz in the first bin) in the exploration runs, so the reset length in the level is tied to a slow synapse of about 40 ms.
- **A ramp for `p_accumulate`.** Two pools of 40 cells with self-excitation at 0.1 nS (p 0.5), no inhibition and no interneurons, and the same input weight, give a pool that climbs from 0 to about 200 Hz per cell over the 600 ms when its stream is the stronger (coherence 0.6) and stays under 10 Hz when it is the weaker; at coherence 0.2 it reaches about 10 Hz. At 0.2 nS the pools ignite on their own. Pools of 20 cells ramped erratically (two of the first three seeds failed the ramp criterion, one with a late rate below the early rate), so the references use 40.
- **Honest references.** Both levels' reference circuits pass seeds 1 to 5 and 101 to 105 in all three modes (60 runs, `tasks_populations_test`).

## 7. What failed on the way

- First PING try (drive weight 1 nS at 1500 Hz): mean drive too small, no cell fired.
- Drive 2.5 to 3.5 nS with E to I weight 3 and I to E weight 10: pyramidal rates 0.5 to 0.7 Hz, 200 to 280 of 800 cells silent, peak/median power 2 to 3: too sparse, no clear rhythm.
- Drive 4 to 5 nS with stronger inhibition: a rhythm (45 to 62 Hz, peak/median 5 to 12) at 1.0 to 1.4 Hz pyramidal rate, 60 to 115 silent cells.
- Pyramidal drive 5 to 7 nS with E to I 6 and I to E 8 to 10 reached the table above (rates 3.1 to 5.3 Hz, peak/median 37 to 201, no silent cell).
- With no I to I connection (weight 0): interneurons at 28 Hz, pyramidal rate 0.02 Hz, 728 of 800 cells silent, no rhythm. So I to I is part of the balance here, not a spare part.
- One test bug, not a model failure: a stream silenced between steps still delivered two spikes at the start of the next step (spikes in flight); the test now checks after the first millisecond.

## 8. Open points for P2 to P4

- `p_gate`: done in P4 (section 10).
- `p_coincide`: the criterion (section 6.2), the jitter needed, and the cheap rows.
- `p_gamma`: the check time (section 6.1), and which readout is scored (spectrum and sparse irregular firing, not the pyramidal phase locking).
- `p_decide`: done in P2 (6.3). Left over: a mild one-sided bias (about 1.15 times, even 70/30) is not detected with this many trials; only about 4 in 5 is. Science review (P3 follow-up): the "sense" criterion scores 0.12 alone because the reference is right on about 7 in 10 of the 0.04 trials and telling that from chance would need about 46 trials at 0.04; RT is the mean over committed trials (conditional on commitment); the zero and 0.04 trials are pooled for the bias test.
- The Python package does not build any of these kinds (as the design says).

## 9. Not cited

- The urgency account of decisions: named in the notebooks without a citation, no source checked here. (Drift-diffusion is cited through Roitman and Shadlen 2002 and Gold and Shadlen 2007, section 1.)
- NMDA voltage dependence in `ht_neuron` and the multisynapse model: stated from the NEST model list, not from a paper.
- The construction of the multiple interaction process (mother process with a copy probability): the usual definition, not read in the full text of Kuhn et al. 2003.

## 10. Phase gating (P4) [run]

Source: `engine/tests/test_gate_feasibility.cpp` (key=value arguments for exploration; with its defaults it runs as the CTest `test_gate_feasibility`, like `test_decision_feasibility`) and the level itself (`engine/src/tasks/p_gate.cpp`, reference `circuits/p_gate.json`).

**Network.** Two senders and a reference, all `sinusoidal_poisson` at 40 Hz. Each sender feeds 100 `parrot_neuron` relays (2 Hz mean rate, depth 100). The receiver is 100 `iaf_cond_exp` cells (g_L 50 nS): each hears 50 relays of each sender at 2.4 nS. 20 inhibitory `iaf_cond_exp` cells are driven by the reference (300 Hz mean, depth 300, weight 12 nS) and inhibit the receiver (20 inputs per cell, -60 nS, tau_syn_in 3 ms). Epochs of 2.5 s, 300 ms dropped, six of them: a phase setting (the player's or the two exchanged) and a message (none, a, b; the sender's rate and depth times 1.3).

**Probe design.** The gain of a sender is the receiver's rate with its message minus the rate without a message, in the same phase setting. A circuit passes when the heard sender's gain is at least 5 Hz (standard mode) and the other's at most 0.35 of it, in both settings and with the roles exchanged. Deviation from the design text: the message makes the two senders' rates unequal in the message epochs (the baselines are equal). The baseline of the same setting is what keeps the comparison honest.

**Results (10 seeds, standard).** With the senders half a cycle apart: phases 90/270 give a worst ratio of the unheard to the heard gain of 0.15 (smallest heard gain 14.5 Hz), 135/315 gives 0.13 (10.1 Hz), 45/225 gives 0.35, and 0/180 and 180/0 select poorly. The same phase for both gives 1.33, and no inhibition gives 1.17. Inhibition with tau_syn_in 60 ms gives no selection; weaker inhibition (w 10 nS) gives 0.42, stronger (200 nS) 0.05 with a heard gain of 6.7 Hz; a slower receiver membrane (g_L 25 nS) still selects at about 0.40. The level run on seeds 1-5 gives ratios of 0.0009 to 0.13 and heard gains of 13.8 to 17.9 Hz in about 2.8 s a run; the held-out check (`tasks_heldout_test p_gate`, 35 seeds, three modes, quick and full) passes 35 of 35 in all six combinations.

**Cheap circuits.** 27 rows fail, with their verdicts (`engine/tests/cheap_rows_p.inc`). Two candidates were dropped because they pass honestly: inhibition at 0.15 of the reference (passes on 3 of 7 seeds) and a tonic current of 300 pA on the receiver (passes on all 7). Both still select by phase.

**Wording.** The level says it shows what a circuit can do with a clock, and the notebook names the critics (Ray and Maunsell 2015).

## Sources

| Short | Reference | PMID | DOI |
|---|---|---|---|
| Roitman and Shadlen 2002 | J Neurosci 22:9475-9489 | 12417672 | 10.1523/JNEUROSCI.22-21-09475.2002 |
| Wang 2002 | Neuron 36:955-968 | 12467598 | 10.1016/s0896-6273(02)01092-9 |
| Gold and Shadlen 2007 | Annu Rev Neurosci 30:535-574 | 17600525 | 10.1146/annurev.neuro.29.051605.113038 |
| Whittington et al. 2000 | Int J Psychophysiol 38:315-336 | 11102670 | 10.1016/s0167-8760(00)00173-2 |
| Traub et al. 1996 | J Physiol 493:471-484 | 8782110 | 10.1113/jphysiol.1996.sp021397 |
| Börgers and Kopell 2003 | Neural Comput 15:509-538 | 12620157 | 10.1162/089976603321192059 |
| Brunel and Wang 2003 | J Neurophysiol 90:415-430 | 12611969 | 10.1152/jn.01095.2002 |
| Buzsáki and Wang 2012 | Annu Rev Neurosci 35:203-225 | 22443509 | 10.1146/annurev-neuro-062111-150444 |
| König, Engel and Singer 1996 | Trends Neurosci 19:130-137 | 8658595 | 10.1016/s0166-2236(96)80019-1 |
| Kuhn, Aertsen and Rotter 2003 | Neural Comput 15:67-101 | 12590820 | 10.1162/089976603321043702 |
| Fries 2005 | Trends Cogn Sci 9:474-480 | 16150631 | 10.1016/j.tics.2005.08.011 |
| Fries 2015 | Neuron 88:220-235 | 26447583 | 10.1016/j.neuron.2015.09.034 |
| Ray and Maunsell 2015 | Trends Cogn Sci 19:78-85 | 25555444 | 10.1016/j.tics.2014.12.002 |
