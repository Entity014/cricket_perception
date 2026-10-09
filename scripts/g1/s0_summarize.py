"""Summarise G1-S0 replicates per docs/g1_s0.md: operating characteristics, null calibration,
coverage, and the pre-specified G1-A procedure selection rule."""
import math
import sys

import numpy as np
import pandas as pd

ORDER = ["N0", "N3", "N6", "W", "B", "M", "S", "H1", "H2", "H3"]


def wilson(k, n, z=1.96):
    if n == 0:
        return (np.nan, np.nan)
    p = k / n
    d = 1 + z ** 2 / n
    c = (p + z ** 2 / (2 * n)) / d
    h = z * math.sqrt(p * (1 - p) / n + z ** 2 / (4 * n ** 2)) / d
    return c - h, c + h


def fmt(k, n):
    lo, hi = wilson(k, n)
    return f"{k / n:.3f} [{lo:.3f}, {hi:.3f}]"


def main(path):
    r = pd.read_csv(path)
    lines = ["## Operating characteristics (share of replicates, Wilson 95 % CI)", ""]
    for col, label in [("A_P0", "G1-A / P0"), ("A_P1", "G1-A / P1"), ("A_P2", "G1-A / P2"), ("P", "G1-P")]:
        lines += [f"### {label}", "", "| Scenario | n | PASS | FAIL | UNRESOLVED |", "| --- | --- | --- | --- | --- |"]
        for sc in ORDER:
            g = r[r.scenario == sc]
            n = len(g)
            if n == 0:
                continue
            lines.append(f"| {sc} | {n} | " + " | ".join(fmt((g[col] == v).sum(), n) for v in ("PASS", "FAIL", "UNRESOLVED")) + " |")
        lines.append("")

    lines += ["## Null calibration of the combined G1-A test (rejection rate at α = 0.05)", "",
              "| Scenario | P0 | P1 | P2 |", "| --- | --- | --- | --- |"]
    for sc in ["N0", "N3", "N6", "H1", "H2"]:
        g = r[r.scenario == sc]
        cells = []
        for proc in ("P0", "P1", "P2"):
            pv = g[f"A_{proc}_p"].dropna()
            cells.append(fmt((pv < 0.05).sum(), len(pv)) if len(pv) else "n/a")
        lines.append(f"| {sc} | " + " | ".join(cells) + " |")
    lines.append("")

    lines += ["## G1-P estimates and interval coverage", "",
              "| Scenario | mean P1 (ΔMAE vs C1) | mean P2 (vs C2b) | mean P2a (vs C2a) | coverage of P1 CI | mean CI width | mean evaluable species |",
              "| --- | --- | --- | --- | --- | --- | --- |"]
    for sc in ORDER:
        g = r[r.scenario == sc].dropna(subset=["P1_lo"])
        if g.empty:
            continue
        truth = g.P1.mean()
        cov = ((g.P1_lo <= truth) & (truth <= g.P1_hi)).sum()
        lines.append(f"| {sc} | {g.P1.mean():.3f} | {g.P2.mean():.3f} | {g.P2a.mean():.3f} | {fmt(cov, len(g))} | "
                     f"{(g.P1_hi - g.P1_lo).mean():.3f} | {g.n_evaluable.mean():.2f} |")
    lines.append("")

    # pre-specified selection rule
    ok = {}
    for proc in ("P0", "P1", "P2"):
        rates = []
        for sc in ("N0", "N3", "N6"):
            pv = r[r.scenario == sc][f"A_{proc}_p"].dropna()
            rates.append((pv < 0.05).mean() if len(pv) else np.nan)
        ok[proc] = all(np.isfinite(x) and x <= 0.07 for x in rates)
    qualifying = [p for p in ok if ok[p]]
    lines += ["## Pre-specified G1-A procedure selection", ""]
    if qualifying:
        power = {p: (r[r.scenario == "B"][f"A_{p}"] == "PASS").mean() for p in qualifying}
        chosen = max(qualifying, key=lambda p: power[p])
        lines.append(f"Qualifying (null rejection ≤ 0.07 under N0/N3/N6): {qualifying}. "
                     f"PASS rate in B: { {p: round(v, 3) for p, v in power.items()} }. **Selected: {chosen}.**")
    else:
        lines.append("No candidate qualifies → **G1-A UNRESOLVED by design** (descriptive only).")
    s_pass = (r[r.scenario == "S"].P == "PASS").mean()
    lines.append("")
    lines.append(f"G1-P PASS rate in S = {s_pass:.3f} → " + ("**feasibility-limited**" if s_pass < 0.20 else "not feasibility-limited"))
    false_pass = {sc: (r[r.scenario == sc].P == "PASS").mean() for sc in ["N0", "N3", "N6", "H1", "H2"]}
    risky = [sc for sc, v in false_pass.items() if v > 0.05]
    lines.append(f"G1-P false-PASS rates: { {k: round(v, 3) for k, v in false_pass.items()} }; > 0.05: {risky or 'none'}")
    print("\n".join(lines))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "runs/g1/s0/replicates.csv")
