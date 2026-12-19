# Spike on phones and tablets

Android first, iOS second. Written without a device: what is verified and what is not is marked.

## What is in the code

| | Where | Status |
|---|---|---|
| CHECK without a child process | `godot/game/platform.gd` (`Platform.inproc()`: Android, iOS, feature `mobile`, or `SP_INPROC=1`; `SP_INPROC=0` forces spike-run), `godot/game/inproc_check.gd` (the quick episode on 1 or 5 seeds, a time slice per frame, own SpikeSim and task, same result dictionary as `score_headless_poll`), `lab_play_bar.gd` | Logic tested with stand-ins (`godot/tests/test_inproc.gd`). Not run against the real extension: it is not built here. |
| TEST x5 and the lesion lab | already in-process GDScript (`Telemetry`, `Lesion.Runner`) | nothing to change |
| Native net | `gdext/src/bridge.cpp` `headless_start` refuses on Android / iOS | not compiled here |
| Back | `main.gd` `_on_back_requested` (same as Esc / B; on the title it asks before leaving); `quit_on_go_back=false` | wiring only |
| Pause | `_on_focus_lost` pauses a running lab and flushes the save | not run on a device |
| Safe area | `Layout.safe()` is `SpSafe.now()` (`godot/game/safe.gd`): the rectangle Android reports is used only when it can be this window's (not empty, not the other orientation's, no inset over 30% of a side), else the rounded-corner minimum; `SpSafe.Watch` in `main.gd` reads it four times a second and lays the screens' holder out again (insets arrive after the first frames; a phone turned over sends no resize) | arithmetic and the watch tested with stand-in rectangles (`scripts/touch-test.sh`); no real device values |
| Touch | `docs/TOUCH.md`: the bench (`SpGesture`, the wire handle), the list scroller, target sizes | `scripts/touch-test.sh`, 260 checks, headless and drawn at 2400x1080 and 1080x2400; the lab screen itself is not started (no extension here) |
| First run | `docs/ONBOARDING.md`: the introduction (`ui/intro.gd`) before Plate 0; Plate 0's wiring steps have finger wording | card tested and pictured; Plate 0 on a phone not run |
| Layout class | a phone below 600 dp short side, else a tablet laid out as handheld; touch targets at least 48 dp | |
| Portrait phone | settings fit 390 logical px (controls under their labels, tabs on their own row); the other screens (title, map, lab) are laid out for landscape. `window/handheld/orientation=6` (sensor landscape) until they are | title, map and lab in portrait are known not to fit |
| MSAA | `msaa_2d.mobile=2` (feature tag `mobile`; the kit also caps it) | |
| Saves | Settings, Game: on a phone one "Export and import saves" button opens the kit's `BmSavesPanel` (no FileDialog, no "open folder"); the lab's circuit load dialog uses `ACCESS_USERDATA`; the play-log export goes to the app's own Documents folder | panel not opened in the shots |

Test the phone layouts on a desktop: `BM_FORCE_MOBILE=phone|tablet`, `BM_SAFE_AREA=left,top,right,bottom` or `SP_SAFE_RECT=x,y,w,h` (window pixels; the second imitates a raw, possibly stale rectangle), `SP_INPROC=1`, `SP_INTRO=1|0`.

## Android build (not run)

1. Android export templates for Godot 4.7.2, an NDK r27 or newer, the Android SDK and a JDK for Godot's exporter.
2. `ANDROID_NDK_ROOT=... scripts/build-android.sh release` cross-compiles GSL, NEST (pinned commit) and `libspike_gd.so` for arm64-v8a into `godot/bin/android/arm64-v8a/`. **Never run.** NEST's configure has try_run checks that need the values set by hand when cross-compiling; the NESTML-generated sources must exist first (`scripts/build-nestml.sh`).
3. Export the preset "Android arm64" in `godot/export_presets.cfg` (keystore and icons empty: fill them in the editor). `spike.gdextension` lists the library; spike-run is not shipped.

## iOS

Not started. Needs a Mac: a static xcframework of the extension (iOS forbids dynamic libraries outside the bundle), the Xcode export preset, and signing. `spike.gdextension` has the entries the exporter will look for. File sharing must be switched on (see the kit README) so the Files app shows the exports.

## Open

- Device run: performance of NEST on a phone (a 5-seed CHECK may take minutes; the in-process timeout is 240 s), touch editing in the lab by hand (`docs/TOUCH.md`, "Not verified"), the notch values of a real device, Back on every screen.
- Portrait layouts of title, map and lab.
