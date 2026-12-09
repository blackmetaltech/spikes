#!/usr/bin/env python3
"""Generates the reference circuits of the Populations chapter (p_accumulate, p_decide, p_gamma, p_coincide, p_gate): circuits/<id>.json.
Run from anywhere:  python3 circuits/tools/gen_populations.py [name ...]      Docs: docs/circuits/populations.md, research/populations.md sections 6.1 to 6.3"""
import importlib.util, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location("gen_theory", os.path.join(HERE, "gen_theory.py"))
G = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(G)

# the cell of the research note (research/populations.md 6.3): a conductance cell, membrane time constant 10 ms
CELL = {"C_m": 250.0, "g_L": 25.0, "E_L": -70.0, "V_th": -50.0, "V_reset": -60.0, "t_ref": 2.0, "E_ex": 0.0, "E_in": -80.0, "tau_syn_in": 8.0, "V_m": -70.0}


def cell(tau_ex):
    d = dict(CELL)
    d["tau_syn_ex"] = tau_ex
    return d


def evidence(a, b, weight=3.0):
    return G.inp("evidence", "evidence_poisson", weight, [a], 0.0, targets_b=[{"pop": b}], base_hz=40.0)


def p_accumulate():
    n = 40
    G.write("p_accumulate", G.circuit("Evidence that builds up", "p_accumulate",
            [G.pop("A", "iaf_cond_exp", n, cell(40.0), (160, 120)), G.pop("B", "iaf_cond_exp", n, cell(40.0), (160, 300))],
            [G.proj("A", "A", 0.1, 1.0, rule="fixed_indegree", indegree=n // 2), G.proj("B", "B", 0.1, 1.0, rule="fixed_indegree", indegree=n // 2)],
            [evidence("A", "B")], [G.out("a", ["A"]), G.out("b", ["B"])], notes="docs/circuits/populations.md"))


def p_decide():
    n, ni = 40, 20
    G.write("p_decide", G.circuit("Two pools, one decision", "p_decide",
            [G.pop("A", "iaf_cond_exp", n, cell(40.0), (120, 100)), G.pop("B", "iaf_cond_exp", n, cell(40.0), (120, 340)), G.pop("I", "iaf_cond_exp", ni, cell(5.0), (440, 230))],
            [G.proj("A", "A", 0.3, 1.0, rule="fixed_indegree", indegree=n // 2), G.proj("B", "B", 0.3, 1.0, rule="fixed_indegree", indegree=n // 2),
             G.proj("A", "I", 1.5, 1.0, rule="fixed_indegree", indegree=n // 2), G.proj("B", "I", 1.5, 1.0, rule="fixed_indegree", indegree=n // 2),
             G.proj("I", "A", -4.0, 1.0, rule="fixed_indegree", indegree=ni // 2), G.proj("I", "B", -4.0, 1.0, rule="fixed_indegree", indegree=ni // 2)],
            [evidence("A", "B")], [G.out("a", ["A"]), G.out("b", ["B"])], notes="docs/circuits/populations.md"))


def p_gamma():
    # research/populations.md 6.1 (the PING network), cut to 400 pyramidal cells and 100 interneurons so that a check stays inside the time budget; the interneurons have a 1 ms excitatory
    # synapse (one drive weight serves both groups: the drive of an interneuron is half that of a pyramidal cell in conductance) and the pyramidal cells a slightly higher leak.
    ne, ni = 400, 100
    e = dict(CELL, tau_syn_ex=2.0, g_L=28.0, V_m=-65.0)
    i = dict(CELL, tau_syn_ex=1.0, V_m=-65.0)
    pe, pi = G.pop("E", "iaf_cond_exp", ne, e, (120, 120)), G.pop("I", "iaf_cond_exp", ni, i, (440, 240))
    # the cells in squarish grids (20 and 10 columns), the interneurons to the right: the bench then fills the sheet instead of a 1400 px column that fits at a quarter of the size
    pe["pos"] = [[120 + 28 * (k % 20), 120 + 28 * (k // 20)] for k in range(ne)]; pi["pos"] = [[800 + 28 * (k % 10), 250 + 28 * (k // 10)] for k in range(ni)]
    G.write("p_gamma", G.circuit("A rhythm from a loop", "p_gamma",
            [pe, pi],
            [G.proj("E", "I", 5.5, 1.0, rule="fixed_indegree", indegree=int(0.4 * ne)),
             G.proj("I", "E", -5.0, 1.0, rule="fixed_indegree", indegree=int(0.4 * ni)),
             G.proj("I", "I", -3.0, 1.0, rule="fixed_indegree", indegree=int(0.4 * ni))],
            [G.inp("drive", "poisson", 6.0, ["E", "I"], 1500.0)], [G.out("e", ["E"]), G.out("i", ["I"])], notes="docs/circuits/populations.md"))


def p_coincide():
    # research/populations.md 6.2: relays (parrot cells) carry the trains onto a short-membrane cell; ten such cells, each hearing 32 of the 40 relays
    n, nd = 40, 10
    d = {"C_m": 250.0, "tau_m": 5.0, "tau_syn_ex": 2.0, "E_L": -70.0, "V_th": -55.0, "V_reset": -70.0, "t_ref": 2.0, "V_m": -70.0}
    G.write("p_coincide", G.circuit("Spikes that arrive together", "p_coincide",
            [G.pop("S", "parrot_neuron", n, {}, (100, 100)), G.pop("D", "iaf_psc_exp", nd, d, (420, 200))],
            [G.proj("S", "D", 185.0, 1.0, rule="fixed_indegree", indegree=32)],
            [G.inp("spikes", "sync_poisson", 1.0, ["S"], 0.0, base_hz=20.0)], [G.out("in", ["S"]), G.out("out", ["D"])], notes="docs/circuits/populations.md"))


def p_gate():
    # research/populations.md section 10: two relay populations (parrot cells), one train of the sensor each, a wave of 40 beats a second at the phase the player sets (90 and 270 degrees);
    # receiver cells E (short membrane, fast inhibitory synapse) hear both relay populations alike; inhibitory cells G are driven by the reference rhythm and inhibit E.
    ns, ne, ng = 100, 100, 20
    e = dict(CELL, tau_syn_ex=2.0, g_L=50.0, tau_syn_in=3.0)
    g = dict(CELL, tau_syn_ex=2.0)
    wave = lambda name, tgt, w, rate, amp, ph: G.inp(name, "sinusoidal_poisson", w, [tgt], 0.0, rate=rate, amplitude=amp, freq_hz=40.0, phase=ph)
    inputs = [wave("sa", "SA", 1.0, 2.0, 100.0, 90.0), wave("sb", "SB", 1.0, 2.0, 100.0, 270.0), wave("ref", "G", 12.0, 300.0, 300.0, 0.0)]
    for d in inputs:
        d.pop("value")   # a rhythm input has no value: rate, amplitude, frequency and phase
    G.write("p_gate", G.circuit("Which sender is heard", "p_gate",
            [G.pop("SA", "parrot_neuron", ns, {}, (100, 80)), G.pop("SB", "parrot_neuron", ns, {}, (100, 320)), G.pop("E", "iaf_cond_exp", ne, e, (420, 200)), G.pop("G", "iaf_cond_exp", ng, g, (420, 380))],
            [G.proj("SA", "E", 2.4, 1.0, rule="fixed_indegree", indegree=50), G.proj("SB", "E", 2.4, 1.0, rule="fixed_indegree", indegree=50),
             G.proj("G", "E", -60.0, 1.0, rule="fixed_indegree", indegree=ng)],
            inputs, [G.out("out", ["E"])], notes="docs/circuits/populations.md"))


BUILD = {"p_accumulate": p_accumulate, "p_decide": p_decide, "p_gamma": p_gamma, "p_coincide": p_coincide, "p_gate": p_gate}

if __name__ == "__main__":
    for k in (sys.argv[1:] or list(BUILD)):
        BUILD[k]()
