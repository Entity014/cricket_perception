# cricket_perception — working notes

Research code for a conference paper (target: EUSIPCO 2027, see [docs/paper/README.md](docs/paper/README.md))
on acoustic growth-stage classification of farmed crickets.

Work follows [docs/research_flow.md](docs/research_flow.md): freeze hypothesis and PASS/FAIL
criteria before running, and keep every claim traceable to a run.

## Layout rules

- **Two sides:** `perception/` (research code), `hardware/` (recording device), and `docs/` (documents and paper) at the root. Code paths
  below are relative to `perception/`, and commands run from there; `docs/` paths are from the repo root.
- **Library code goes in `src/cricket_perception/`.** Notebooks are for exploration only —
  nothing in the paper may depend on a notebook having been run.
- **Every paper figure/table is generated** by `scripts/make_figures.py` from `runs/` into
  `docs/paper/figures/` and `docs/paper/tables/`. Never hand-edit those outputs.
- **`runs/` is gitignored.** Results must be reproducible from `configs/<name>.yaml` + code.
- **Log every experiment in [docs/experiments.md](docs/experiments.md)**, including rejected ones,
  and fix the metric/gate before running.
- `hardware/firmware/` (at the repo root) is the recording device; it is **not** part of the paper.

## Conventions

- Comments say why, not what.
- Bibliography lives in `docs/references.bib` (repo root) and is shared with the paper.
