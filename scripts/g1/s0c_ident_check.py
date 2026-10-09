"""Targeted check of the proposed rev-3 identifiability rule on G1-A (P1R) only.
Same features (seeds) as S0/S0b; compares P1R without and with the rule.

Usage: python scripts/g1/s0c_ident_check.py [--reps 1000] [--out runs/g1/s0c]
"""
import os

os.environ.setdefault("OMP_NUM_THREADS", "1")
import argparse
from multiprocessing import Pool
from pathlib import Path

import numpy as np
import pandas as pd

import s0_simulation as m

SCEN = ["N0", "N3", "N6", "W", "B", "M", "H1", "H2"]


def one(args):
    sc, rep = args
    rng = np.random.default_rng([0, list(m.SCENARIOS).index(sc), rep])
    feats = m.make_features(rng, m.CTX["s"], m.SCENARIOS[sc], m.CTX["sigmas"], m.CTX["nuis_fit"], m.CTX["means"])
    seed = [0, list(m.SCENARIOS).index(sc), rep, 1]
    base = m.g1a_repair(np.random.default_rng(seed), m.CTX["s"], feats)
    rule = m.g1a_repair(np.random.default_rng(seed), m.CTX["s"], feats, ident_rules=True)
    return dict(scenario=sc, rep=rep, p_base=base["A_P1R_p"], v_base=base["A_P1R"], n_base=base["n_valid_P1R"],
                p_rule=rule["A_P1R_p"], v_rule=rule["A_P1R"], n_rule=rule["n_valid_P1R"])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--reps", type=int, default=1000)
    ap.add_argument("--out", default="runs/g1/s0c")
    a = ap.parse_args()
    s = m.load_cohort()
    sig, nf, me = m.prepare(s)
    with Pool(14, initializer=m.init, initargs=(s, sig, nf, me)) as pool:
        r = pd.DataFrame(pool.map(one, [(sc, k) for sc in SCEN for k in range(a.reps)], chunksize=8))
    Path(a.out).mkdir(parents=True, exist_ok=True)
    r.to_csv(Path(a.out) / "ident_check.csv", index=False)
    rows = []
    for sc, g in r.groupby("scenario", sort=False):
        rows.append(dict(scenario=sc,
                         parity_base_vs_S0b=None,
                         rej_base=(g.p_base.dropna() < 0.05).mean(), rej_rule=(g.p_rule.dropna() < 0.05).mean(),
                         pass_base=(g.v_base == "PASS").mean(), pass_rule=(g.v_rule == "PASS").mean(),
                         unres_rule=(g.v_rule == "UNRESOLVED").mean(),
                         valid_species_base=g.n_base.mean(), valid_species_rule=g.n_rule.mean()))
    out = pd.DataFrame(rows)
    s0b = pd.read_csv("runs/g1/s0b/replicates.csv")
    for i, sc in enumerate(out.scenario):
        ref = s0b[s0b.scenario == sc].set_index("rep")
        g = r[r.scenario == sc].set_index("rep")
        out.loc[i, "parity_base_vs_S0b"] = bool(np.allclose(g.p_base, ref.loc[g.index, "A_P1R_p"], equal_nan=True)
                                                and (g.v_base == ref.loc[g.index, "A_P1R"]).all())
    print(out.round(3).to_string(index=False))


if __name__ == "__main__":
    main()
