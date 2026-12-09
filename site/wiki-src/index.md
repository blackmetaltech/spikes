---
title: Spike wiki
order: 0
section: Start here
summary: How to play Spike, what each wing of the campaign teaches, the parts and bodies in the lab, and how the simulation works underneath.
---

Spike is a game and a research tool about small spiking neural circuits. You wire sensory cells to interneurons to motor pools on graph paper. The circuit drives a simplified body in a closed loop, one millisecond at a time: a lamprey swims, a leg answers a tendon tap, a heart answers a stand-up, a leech heart beats in turn. Every neuron is a real [NEST](https://www.nest-simulator.org/) model, run live in NEST's own names and units.

New here? Read [Getting started](getting-started.md), then play [Your first hour](first-hour.md). To see the game before you download it, open [See it in action](see-it-in-action.md) for every clip and screenshot.

![The lab on the lamprey level: the circuit on graph paper, the swimming body, the gauge, the raster and the scopes](../assets/media/lab-lamprey.webp "The lab on the lamprey level, with the reference circuit running.")

<!-- pages -->

## Where things live

The title screen leads to the **campaign**: 94 levels in four wings of chapters drawn as atlas plates: the body chapters, the Bestiary of model organisms, the Theory wing and the Atlas wing of measured wiring. Each chapter pins its levels to the plate. A level opens the **lab**: the bench on the left, the body and scopes on the right, the brief underneath. **Check** scores your circuit headless over several worlds (seeds). The **lesion lab** and the **Analysis** screen take a circuit apart. The **parts bin** lists every cell type with its measured f-I curve. The **notebook** collects the findings you unlock. **What is real** says, layer by layer, what is NEST's own maths and what was tuned.

> [!NOTE]
> Spike is in alpha and changes quickly. When this wiki and the game disagree, the game is right. Tell us in [the issues](https://github.com/blackmetaltech/spikes/issues) and we will fix the page.

The game, its source and the issue tracker are at [github.com/blackmetaltech/spikes](https://github.com/blackmetaltech/spikes). The project site, which holds this wiki, is at [spike.blackmetal.tech](https://spike.blackmetal.tech/). The pages under "Under the hood" are for people who build, extend or script the game: the [circuit file format](circuit-is-data.md), the [Python package](python.md), the [spike-run command line](spike-run.md), [building from source](building-from-source.md) and [architecture](architecture.md).
