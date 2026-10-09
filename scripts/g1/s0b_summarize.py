"""Summarise G1-S0b (docs/g1_s0.md, section S0b): R-A device repair and R-P interval calibration,
applying the acceptance and selection rules exactly as written in the contract."""
import sys

import numpy as np
import pandas as pd

from s0_summarize import ORDER, fmt

INTERVALS = {"I1": ("P1_lo", "P1_hi", "P"), "I2": ("P1_I2_lo", "P1_I2_hi", "P_I2"),
             "I3": ("P1_I3_lo", "P1_I3_hi", "P_I3"), "I4": ("P1_I4_lo", "P1_I4_hi", "P_I4")}


def main(path):
    r = pd.read_csv(path)
    L = ["## R-A — device shortcut repair (G1-A)", "",
         "| Scenario | P1 null rejection | P1R null rejection | P1 PASS / FAIL / UNRES | P1R PASS / FAIL / UNRES | P1R valid species (mean) |",
         "| --- | --- | --- | --- | --- | --- |"]
    for sc in ORDER:
        g = r[r.scenario == sc]
        n = len(g)
        rej = lambda c: fmt((g[c].dropna() < 0.05).sum(), g[c].notna().sum()) if g[c].notna().any() else "n/a"
        v = lambda c: " / ".join(f"{(g[c] == x).mean():.3f}" for x in ("PASS", "FAIL", "UNRESOLVED"))
        L.append(f"| {sc} | {rej('A_P1_p')} | {rej('A_P1R_p')} | {v('A_P1')} | {v('A_P1R')} | {g.n_valid_P1R.mean():.2f} |")
    rate = lambda sc, c: (r[r.scenario == sc][c].dropna() < 0.05).mean()
    c1 = all(rate(sc, "A_P1R_p") <= 0.07 for sc in ("N0", "N3", "N6", "H1"))
    c2 = (r[r.scenario == "H1"].A_P1R == "PASS").mean() <= 0.05
    c3 = (r[r.scenario == "B"].A_P1R == "PASS").mean() >= 0.80
    L += ["", f"Acceptance: null ≤ 0.07 in N0/N3/N6/H1: {c1}; H1 false PASS ≤ 0.05: {c2}; B PASS ≥ 0.80: {c3} → "
          + ("**P1R ADOPTED**" if (c1 and c2 and c3) else "**P1R NOT adopted; P1 kept, H1 documented as unrepaired risk**"), ""]

    L += ["## R-P — interval calibration (G1-P, ΔMAE vs C1)", "",
          "| Scenario | truth (MC mean) | " + " | ".join(f"{k} coverage" for k in INTERVALS) + " | " +
          " | ".join(f"{k} PASS/FAIL/UNRES" for k in INTERVALS) + " |",
          "| --- | --- | " + " | ".join("---" for _ in INTERVALS) + " | " + " | ".join("---" for _ in INTERVALS) + " |"]
    cov = {k: {} for k in INTERVALS}
    for sc in ORDER:
        g = r[(r.scenario == sc)].dropna(subset=["P1_lo"])
        truth = g.P1.mean()
        cells_c, cells_v = [], []
        for k, (lo, hi, verdict) in INTERVALS.items():
            hit = ((g[lo] <= truth) & (truth <= g[hi]))
            cov[k][sc] = hit.mean()
            cells_c.append(fmt(hit.sum(), len(g)))
            gv = r[r.scenario == sc][verdict]
            cells_v.append(" / ".join(f"{(gv == x).mean():.3f}" for x in ("PASS", "FAIL", "UNRESOLVED")))
        L.append(f"| {sc} | {truth:.3f} | " + " | ".join(cells_c) + " | " + " | ".join(cells_v) + " |")

    ok = [k for k in INTERVALS if all(v >= 0.94 for v in cov[k].values())]
    if ok:
        spass = {k: (r[r.scenario == "S"][INTERVALS[k][2]] == "PASS").mean() for k in ok}
        chosen = min(ok, key=lambda k: (max(cov[k].values()), -spass[k]))
        why = f"qualifying (coverage ≥ 0.94 everywhere): {ok}; max coverage { {k: round(max(cov[k].values()), 3) for k in ok} }"
    else:
        chosen = max(INTERVALS, key=lambda k: min(cov[k].values()))
        why = f"none reaches 0.94 everywhere; highest minimum coverage = {chosen} ({min(cov[chosen].values()):.3f})"
    L += ["", f"Selection: {why} → **{chosen}**", ""]
    fp = {sc: (r[r.scenario == sc][INTERVALS[chosen][2]] == "PASS").mean() for sc in ("N0", "N3", "N6", "H1", "H2", "H3")}
    L.append(f"False PASS with {chosen}: { {k: round(v, 3) for k, v in fp.items()} }")
    L.append(f"PASS with {chosen}: " + ", ".join(f"{sc} {(r[r.scenario == sc][INTERVALS[chosen][2]] == 'PASS').mean():.3f}" for sc in ("W", "B", "M", "S")))
    print("\n".join(L))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "runs/g1/s0b/replicates.csv")
