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
