# Play and build Spike.   make help
#
# Everything is built and tested on this machine, in the toolchain container, on half the cores (SPIKE_CPUSET, default 0-11).
# GitHub Actions only build releases. `make play` starts the packaged game from build/export/linux.

REPO     ?= blackmetaltech/spikes
BRANCH   ?= master
PLAY_DIR := build/play
GAME     := $(PLAY_DIR)/Spike.x86_64
STAMP    := $(PLAY_DIR)/.run-id

CPUSET   ?= 0-11
IMG      := spike-build:$(shell scripts/toolchain-tag.sh)
DOCKER   := docker run --rm --cpuset-cpus $(CPUSET) -v "$(CURDIR)":/src -w /src $(IMG)

GAME_DIR := build/export/linux
GAME     := $(GAME_DIR)/Spike.x86_64

.PHONY: help play play-all play-fresh build test

help:
	@echo "make play        start the packaged game (builds it first only if there is none; after code changes run make build)"
	@echo "make play-all    the same, with every level and part unlocked (your saves are not changed by the unlock)"
	@echo "make play-fresh  the same, with an empty, throw-away save (your real save is untouched)"
	@echo "make build       build and package the game in the toolchain container (incremental)"
	@echo "make test        run the whole CI on this machine in the container (slow: build, ctest, pytest, smoke, package)"
	@echo "CPUSET=0-11 sets the cores the container may use (default: half the machine)"

# The packaged game, not the editor: the container-built extension crashes inside the system's Godot editor (its C++ runtime differs).
build:
	$(DOCKER) bash -c 'scripts/build-all.sh && scripts/package.sh'

$(GAME):
	@$(MAKE) --no-print-directory build

play: $(GAME)
	cd $(GAME_DIR) && ./Spike.x86_64

play-all: $(GAME)
	cd $(GAME_DIR) && SP_UNLOCK_ALL=1 ./Spike.x86_64

play-fresh: $(GAME)
	@d=$$(mktemp -d); echo "Throw-away save in $$d"; cd $(GAME_DIR) && XDG_DATA_HOME=$$d/data XDG_CONFIG_HOME=$$d/config ./Spike.x86_64

test:
	SPIKE_CPUSET=$(CPUSET) scripts/ci-local.sh
