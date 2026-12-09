#!/usr/bin/env python3
"""Generates the reference circuits of the Populations chapter (p_accumulate, p_decide): circuits/<id>.json.
Run from anywhere:  python3 circuits/tools/gen_populations.py [name ...]      Docs: docs/circuits/populations.md, research/populations.md section 6.3"""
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


BUILD = {"p_accumulate": p_accumulate, "p_decide": p_decide}

if __name__ == "__main__":
    for k in (sys.argv[1:] or list(BUILD)):
        BUILD[k]()
