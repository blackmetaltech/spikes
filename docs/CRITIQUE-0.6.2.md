# Critique of 0.6.2: Plate

Written by the lead at the release, 2026-12-15. An art layer on 0.6.1: no level, score or engine change.

## What 0.6.2 is
- Excitatory cells drawn as pyramidal cells, inhibitory cells as round interneurons, heart pacemaker cells round without dendrites.
- The lab as five numbered figures on inked cards; the bench and the brief as plates; a grain layer over every screen.
- The parts bin as specimen cards; Analysis in hatched ink; dashed slips in the notebook; a cell in the margin of Settings, Credits and the notebook.

## How it was checked
- Every documented screen rendered at 1920x1080 (36 screens) and read by the lead; nine key screens at 1280x800, 2560x1440 and 3840x2160 read as contact sheets; six at 844x390.
- Scripted walks on the branch: polish, the interaction graph (163 edges), the tutorial, the editor (536 checks), save, wiring, populations.
- The game was run from the 0.6.1 release's extension with this layer's scripts: the engine is the same.

## What was not checked
- Nobody has played it on a display. The owner approved it from screenshots.
- The engine tests, the Python tests and `scripts/smoke.sh` were not run (no toolchain container on the machine that made this layer). The release workflow smoke-tests each zip.
- Windows and macOS builds are made by the release workflow and were not started by hand.
- The 2560x1440 and 3840x2160 renders were not read at full size.

## The look, scored by the lead (0 to 10)

| Screen | 0.6.1 | 0.6.2 |
|---|---|---|
| Title | 8.5 | 8.5 |
| Campaign maps | 8.0 | 8.2 |
| Lab, running | 6.5 | 8.4 |
| Lab, empty bench | 5.5 | 7.8 |
| Body views | 7.0 | 8.0 |
| Parts bin | 6.5 | 8.2 |
| Analysis | 6.5 | 8.0 |
| Notebook | 6.0 | 8.0 |
| Settings, Credits | 6.0 | 7.8 |

The owner's bar is 8.5 on every screen. Only the title meets it.

## Owner concerns (games bible, 05)

| Concern | Result | Note |
|---|---|---|
| A. A game, not a dashboard | partial | the lab reads as a plate of figures; the body-view readouts and the Analysis selectors are still form controls |
| B. Its own soul | pass | everything added is the Cajal plate: ink, stain, chart paper |
| C. Realism, proportion | partial | pyramidal cells and interneurons are drawn to type; a sensor- or motor-coloured cell is drawn pyramidal whatever it is |
| D. Readability | pass by render | no text under the floor; the lone-lane name no longer overprints the panel head |
| E. Every control works | pass by script | interaction graph walk |
| G. Device classes | partial | phone and 1280x800 rendered, not walked |
| O. Release and presence | pass | changelog, this critique, README pictures, site media and wiki pictures retaken before the tag |
| U. Show me where you are | pass | screenshots sent to the owner at each layer |

## Known weak points
1. The heart, lungs and limb in the lab are simpler drawings than the campaign plates.
2. Steppers, toggles and the lab's top bar are plain letterpress buttons.
3. An empty bench is a large blank sheet.
4. Parts-bin cards differ in height.
5. `test_atlas.gd` line 116 and `play2_test.gd` line 102 each raise a script error (a null lookup in the test).

## Gate for the next layer
- The owner plays chapter I on a display and reports no layout fault.
- Weak points 1 and 2 are drawn; every screen scores 8.5 or more.
- `make test` passes on the owner's machine.
- The two test-script errors are fixed.
