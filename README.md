# 🧠 SPIKE — wire neurons, run a body

**[Website](https://spike.blackmetal.tech/)** · **[Wiki](https://spike.blackmetal.tech/wiki/)** · **[Releases](https://github.com/blackmetaltech/spikes/releases)** · **[What is real](docs/WHAT-IS-REAL.md)** · **[Changelog](CHANGELOG.md)** · **[Issues](https://github.com/blackmetaltech/spikes/issues)**

**Build small spiking neural circuits and watch them run a body.** Wire sensory cells to interneurons to motor pools, and a leg kicks, a lamprey swims, a heart speeds up when you stand, a pupil narrows in the light, a worm backs away from a touch. Every neuron is a real [NEST](https://www.nest-simulator.org/) model, simulated live inside the game, in NEST's own names and units (mV, ms, pA, nS, Hz).

The front-end is a **Godot 4.7** game drawn as a 19th-century histology plate: India ink and Golgi stain on paper, sienna for excitation, Prussian blue for inhibition. Underneath it, the NEST kernel is linked statically into a C++ engine (no Python at runtime) that runs the circuit and a simplified body in a closed loop, 1 ms at a time.

> **Alpha (0.6.1).** Playable on Linux, macOS (Apple Silicon) and Windows. Rough in places: see the [changelog](CHANGELOG.md) for known gaps. Tell us what broke or confused you in [issues](https://github.com/blackmetaltech/spikes/issues).

![A lamprey swimming on a half-centre oscillator](docs/readme/lamprey.png)

## What you actually do

| | |
|---|---|
| **Build** | An empty bench with the level's sensor and motor cards. Add neurons from a parts bin of NEST and NESTML cells (integrate-and-fire, adaptive exponential, Izhikevich, Hodgkin-Huxley, an SA-node pacemaker, a brainstem burster, a gut pacemaker), drag connections, set weights. The editor has undo and redo, zoom and pan, multi-select, copy and paste, keyboard and gamepad building, three solution slots per level and an import from a level you have passed. |
| **Run** | A live spike raster, voltage traces, gauges and the body itself: a limb, a heart with blood pressure, lungs, an eye, a gut, a swimming lamprey, a crawling worm. |
| **Check** | Instant headless scoring over several seeds. The verdict says what your circuit did and which part of the mechanism is missing, never the answer. |
| **Learn** | One new idea per level, a three-tier hint ladder, a recipe you can buy with a star, a lab notebook of cited findings and a glossary of concepts. |
| **Diagnose** | A patient's circuit with a hidden lesion and a list of symptoms. Probe it with the scopes and the lesion lab, then name the broken connection. |
| **Dissect** | A lesion lab with multi-seed re-runs, motif census, burst and HRV analysis, phase-response curves and an energy bill. |

**The campaign.** 94 levels in four wings, each level one idea. The **body** wing has five chapters (Invertebrates, Spinal cord, Heart, Breathing, Autonomic) that climb from a single cell crossing threshold to a whole day of autonomic control: 20 micro-puzzles, 14 tasks, 2 bosses and 6 diagnosis cases. The **Bestiary** has a chapter per model organism, built around the circuit neuroscience knows best: the *C. elegans* touch switch (wired from the real connectome), the leech heartbeat, *Aplysia* habituation and sensitisation, the fly compass, the fly mushroom body and the crab pyloric rhythm (18 levels and 7 diagnosis cases). The **Theory** wing covers what a computational-neuroscience course teaches, in four chapters of three levels: the phase plane (class I and II, phasic firing, a one-neuron switch), rate models and mean field (a Wilson-Cowan oscillator, winner take all, a spiking network against its siegert prediction), Hopfield attractor memory (recall from a part, two patterns without blends, a pattern written by STDP) and tuning and decoding (a tuned cell, sharpening, the population vector), plus a fifth chapter, Populations, which adds five levels and two diagnosis cases (a decision between two pools, a rhythm made by a loop, a cell that hears spikes arriving together, and a receiver that hears one of two senders by the phase of their rhythm, a model of a disputed idea), plus a spike-triggered-average tab in the Analysis screen ([design](docs/DESIGN-THEORY.md)). The **Atlas** wing gives you measured wiring that you cannot edit and asks you to read it: the *C. elegans* touch circuit (find a route, test a motif against chance, bet on a lesion, diagnose a worm) and the fly compass ring (set the signs, bet on how many directions it holds, balance the inhibition, diagnose a ring that holds no bump), 8 levels in two chapters. The Bestiary, Theory and Atlas wings open once you have passed the Invertebrates spine; a few Bestiary chapters wait for a level you have not met yet, and every level card lists what it needs. **Plate 0**, an interactive tutorial, walks a new player through the first circuit.

**Three modes.** **Guided** (recipe in the brief, free hints, at most two stars), **Standard** (the recipe costs the third star) and **Researcher** (no recipe, no hints, a pass needs all five seeds under physiological noise, and earns a seal kept apart from the stars). One star is a pass, the second needs CHECK to pass all five worlds, the third is a per-level challenge shown on the level card. Modes change tolerance and noise, never the circuit.

**Honest by design.** Every level checks the mechanism it teaches through the circuit's structure, so a cheap trick that happens to hit the numbers fails. Verdicts and early hints carry no numbers. Each level has a table of cheap circuits that must fail, in the test suite. Citations are checked against PubMed with DOIs. A **What is real** page in [the docs](docs/WHAT-IS-REAL.md) says what is NEST, what was tuned and what is illustrative.

## Screenshots

| The campaign | A first level |
|---|---|
| ![campaign](docs/readme/campaign.png) | ![first level](docs/readme/lab-first.png) |
| **The hint ladder** | **The parts bin** |
| ![hints](docs/readme/hint.png) | ![parts](docs/readme/parts.png) |

## The bodies

| Heart and circulation | Stretch reflex |
|---|---|
| ![heart](docs/readme/heart.png) | ![limb](docs/readme/limb.png) |
| **Breathing** | **Pupil** |
| ![lungs](docs/readme/lungs.png) | ![eye](docs/readme/eye.png) |
| **Gut** | **The autonomic exam (boss)** |
| ![gut](docs/readme/gut.png) | ![boss](docs/readme/boss.png) |

## The Bestiary

| Leech heartbeat | *Aplysia*: the reflex that does not sensitise |
|---|---|
| ![leech](docs/readme/bestiary-leech.png) | ![aplysia](docs/readme/bestiary-aplysia.png) |
| **Diagnosis** | **Lesion lab** |
| ![dx](docs/readme/dx.png) | ![lesion](docs/readme/lesion.png) |

## Populations

The fifth Theory chapter. Five levels and two diagnosis cases on what many cells do together: two pools that decide, a loop that makes a rhythm, cells that hear spikes arriving together, and a receiver that hears one of two senders by phase.

![A rhythm from a loop: the raster, the gamma-band rate and its spectrum](docs/readme/populations.gif)

| The chapter map | Two pools, one decision |
|---|---|
| ![populations map](docs/readme/populations-map.png) | ![decision](docs/readme/populations-decide.png) |
| **A rhythm from a loop** | **Which sender is heard** |
| ![rhythm](docs/readme/populations-gamma.png) | ![gate](docs/readme/populations-gate.png) |

## A circuit is data

A circuit is one JSON file ([docs/CIRCUIT-FORMAT.md](docs/CIRCUIT-FORMAT.md)). The game, the C++ engine and the Python package read the same file, so a circuit built in the game runs unchanged in PyNEST, with identical spikes (a parity test checks it). The Python package does not yet read the Theory wing's rate inputs and populations.

```python
import spike                                  # python/
net = spike.build("my_circuit.json")          # the file you saved in the game
spikes = spike.run(net, 1000.0)
```

`spike-run --task reflex --circuit my_circuit.json --seeds 1,2,3` scores it headless, exactly as CHECK does. Details: [docs/BUILD.md](docs/BUILD.md#command-line).

## Download

Grab the zip for your system from [Releases](https://github.com/blackmetaltech/spikes/releases) and extract it anywhere.

- **Linux x86_64** (glibc 2.39 / Ubuntu 24.04 or newer): `spike-linux-x86_64.zip`, run `./Spike.x86_64`.
- **macOS, Apple Silicon**: `spike-macos-arm64.zip`. The app is not notarized, so macOS blocks the first launch: System Settings, Privacy & Security, Open Anyway; or `xattr -dr com.apple.quarantine Spike.app`.
- **Windows x86_64** (10 or newer): `spike-windows-x86_64.zip`, run `Spike.exe`. It is unsigned, so SmartScreen warns: More info, Run anyway.

Intel Macs are not built.

## Run from source

Needs a C++20 compiler, CMake 3.24+, static GSL, Python 3 and Godot 4.7.

```sh
scripts/build-all.sh --tests   # NEST (pinned), NESTML cells, engine, extension, spike-run, tests
godot --path godot
```

Or in Docker: `docker build -t spike-build . && docker run --rm -v "$PWD":/src spike-build scripts/build-all.sh --tests`. Everything else (packaging, tests, the command line, custom cells): [docs/BUILD.md](docs/BUILD.md).

## Architecture

```
NEST (pinned commit, static)    the simulator; NESTML cells compiled in
engine/   C++20 -> libspike     circuit JSON -> NEST, closed-loop step, structure queries,
                                tasks (one file per level), bodies, analysis, spike-run
gdext/    GDExtension           SpikeSim, SpikeTask
godot/    the game              code-built UI, levels in godot/circuits, parts in godot/catalog
python/   spike package         the same circuit JSON in PyNEST, plus analysis
```

Player guide: the [wiki](https://spike.blackmetal.tech/wiki/) (also in `site/wiki-src/`). Design and plans: [docs/PLAN.md](docs/PLAN.md), [docs/DESIGN-0.5.md](docs/DESIGN-0.5.md), the visual identity in [docs/IDENTITY.md](docs/IDENTITY.md).
