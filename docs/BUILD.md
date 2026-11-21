# Building, testing and the command line

## Build

Requirements: a C++20 compiler, CMake 3.24+, Ninja or Make, GSL (`libgsl-dev`, **static** `libgsl.a` is linked), Python 3 with venv, and for the game Godot 4.7.2.
Pinned: NEST commit (`scripts/build-nest.sh`), NESTML 9.0.1 (`scripts/build-nestml.sh`), godot-cpp `godot-4.5-stable` (`scripts/build-gd.sh`), Godot 4.7.2 (`Dockerfile`).

**One command, clean Ubuntu 24.04:**
```
docker build -t spike-build .          # toolchain image: Godot, pinned NEST (static + PyNEST), NESTML venv, godot-cpp. Cold ~1.5 h, then cached
docker run --rm -v "$PWD":/src spike-build scripts/build-all.sh --tests   # engine, release extension, spike-run, tests (NEST etc. come from the image)
docker run --rm -v "$PWD":/src spike-build scripts/package.sh             # build/spike-linux-x86_64.zip, smoke-tested
```

**Without Docker**, `scripts/build-all.sh [--tests] [--debug] [--pynest]` runs the steps below in order; each is incremental:

1. **NEST** (pinned commit, static libraries for the engine):
   ```
   scripts/build-nest.sh             # engine libs -> third_party/nest-build
   scripts/build-nest.sh --pynest    # also build and install NEST + PyNEST -> third_party/nest-install
   ```
   `--pynest` needs python3, cython and numpy. Use the same `SPIKE_OPENMP` value for both (default OFF) so the engine and PyNEST agree.
2. **NESTML models:** `scripts/build-nestml.sh` (venv with the pinned NESTML in `third_party/nestml-venv`). Without it Heart, Breathing and Peristalsis cannot load.
3. **Engine and tests:**
   ```
   cmake -S . -B build && cmake --build build -j
   ```
4. **GDExtension and runner:** `scripts/build-gd.sh` (debug) or `scripts/build-gd.sh release`. It clones godot-cpp at the pinned tag on first use and copies `libspike_gd_<mode>.so` **and `spike-run`** to `godot/bin` (git-ignored), where the extension looks for the runner behind CHECK. GSL is linked statically (`-DSPIKE_STATIC_GSL=OFF` for the shared library); the extension and `spike-run` have `$ORIGIN` rpath.

### Package a release

`scripts/package.sh` builds the release extension, exports the Linux preset from `godot/export_presets.cfg` (needs the Godot 4.7.2 editor and its export templates), and writes `build/spike-linux-x86_64.zip`: `Spike.x86_64`, `Spike.pck` (carries `res://circuits` and `res://catalog`), `libspike_gd_release.so`, `spike-run`, plus loose `circuits/` and `catalog/` that `spike-run` and the histogram viewer read. It then extracts the zip into an empty directory, scrubs the environment (no `spike-run` on `PATH`, no `SPIKE_*`), and runs the exported binary headless: the full `SP_SMOKE` test, `tests/check_export.gd` (CHECK scores a reference circuit through the bundled `spike-run`), and the bundled `spike-run` alone. It targets glibc 2.39 / Ubuntu 24.04 or newer; build in an older image to run on older systems.

### Windows

Not built yet. The export preset ("Windows x86_64") and the `.gdextension` entries exist; what is missing is the binaries: NEST, GSL (static) and godot-cpp must be cross-built (MinGW-w64 on the Ubuntu image, or a `windows-latest` CI runner with MSYS2), and the POSIX parts of the headless runner (`realpath`, `dladdr`, fork/exec in `gdext/src/bridge.cpp`, `/` path handling in `spike_run.cpp`) need Windows ports. Until then `scripts/package.sh` is Linux only.

## Run the game

```
godot --path godot
```
(or open `godot/` in the Godot editor). Choose Play, pick a level on the campaign map and press Build: you get an empty bench with the level's sensor and motor cards. Add a neuron, drag from a sensor card to it and from it to a motor card, set the weights, and press Run or Check. The lab starts with only the essentials (Run / Pause, Reset, Check, Brief, the add-neuron palette and Connect); the speed, difficulty, Test x5, lesions, analysis and files are in the More menu, and some tools appear only once the campaign reaches a level that needs them. The reference circuit opens after you pass a level, or at any time in Guided mode.

The look is the "Cajal Plate" identity ([docs/IDENTITY.md](docs/IDENTITY.md)): ink and Golgi stain on paper. Screenshots: `scripts/shots.sh` writes them to `docs/screenshots/`.

## Tests

```
ctest --test-dir build            # engine, tasks, goldens, and pytest for python/
scripts/smoke.sh                  # headless Godot smoke test
scripts/ui_graph_test.sh          # walk the UI interaction graph (ctest: ui_graph; skips without godot or the extension), see docs/INTERACTION-GRAPH.md
GOLDEN_UPDATE=1 build/engine/test_golden   # deliberately regenerate golden checksums
```
The `python_pytest` ctest sets `SPIKE_REQUIRE_NEST=1`, so a missing PyNEST fails instead of skipping. Plain `pytest python` skips the PyNEST tests when it is absent.

## Python quick start

```
pip install -e python[test]
export SPIKE_PYNEST=$PWD/third_party/nest-install/lib/python3.*/site-packages   # if not found automatically
```
```python
import spike
net = spike.build("python/examples/ei_net.json")
sp = spike.run(net, 1000.0)
```
See [python/README.md](python/README.md).

## Command line

`build/engine/spike-run circuit.json 1000` prints one JSON line per spike.

`build/engine/spike-run --task <id> [--circuit file.json] [--seed n | --seeds 1,2,3] [--lesion pre>post*k] [--require any|all]` scores a circuit on a task headless, with the same loop and seeding as the game (a seed also reseeds the circuit), and prints the score JSON. Without `--circuit` it uses the task's reference circuit (found through `$SPIKE_CIRCUITS_DIR`, or a `circuits/` or `godot/circuits/` folder above the working directory or the executable). `--lesion` scales every projection `pre`->`post` by `k` (0 deletes it). `spike-run --list-tasks` prints the task ids. Bad values (a non-numeric seed, an unknown `--mode` or `--variant`, a seed outside 1..4000000, a deeply nested file) end with a message and exit status 2 (usage) or 1 (load / run error), never a core dump. `--threads n` is accepted for OpenMP builds only: the shipped NEST is built without threads, so use 1. The exit status is 3 when `--require` fails, which is how CI and `scripts/smoke.sh` check that every reference circuit passes.

## Custom cells and the parts bin
- `scripts/build-nestml.sh [--pynest]` generates the NESTML cells (`models/nestml/*.nestml`: SA-node pacemaker, Butera burster, ICC slow wave) into `third_party/nestml-gen/`, which CMake compiles into libspike. The generator injects a step-count / minimum-step guard and a non-finite state check into every cell's integration loop (so a strong input ends the run with an error instead of stalling), which is why a tree generated before that change must be regenerated (`rm -rf third_party/nestml-gen; scripts/build-nestml.sh`; `build-all.sh` does this on a clean tree). Without it those models are unavailable and their tests skip; a circuit that uses them then fails to load. See `docs/models/`. For PyNEST, build with `--pynest` too.
- `build/engine/spike-catalog` probes every parts-bin model and writes `catalog/thumbs.json` (f–I points and V_m traces) for the game's model cards.
- Body physics (muscle, joint, heart, lungs, eye, gut) is documented in `docs/body/`.
- New tasks register themselves: add `engine/src/tasks/<id>.cpp` ending with `SPIKE_REGISTER_TASK( <id>, <order>, "<circuit>.json", make_<id> )`; the file stem must equal the id.

## Website

The public site, https://locally-finite.github.io/spikes/, is the static folder `site/`: a landing page (`index.html`, `base.css`, `home.css`, `app.js`, no framework, no CDN) and a wiki in `site/wiki/` built from the Markdown in `site/wiki-src/`. `.github/workflows/pages.yml` builds the wiki and deploys `site/` to GitHub Pages on every push to master that touches `site/**`, `tools/site/**` or the workflow (or by hand: Actions > pages > Run workflow).

- **Build and preview locally:**
  ```
  python3 tools/site/build.py --check    # site/wiki/*.html, site/wiki/search.json, site/sitemap.xml; fails on broken links
  python3 -m http.server -d site 8000    # http://localhost:8000/
  ```
  `build.py` needs only the Python standard library. The generated files are git-ignored; the workflow builds them. How to write a page, and the Markdown it supports: `site/wiki-src/README.md`.
- **Media** (`site/assets/media/`: stills, looping WebM/MP4 clips with GIF fallbacks and posters; `site/wiki-src/img/`: the wiki's captures) are committed and made from the exported game by `scripts/site-media.sh`. It exports the game once (needs `godot/bin` from `scripts/build-gd.sh release` and the Godot export templates), then runs it under `xvfb-run` with the OpenGL renderer and a private `XDG_DATA_HOME`, driven by the `SP_*` hooks in `godot/main.gd`. Clips use Godot's movie mode (`--write-movie`, fixed frame rate), so every frame is rendered and the circuit runs at its true speed even on a software renderer. `ONLY="clip:heart still:lesion"` redoes some items; `KEEP=1 WORK=<dir>` keeps the raw frames and `REUSE=1` re-encodes from them (to change a crop). A full run takes about 30 minutes on 24 cores. Needs ffmpeg (libvpx-vp9, libx264), ImageMagick 7 and xvfb-run.
- **Derived assets** (`tools/site/assets.sh`): the Bestiary and Theory plates as WebP (from `godot/assets/plates`), the web fonts (`tools/site/fonts.py`: the game's Fraunces subset to WOFF2, Atkinson Hyperlegible and IBM Plex Mono copied unchanged, all SIL OFL with their licences alongside), the paper texture (`tools/site/paper.py`), the icons and the social card `og.jpg` (cut from the title still, so run it after `site-media.sh`). Needs ImageMagick, fontTools + brotli, numpy and Pillow.
- **First-time setup on GitHub:** Settings > Pages > Build and deployment > Source: **GitHub Actions**. Then push to master or run the pages workflow. The site lives under `/spikes/`, so every link in it is relative.

## CI

`.github/workflows/ci.yml` runs every step inside a prebuilt toolchain image, so a run only compiles the engine, extension and tests (about 15-25 minutes) instead of NEST (about 1.5 hours cold).

- **The image.** `Dockerfile` builds Godot 4.7.2 and, under `/opt/spike-prebuilt/third_party`, the pinned NEST (source, static libs, PyNEST install; `SPIKE_OPENMP=OFF`), the pinned NESTML venv and godot-cpp, using the same `scripts/build-nest.sh`, `build-nestml.sh --venv-only` and `build-gd.sh fetch` as a local build. `SPIKE_PREBUILT=/opt/spike-prebuilt` is set in the image; the build scripts then symlink those trees into `third_party/` instead of building, but only if the stamp of the prebuilt NEST (`<commit> openmp=<value>`) matches the pin and `SPIKE_OPENMP` in the checkout. Otherwise, and on any machine without the image, they build locally exactly as before (`SPIKE_NO_PREBUILT=1` forces that).
- **Publishing.** `.github/workflows/toolchain.yml` builds the image and pushes `ghcr.io/blackmetaltech/spike-build:<tag>` (and `latest`) with `GITHUB_TOKEN`. `<tag>` is `scripts/toolchain-tag.sh`: a hash of `Dockerfile`, `scripts/prebuilt.sh`, `build-nest.sh`, `build-nestml.sh` and `build-gd.sh`. The workflow runs on pushes to master that touch those files, or by hand (Actions > toolchain > Run workflow); it does nothing if the tag already exists (tick "force" to rebuild).
- **Using it.** `ci.yml` computes the same tag and pulls the image. If it is missing it fails at once with a message to run the toolchain workflow, then re-run the job; it does not build the image itself, so a forgotten publish costs seconds, not 1.5 hours. This also happens on the first push that changes a pin, because both workflows start together: re-run ci after the toolchain run finishes.
- **Budget.** Pushes that only touch `docs/**` (including `docs/readme/**`), `research/**` or `*.md` do not run CI. Pushes run on master only (other branches run through their pull request, so a commit is not built twice); a newer push to the same ref cancels the older run. The NEST `actions/cache` is gone.
- **Bumping a pin.** Edit `NEST_REF` in `scripts/build-nest.sh`, `NESTML_VERSION` in `build-nestml.sh`, `GODOT_CPP_TAG` in `build-gd.sh` or `GODOT_VERSION` in the `Dockerfile`, commit, push, wait for the toolchain workflow (it starts by itself on master), then re-run ci if it failed for the missing image.
- **First-time setup on GitHub.** Run the toolchain workflow once. The package is created private and linked to the repository, so Actions in this repository can pull it with `GITHUB_TOKEN`; for pull requests from forks, or to pull it elsewhere, set the package to public (Packages > spike-build > Package settings > Change visibility).
- **Run CI locally.** `scripts/ci-local.sh [checkout-dir]` runs the same build, ctest, pytest, smoke and package steps in the image (`spike-build:<tag>`, taken from a local build, else pulled, else built) and prints `STEP <name> FAILED` for any failure. Use a clean checkout or worktree (for example `git worktree add ../spikes-ci`) for a faithful run.
