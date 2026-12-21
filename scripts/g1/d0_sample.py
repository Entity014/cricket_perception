"""G1-D0 development sample: 100 non-cohort recordings, stratified by method × native sample-rate bin, seed 0.
Metadata only; writes the sampled XC IDs before any audio is downloaded.

Pool rules (fixed before download, outcome-blind):
- species not in the G1 primary cohort; not excluded in G0
- method field or studio; native sample rate >= 44.1 kHz (every cohort recording is)
- at most 3 recordings per species, for diversity of song types
Strata: method × rate bin {44.1–48 kHz, 64–96 kHz, > 96 kHz}; 100 split as evenly as possible.
"""
import numpy as np
import pandas as pd

d = pd.read_csv("runs/g0/sessions.csv", low_memory=False)
e = pd.read_csv("runs/g0/eligibility_primary_60min_1km.csv")
cohort = set(e[e.eligible].species)
pool = d[d.excluded.isna() & ~d.species_name.isin(cohort) & d.method.isin(["field recording", "studio recording"])].copy()
pool["smp"] = pd.to_numeric(pool.smp, errors="coerce")
pool = pool[pool.smp >= 44100]
pool["rate_bin"] = pd.cut(pool.smp, [44099, 48000, 96000, np.inf], labels=["44.1-48k", "64-96k", ">96k"])
rng = np.random.default_rng(0)
pool = pool.iloc[rng.permutation(len(pool))]          # seed-0 random order, then greedy fill
strata = pool.groupby(["method", "rate_bin"], observed=True)
keys = sorted(strata.groups)
quota = {k: 100 // len(keys) + (i < 100 % len(keys)) for i, k in enumerate(keys)}
per_species, chosen = {}, []
for k in keys:
    taken = 0
    for _, r in strata.get_group(k).iterrows():
        if taken == quota[k]:
            break
        if per_species.get(r.species_name, 0) >= 3:
            continue
        per_species[r.species_name] = per_species.get(r.species_name, 0) + 1
        chosen.append(r)
        taken += 1
out = pd.DataFrame(chosen)[["xc_id", "species_name", "contributor", "method", "smp", "rate_bin", "dvc"]]
out.sort_values(["method", "rate_bin", "xc_id"]).to_csv("configs/g1_d0_sample.csv", index=False)
print(out.groupby(["method", "rate_bin"], observed=True).size().to_string())
print(f"{len(out)} recordings, {out.species_name.nunique()} species, {out.contributor.nunique()} recorders")
