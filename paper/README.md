# Paper

Target venue: **EUSIPCO 2027** (Darmstadt, 30 Aug – 3 Sep 2027; deadline not yet announced, historically Feb–Mar).
Backup: DCASE 2027 Workshop.

`main.tex` uses `IEEEtran` as a placeholder until the EUSIPCO template is published.

- `figures/`, `tables/` — **generated** by `scripts/make_figures.py` from `runs/`; never edit by hand.
- Bibliography is shared with the literature review: `../docs/references.bib`.

Build:

```bash
cd paper && latexmk -pdf main.tex
```

Needs `IEEEtran.cls` (Debian/Ubuntu: `sudo apt install texlive-publishers`).
