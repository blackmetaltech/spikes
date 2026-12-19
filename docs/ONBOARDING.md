# Onboarding: what a new player is told, and when

EQUILIBRIUM's owner note applies here too: "The game begins too abruptly ... give context on what is going on and how to play, so the player can build a model in
their head, and only then can they play." Spike had Plate 0, a twelve-step tutorial on the first bench, but it starts with a sensor and a motor on screen and no word
on what a spiking neuron is, what runs the circuits or what the levels ask for.

| When | What | Where |
|---|---|---|
| Title > Play on a fresh save, before Plate 0 | **The introduction**, five pages: a game about spiking neurons (what a neuron and a spike are) / the simulator is real (NEST, in plain words) / what you build (a small circuit for a job, sensors in, motors out) / how to work the bench (fingers or mouse, by the device) / run, read, check | `godot/ui/intro.gd` `Intro` |
| Then | **Plate 0**: twelve steps on a real bench, then the mode picker. On a phone or tablet the wiring steps say "tap ... drag the round handle" | `godot/ui/tutorial.gd` |
| The first visit to four later levels | one-step pointers | `tutorial.gd` `TIPS` |
| Any time | the campaign map's **Tutorial** key: the introduction again (Skip goes straight on), then Plate 0 | `main.gd` `start_tutorial` |

Rules the introduction keeps: one card over a dimmed screen that takes every press under it; inside the safe area, read again while it is up; keys of touch size
(`Layout.tap()`); no page over 75 words; Skip on every page, and Esc, the pad's B and Android's Back skip too; skipped counts as seen (`progress.cfg` `[meta] intro`).
It is off in the test walks and captures (`Settings.no_save`, `SP_SHOT`, `SP_TUTORIAL`); `SP_INTRO=1` forces it, `SP_INTRO=0` switches it off.

Tested by `scripts/touch-test.sh`: the words (what a neuron, a spike, NEST, a sensor, a motor, Run and Check are; finger or mouse wording), every page inside a
notched safe area at 2400x1080 and 1080x2400 with full-size keys, one tap one page, a tap beside the card pressing nothing, Begin and Skip going on once and
counting as seen. Seen once by hand: with stand-in `SpikeSim` / `SpikeTask` classes in a scratch copy (not in the repository) the whole project compiles and the real title starts in a
2400x1080 phone window with a notch; a touch tap on Play opened the card over it, inside the inset. **Not seen:** the hand-over to Plate 0 and the lab (they need
the real GDExtension, which is not built here); a save from before this change that is not fresh never gets the introduction unless the Tutorial key is pressed.
