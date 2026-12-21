# Experiments

Log of every experiment that could end up in the paper. One entry per experiment;
the claim → evidence table at the bottom is what the paper text is checked against.

Status: **KEEP** (in paper) · **REJECT** (tested, dropped) · **CLOSED** (line of work stopped) · **RUNNING**

## Entries

### E0 — Unsupervised behavior clustering (UMAP + HDBSCAN) — CLOSED

- **Question:** can unsupervised clusters of farm soundscape stand in for behavior labels?
- **Setup:** InsectSet32 Orthoptera subset, 53-dim handcrafted features, notebooks 01–07.
- **Outputs:** `runs/legacy_unsupervised/` (local only).
- **Decision:** superseded by supervised growth-stage classification once expert labels became available.

### E1 — Temperature effect on calling-song features (public data) — KEEP (exploratory)

- **Question:** does temperature shift syllable rate and carrier frequency, and is the relationship linear over a farm-like range?
- **Data:** *Plebeiogryllus guttiventris* acoustic dataset (Zenodo 10.5281/zenodo.20596911, CC BY 4.0) — 130 recordings, 47 individuals, 24.3–32.7 °C; 3 conflicting duplicate names and 3 unmatched files dropped; first 10 s skipped (voice note).
- **Method:** per recording, carrier = Welch PSD peak in 2–12 kHz; syllable period = envelope-autocorrelation peak in 10–100 ms (1 ms resolution). Mixed model `feature ~ temp + (1 | individual)`, linear vs quadratic.
- **Result:** syllable rate +0.46 Hz/°C (95 % CI 0.36–0.56, ≈2.0 %/°C); carrier +59 Hz/°C (CI 39–78, ≈1.0 %/°C). Within-individual slopes agree. Quadratic terms n.s. (p = 0.84, 0.19) → linear within range; extrapolate at most ~2 °C beyond.
- **Caveats:** throwaway spike scripts (not in repo); syllable period quantised to 1 ms. Contradicts the *G. firmus* report of temperature-independent carrier frequency → slopes are species-specific and must be re-estimated on farm data.
- **Used in paper:** motivation for temperature compensation (RQ4, H4a).

<!-- Template:
### E<n> — <title> — <status>

- **Hypothesis:**
- **Config:** configs/<name>.yaml (seed …)
- **Run:** runs/<id>/
- **Metric / gate:** fixed before running
- **Result:**
- **Used in paper:** Table / Fig.
-->

## Claim → evidence

| Claim (paper section) | Experiment | Run | Figure / table |
|---|---|---|---|
| | | | |
