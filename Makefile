# Play and build Spike.   make help
#
# Everything is built and tested on this machine, in the toolchain container, on half the cores (SPIKE_CPUSET, default 0-11).
# GitHub Actions only build releases. `make play` runs the game from source with the locally built extension.

REPO     ?= blackmetaltech/spikes
BRANCH   ?= master
PLAY_DIR := build/play
GAME     := $(PLAY_DIR)/Spike.x86_64
STAMP    := $(PLAY_DIR)/.run-id

CPUSET   ?= 0-11
IMG      := spike-build:$(shell scripts/toolchain-tag.sh)
DOCKER   := docker run --rm --cpuset-cpus $(CPUSET) -v "$(CURDIR)":/src -w /src $(IMG)

.PHONY: help play play-all play-fresh build test clean

help:
	@echo "make play        build what changed, then start the game from source"
	@echo "make play-all    the same, with every level and part unlocked (your saves are not changed by the unlock)"
	@echo "make play-fresh  the same, with an empty, throw-away save (your real save is untouched)"
	@echo "make build       build the extension and spike-run in the toolchain container (incremental)"
	@echo "make test        run the whole CI on this machine in the container (slow: build, ctest, pytest, smoke, package)"
	@echo "CPUSET=0-11 sets the cores the container may use (default: half the machine)"

build:
	$(DOCKER) scripts/build-all.sh

play: build
	cd godot && godot --path .

play-all: build
	cd godot && SP_UNLOCK_ALL=1 godot --path .

play-fresh: build
	@d=$$(mktemp -d); echo "Throw-away save in $$d"; cd godot && XDG_DATA_HOME=$$d/data XDG_CONFIG_HOME=$$d/config godot --path .

test:
	SPIKE_CPUSET=$(CPUSET) scripts/ci-local.sh

clean:
	rm -rf build/play
