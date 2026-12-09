# Populations: decision and synchrony (design)

Status: draft for approval, 2026-12-09. Branch `populations`, worktree `spikes-pop`, off master 332560d.

## Intent and why

SPIKE teaches single cells, small circuits and, in the Theory wing, rate models and attractor memory. It has nothing on what populations do together in higher cognition: how a population commits to a choice from noisy evidence, and how synchrony (rhythm, coincidence, phase) carries and gates information. The owner wants these as playable levels, in the game's existing format, with the same honesty contract.

This is wing-level work, but it ships as **one new chapter, "Populations"**, in the Theory wing. The **Memory wing** (`docs/ROADMAP-MEMORY.md`: place fields, theta, ripple and replay, working memory) follows as a second project, with its own design, and reuses the readouts built here. Memory is **not** part of this document.

## Goals

1. Six levels (4 micro-puzzles, 2 tasks) and two diagnosis cases in a chapter `populations`, each teaching one idea and scoring the mechanism through the circuit's structure.
2. Four new instruments in the lab: population raster sorted by pool, LFP proxy with spectrum, spike-phase histogram with phase locking, cross-correlogram.
3. Engine additions, add-only: an evidence input, a synchrony-controlled input, the `lfp_proxy` output (shared with Memory), and analysis for spectrum, phase locking and correlograms.
4. Everything the 0.4 honesty contract asks: cheap-circuit tables that must fail, lesions that must break each level, references passing seeds 101 to 105 in all three modes, quick implies full, citations verified by `tools/citations/check.py`, verdicts and hint tiers 1 to 3 without numbers.
5. Docs: What-is-real, notebook entries, glossary cards, wiki page, catalogue, CHANGELOG, interaction graph (`godot/tests/interaction_graph.json`, `docs/INTERACTION-GRAPH.md`) in the same commit as any new control.

## Non-goals

- No new body or world (the chapter runs on the existing scripted-world scaffolding, `engine/src/tasks/bestiary_a.h`).
- No hippocampus, place cells, replay or working memory (Memory wing).
- No change to any existing level, check or tolerance. No check is weakened.
- The Python package is not extended; the new kinds are engine-only, as the Theory kinds were.
- No claim that gamma "does" anything, or that the brain decides by one mechanism (see Contested science).

## Anti-goals (failure even if it technically passes)

- A level that a feed-forward relay or a clocked input passes.
- Numbers in verdicts or early hints, or a verdict that gives the answer.
- A decision level the player can pass by wiring a hard threshold on the input difference instead of integrating over time.
- A synchrony level the player passes by raising the rate.

## Chapter

| Level | Kind | Idea | Scored behaviour | Mechanism checked in the structure |
|---|---|---|---|---|
| `p_accumulate` | micro | integration of noisy evidence by recurrent excitation | an evidence-selective pool ramps over hundreds of ms in proportion to the input difference and crosses a bound; a relay does not | the pool has self-excitation or a recurrent loop; the effective integration time is much longer than the membrane time constant |
| `p_decide` | task | competition between two integrating pools | choice accuracy rises with coherence and the time to commit lengthens as coherence falls; at zero coherence there is no strong favourite (the check rejects a strong bias only) | each pool self-excites, the pools inhibit each other through an interneuron pool, no direct input-difference comparator |
| `p_gamma` | micro | E-I loop rhythm (pyramidal-interneuron gamma) | a population rhythm in the gamma band under constant drive, with pyramidal cells firing sparsely and irregularly | an excitatory to inhibitory to excitatory loop exists; the drive is constant, so the rhythm is made by the loop, not imposed |
| `p_coincide` | micro | synchrony as a signal | a downstream cell responds more to synchronous than to asynchronous input at the same mean input rate | short effective integration, threshold above the mean-rate drive; a high-gain integrator fails |
| `p_gate` | task | selection of one of two equal-rate inputs by rhythm phase | the receiver follows the sender whose rhythm is phase-aligned with the receiver's own inhibitory cycle, and switches when the phases are swapped, at equal rates | receiver has a rhythmic inhibition; selection survives equal rates (rate cannot explain it) |
| `dx_p_decide` | case | lesion: self-excitation weakened in the pools | symptoms: no commitment, chance accuracy at low coherence, short and flat reaction time; player names the broken connection | diagnosis scoring as in the other `dx_` cases |
| `dx_p_gamma` | case | lesion: inhibitory feedback cut or weakened | symptoms: rhythm lost, rates high and tonic; player names the broken connection | as above |

Order and gating: the chapter opens like the other Theory chapters (after the Invertebrates spine). Levels inside it open in order. Needs-chips link to the oscillation and recurrent-inhibition levels that teach prerequisites.

## Instruments

| Instrument | Shows | First level |
|---|---|---|
| Pool raster and ramp view | spikes grouped by pool, smoothed pool rates against a bound, a psychometric and a reaction-time plot across trials | `p_accumulate` |
| LFP proxy and spectrum | band-passed population rate with phase, and a spectrum | `p_gamma` |
| Phase histogram | spike phase against the rhythm for chosen cells, with the phase-locking value | `p_gamma`, `p_gate` |
| Cross-correlogram | spike-time correlation of two cells or pools, with a shuffle-corrected baseline | `p_coincide` |

## Engine work (add-only, `engine.h`, `docs/CIRCUIT-FORMAT.md`)

| Need | Plan |
|---|---|
| Evidence | input kind `evidence_poisson`: two Poisson streams to two target pools at `base (1 + c)` and `base (1 - c)` with a per-trial sign and coherence `c`, seeded; the analogue of random-dot coherence |
| Controlled synchrony | input kind `sync_poisson`: N trains with the same mean rate and a set pairwise synchrony, made by injecting shared events into otherwise independent trains (a multiple-interaction process); the mean rate is held constant while synchrony varies |
| Rhythm | no new input: `sinusoidal_poisson` already has rate, depth, frequency and phase, and `set_input_param` changes the phase at run time (`docs/CIRCUIT-FORMAT.md`, Spike-train inputs) |
| LFP proxy | output kind `lfp_proxy`: band-passed population rate of a named population, with instantaneous phase (shared with the Memory wing) |
| Analysis | `analysis/`: Welch spectrum of a population rate, spike-phase histogram and phase-locking value, shuffle-corrected cross-correlogram, pool ramp slope and commit time; all deterministic and tested against synthetic signals with a known answer |
| Tasks | `engine/src/tasks/p_*.cpp` on the Bestiary scaffolding: schedule of input levels, measurement windows, structural mechanism check, judge; cheap rows in `engine/tests/cheap_rows_p.inc` |

## Constraints

- Deterministic: same circuit and seed give the same result; the Godot side only draws.
- Check stays inside the time budget the other tasks keep; decision levels run a fixed number of short trials per coherence, not long runs.
- C++ engine with the NEST kernel linked statically. Builds run with CPU at or below 50 %.
- Do not touch the main `spikes` tree: it holds another session's uncommitted Android work. All work is in `spikes-pop` on branch `populations`.
- Commit as `locally-finite`; nothing private in the repo; no attribution of the owner's handle; no release until the owner plays it.
- The SPIKE parity work (hand play, first-timer, pad pass) is not blocked or displaced by this.

## Contested science, and how the levels handle it

| Topic | Live accounts | The level |
|---|---|---|
| How decisions are made | drift-diffusion (a single accumulator), competing attractor pools, urgency signals | `p_decide` scores the phenomenon (psychometric and reaction-time shape) and accepts any honest circuit that produces it; the notebook names the accounts |
| What gamma is for | binding, gating, a by-product of E-I balance | `p_gamma` scores that the loop makes the rhythm; it never says what the rhythm is for |
| Communication through coherence | rhythm phase gates which input is heard; critics find the evidence weak | `p_gate` scores the phenomenon in a model; the notebook names the critics and says the level shows what is possible, not what the brain does |

## Approaches considered

1. **One chapter now, Memory after (chosen by the owner, 2026-12-09).** Smaller, ships on the Theory wing, and builds the readouts Memory needs.
2. The full Memory wing first with synchrony inside it: larger (arena body, day and night phases, several releases) and delays the decision and synchrony content.
3. Two separate chapters for decision and synchrony: the same work with two releases; no benefit while the instruments are shared.

## Iterations

| # | Scope | Exit |
|---|---|---|
| P1 | Research note in `research/populations.md` (cells, wiring, scorable behaviour, minimum circuits, what NEST can and cannot express, lesions, sources with DOI or PMID); evidence, sync and rhythm inputs; `lfp_proxy`; analysis functions with synthetic-signal tests | tests green; sources verified |
| P2 | `p_accumulate`, `p_decide`, `dx_p_decide`; pool raster and ramp view | honesty contract met on three levels; psychometric plot in the lab |
| P3 | `p_gamma`, `p_coincide`; LFP and phase and correlogram views | contract met; cheap circuits fail on held-out seeds |
| P4 | `p_gate`, `dx_p_gamma`; notebook, glossary, What-is-real, wiki, catalogue, CHANGELOG, interaction graph; scripted-novice and held-out-seed runs | full CI green; chapter playable end to end |

Release number and timing are the owner's call. Proposed: 0.6.1 (a chapter, no new wing), with Memory as 0.7.

## Execution and cost

Sonnet or Haiku agents implement; the domain-engineer reviews the science of each level; Sonnet or Opus review code. Fable is not needed (looks follow the existing histology plate style; one art-director pass on the four new instruments at the end). At most two Godot-heavy jobs in parallel, one Godot per agent.

## What is left to the builder

Exact circuit parameters, trial counts, band edges, tolerances and the reference circuits (found by the honesty-contract process: references first, then cheap rows, then tolerances); the layout of the four instruments inside the existing lab; wording of verdicts, hints, notebook and glossary text (short, plain, sentence case, no brands).

## Decisions from the builder check (all my calls)

| Question | Decision |
|---|---|
| Is a new rhythm input needed? | No. `sinusoidal_poisson` covers it; `rhythm_poisson` is dropped. `p_gate` is smaller than first written. |
| Where does the receiver's cycle in `p_gate` come from? | A fixed reference rhythm the level supplies (a `sinusoidal_poisson` drive on the receiver's inhibitory cells). The player sets each sender's phase and the receiver's wiring. It is not trivial: the check swaps the sender phases and holds the rates equal, so a rate-based or one-sided wiring fails. A circuit-made receiver rhythm is left for a later level. |
| What is a "comparator" in `p_decide`? | A pool that receives excitation from one evidence stream and inhibition from the other directly. Each pool may receive only its own stream (excitatory); competition must go through the interneuron pool. The structural check reads this from `Engine::structure()` projections and signs. |
| Trials and state between them | Each trial starts after a silent gap plus a brief inhibitory reset, with an independent seed; pools carry no state across trials. Trial counts are set in P1 so the coin-flip check has enough power (a binomial bias test, not a fixed tolerance). A larger number of short trials at fewer coherences beats a few long ones. |
| Relation to `rates` chapter | `p_decide` is the spiking counterpart of `r_choose` and `p_gamma` of `r_oscillate`. They need those two levels (Needs-chips) and may reuse their reference ideas, not their scoring. |
| Gamma numbers and feasibility | Band 30 to 80 Hz, sparse means mean pyramidal rate well below the population rhythm frequency (about 1 to 10 Hz); both are set in the P1 research note after a feasibility run in NEST. If irregular sparse firing cannot be reached with the available cells, the level drops the sparse criterion to a hint and says so in What-is-real. |
| `p_coincide` rate matching and "high gain" | The generator matches mean rates within a small tolerance across seeds; the tolerance and the gain bound are set in P1 and tested. A high-gain integrator is any cell whose response ratio (synchronous to asynchronous) stays near one for the tested range of effective membrane time. |
| Diagnosis cases | Follow the existing `dx_` pattern; the reaction-time symptom is read from the pool commit time the engine already measures for `p_decide`. |

## Open points marked as my calls

- Chapter lives in the Theory wing and opens with it (the alternative, a fifth wing, is more than six levels need).
- `p_gate` is the riskiest level (contested science, the largest engine need). If it does not pass the honesty contract it is dropped and the chapter ships with five levels.
- Release number 0.6.1.

## Status

- P1: done (research note, inputs, `lfp_proxy`, analysis).
- P2: engine side done: `p_accumulate`, `p_decide`, `dx_p_decide` (honesty contract met on the two levels; the case follows the dx pattern); decision-network feasibility in `research/populations.md` section 6.3. The pool raster and ramp view and the game side are in the same iteration (see the Godot commits on this branch).
- P3: done: `p_gamma`, `p_coincide` and the case `dx_p_gamma` (the case was moved forward from P4), with the three instruments (LFP proxy and spectrum, spike-phase histogram with the locking value, shuffle-corrected cross-correlogram) and `pools` reading its trial layout from the task. `p_gate` is left for P4. Chosen sizes: `p_gamma` 500 cells (400 + 100), 3.5 s full and 2.5 s quick, Check about 1.8 s; `p_coincide` 50 cells (40 relays + 10 detectors), six epochs of 1.5 s, jitter 20 ms, synchrony 0.2, Check about 0.15 s. The coincidence level scores a floor on the synchronous response and a ceiling on the independent one at mean rates matched within 30 percent per run (the worst of ten seeds is 11 percent); the ratio is reported and not scored. Numbers: `docs/circuits/populations.md`.
- Known limit: a mild one-sided bias in `p_decide` (about 1.15 times, and even a 70/30 favourite) is not detected by the bias test with the 22 zero and 6 faint trials of the full episode, and the level passes it; a favourite that wins about 4 trials in 5 is rejected. The player text says "no strong favourite", not "coin flip".
