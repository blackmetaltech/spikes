# Touch

Written after the owner's first phone builds of EQUILIBRIUM and CIRCUITS ("knobs, drag and pinch are janky, wiring is awkward"). Spike has no Android build yet, so
this pass is code and automated tests only. The rules are EQUILIBRIUM's `docs/TOUCH-LESSONS.md`; the pieces are taken from there and from GIGAWATT.

## What the audit found (before this pass)

| Where | Fault | A player would see |
|---|---|---|
| Bench (`ui/editor_view.gd`) | One finger was read as the engine's mouse copy, two as touch events, side by side | A pinch whose first finger was on a cell moved the cell first. A second finger on a panel was no pinch |
| Bench | A drag on a cell moved it from the first pixel | A tap that wobbled nudged the cell and left an undo step |
| Bench | A wire starts on a cell's rim: the outer 38% of a 20 px disc, or the last 26 px of a sensor card | No target for a thumb; a tap on the rim wired the cell to itself |
| Bench | Hit tests reached 5 px round a cell, 11 px round an axon | Small cells and thin axons could not be hit |
| Bench | No way back to the whole circuit but the small "92%" readout | |
| Bench | A slide ended where the finger crossed the inspector | |
| Lists (`game/touch_scroll.gd`) | The scroller scrolled under sliders too | The weight slider in the inspector scrolled away with the finger |
| Parts bin | A card was picked on the press | Scrolling the bin picked whatever the finger started on |
| Safe area | Read once at start, from the kit, when Android may still report an empty rectangle | Screens under the notch, or shifted, until the window changed size |
| First run | Plate 0 starts on a bench with no word on what the game is; its wiring steps say "drag from the edge" | |

Simulation views (raster, traces, LFP, pools, body views) take no input; nothing to change there. The wiring matrix reads the mouse copy only, so a tap is one press.

## The bench now

| Finger | What it does |
|---|---|
| tap a cell, a card, an axon, a link | selects it (once). A cell is at least 48 dp across to a finger, an axon 29 dp |
| tap the empty bench | clears the selection; a second tap within 350 ms shows the whole circuit ("double tap") |
| tap the zoom readout | shows the whole circuit, as before |
| drag a cell or a card, past 8 dp | moves it (one undo step); the view does not move |
| drag the empty bench | slides the view; the point under the finger stays there; the slide goes on across panels |
| two fingers | zoom about the point between them and carry the bench with them; a finger on a bare panel joins. Whatever one finger was doing ends (a move made so far is kept as one step). When one lifts, the other neither taps nor nudges |
| the wire handle | the selected cell or sensor shows a round 48 dp handle beside it: drag it onto the target, or tap it (it turns yellow) and tap the target |
| drag from a cell's outer half, or the inner edge of a sensor card (40 dp) | a wire, as with the mouse |

The bench has one way up: nothing rotates, so there is no twist and no "top view" key; "whole circuit" is the reset. The Connect key of the lab still works (tap source, tap target, stays on).
The mouse, the keyboard and the pad work as before; a mouse event the engine made from a finger (`device == DEVICE_ID_EMULATION`) is skipped by the bench.

How: `game/gesture.gd` `SpGesture` (EQUILIBRIUM's `EqGesture`, unchanged but for the name) holds the fingers. The bench takes a press in `_gui_input` (the GUI has
chosen it: a card over the bench gets the press instead) and that finger's drags and lift in `_input`, before the GUI. Every held finger is let go when the app
loses focus, the bench is hidden or a card opens over it.

## Lists

`game/touch_scroll.gd` is GIGAWATT's: lists scroll from anywhere; a drag that starts on a button scrolls and never presses it; a finger on a slider, a text field or
a control marked `own_drag` works that control and the list stays; flicks glide. Parts-bin cards are picked on the lift, and not by a finger that scrolled.

## Sizes

Buttons are `Layout.tap()` high: 48 dp or 52 logical px, whichever is more. The introduction's keys are that and 96 px wide. Slop 8 dp.
**Known gap:** the arrows of a stepper (`Kit.stepper`) are as narrow as 32 logical px on the campaign map's mode switch; they were left as they are because the
phone layouts that hold them could not be drawn here.

## Tests

`scripts/touch-test.sh` (ctest `touch`) runs `godot/tests/test_touch.gd` headless and, under Xvfb, drawn by the software renderer: real `InputEventScreenTouch` /
`InputEventScreenDrag` events through `Input.parse_input_event` in a 2400x1080 window and a 1080x2400 one (the game is locked to landscape; upright is run to see
that nothing depends on the shape), at the phone layout's content scale. 260 checks: each row of the table above, one tap being one press, the scroller's three
promises, the safe-area arithmetic and the watch, every page of the introduction. `OUT=dir` saves pictures.

## Not verified

- **Anything on a device.** No Android library of the engine exists yet (`docs/MOBILE.md`), so no APK. Slop, reach, the handle's place and the double-tap time are EQUILIBRIUM's and CIRCUITS' values, not felt here.
- **The lab screen.** The lab does not open without the GDExtension, which is not built in this tree (with stand-in engine classes in a scratch copy the project compiles and the title starts; no further). The test puts the bench beside a stand-in panel; where the real inspector, play bar and scopes are, whether the handle is ever under one of them, and the phone inspector sheet (`inset_bottom`) were not seen.
- Plate 0 with fingers (its steps check the circuit, not the gesture, and "Do it for me" is always there), the lesion lab by touch, dense circuits where 48 dp targets overlap (the nearest cell wins).
- The emulated-mouse path of the engine's own controls (buttons, sliders) follows the first finger only: a slider cannot be worked by a second finger while a thumb rests on the screen.
