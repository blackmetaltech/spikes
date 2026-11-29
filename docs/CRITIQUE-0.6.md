# Critique of 0.6.0: The Atlas, part one

Written by the lead at the release, 2026-11-30. Short on purpose. It says what was checked, what was not, and what the next layer must pass.

## What 0.6.0 is
- The Atlas wing with two chapters on measured wiring that the player cannot edit: the touch circuit of *C. elegans* (four levels) and the fly compass (four levels).
- Prediction bets, null models, the Wiring tab in Analysis.
- A lab that runs only when the player presses Run, with no card after a run, and a tutorial rewritten in plain words.
- Two rounds of fixes from the owner's play sessions (16 items).

## How it was checked
- Full local run (`scripts/ci-local.sh`, toolchain container): engine tests, Python tests, smoke, package. Result in the release notes.
- Level robustness, measured in the engine: worm levels on 60 seeds, compass levels on 40 seeds (tables in `research/atlas-a.md`, sections 4b to 4d).
- Scripted walks: the whole interaction graph; the tutorial by gamepad alone; real key and drag events for the fixes of the second round (`godot/tests/play2_test.gd`).
- Screenshots of the lab and the campaign map at 1920x1080, read by the lead.

## What was not checked
- Nobody but the owner has played it on a display. The second round of fixes was confirmed by scripts and numbers only.
- Phone layouts were not walked for any change in this release.
- The macOS and Windows builds are made by the release workflow and were not started by hand.
- The Atlas levels were not played start to finish by a newcomer.

## Owner concerns (games bible, 05)

| Concern | Result | Note |
|---|---|---|
| E. Every control works | pass by script | interaction graph walk; sensor and motor links and cards now behave like cells |
| F. Scroll and input stability | pass by script | the bench no longer refits or resizes; Enter in a field stays in the lab; no row changes height during a run |
| H. Learnable by an impatient first-timer | not proven | tutorial rewritten after the owner called it useless; no new first-timer has tried it |
| I. Logic integrity | pass | the Excitation score paired echoes wrongly when the source fired twice; fixed, with before and after tables |
| J. Depth and realism of choice | partial | the compass gain level has a one-sided window and is easy; the level says so |
| G. Device classes | not checked | desktop only |
| O. Release and presence hygiene | pass | changelog, this critique, README shots, site and wiki updated before the tag |
| P. Visible status and honesty | pass | every worm and compass card says it is a result of this model; no turning level because the model does not turn |
| Q. Cost, machine and tidiness | pass after correction | tests moved off GitHub Actions to the local container on half the cores |
| U. Show me where you are | pass | `make play` starts the packaged game |

## Known weak points
1. Locked levels still show the add and connect buttons and a neuron-count challenge that does not apply.
2. The Atlas chapters have no map plate and their nodes sit close together.
3. `a_gain` is close to trivial (any scale from about 0.3 up passes).
4. The compressed membrane trace draws spikes as solid blocks on long runs.
5. The panel under the bench is mostly empty when only the brief is shown.

## Gate for the next layer (0.6.1)
- The owner plays the tutorial and chapter I again and reports no input or layout fault.
- Weak points 1 and 2 are fixed.
- Phone layout walked for the lab, the tutorial and the Wiring tab, with screenshots.
- The mushroom-body chapter (A4) passes its feasibility probe before any level is built; if it does not, the chapter is dropped and said so.
