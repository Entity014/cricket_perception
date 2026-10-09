# Objectives, Research Questions and Hypotheses

Phase A4–A5 of [research_flow.md](research_flow.md). Paper type: **application** (target EUSIPCO 2027).
Numeric PASS/FAIL gates for each hypothesis are fixed in Phase B6 (success criteria), before any farm data is analysed.

## Main objective

Develop and evaluate an **acoustic-only** method for classifying the growth stage of crickets in a
commercial farm, and show that its performance comes from the crickets' sound rather than from
recording conditions (pond, microphone, temperature).

## Specific objectives

1. **O1 — Separability:** determine which of the farm's four growth stages can be distinguished from sound.
2. **O2 — Pipeline:** build a reproducible, dataset-agnostic pipeline (manifest → normalisation → embedding → classifier → grouped evaluation), validated on public data before farm data exists.
3. **O3 — Representation:** compare handcrafted features (MFCC) against a bioacoustic foundation-model embedding (Perch 2.0).
4. **O4 — Confound control:** evaluate on ponds unseen during training, and quantify and compensate the effect of temperature on the acoustic features.

## Research questions and hypotheses

Evaluation unit for every RQ: **pond-grouped** cross-validation — no pond appears in both train and test.

### RQ1 — Feasibility

Can growth stage be classified from pond soundscape audio alone, when tested on unseen ponds?

- **H1:** stage classification performs above chance (4 classes → chance macro-F1 ≈ 0.25), with the confidence interval excluding chance.
- **Falsified if:** pond-grouped performance is indistinguishable from chance, or performance collapses when moving from recording-level to pond-grouped splits (evidence the model learned the pond, not the stage).

### RQ2 — Which stages are separable

Which stages are distinguishable from each other, and which are confused?

- **H2a:** stages without functional stridulatory organs are confused with each other but separable from singing stages. The file (tooth row) appears only after the imaginal moult (Thakare 1969), so nymphs cannot stridulate.
- **H2b:** young adults and mature adults are separable, because calling-song carrier frequency shifts with age after the final moult (≈4.9 → 5.8 kHz over ~2 weeks in *G. bimaculatus*, Miyashita 2017).
- **Dependency:** which farm stages map to "pre-imaginal" vs "adult" is unknown until the farm confirms stage definitions. H2a/H2b are restated against the confirmed stage names before data analysis.

### RQ3 — Representation

Which representation best supports stage classification?

- **H3:** a Perch 2.0 embedding with a lightweight classifier head outperforms the handcrafted 53-dim MFCC/spectral baseline under the same pond-grouped protocol.
- Insect-specific continual pretraining is **not** included: with local labels, PULSE improves on a Perch 2.0 linear probe by only 0.009 macro F1 (see [literature_review.md](literature_review.md) §3).

### RQ4 — Temperature

How much does temperature affect the acoustic features used for staging, and does compensating for it improve classification?

- **H4a:** within-pond temperature variation shifts both temporal and spectral features linearly over the farm's operating range. Prior evidence: in *P. guttiventris*, syllable rate rises ≈2.0 %/°C and carrier frequency ≈1.0 %/°C, linear over 24–33 °C (E1 in [experiments.md](experiments.md)).
- **H4b:** compensating features to a reference temperature reduces the dependence of predictions on temperature and improves young- vs mature-adult discrimination (H2b), since a ±3 °C swing could shift carrier frequency by a magnitude comparable to ~20 % of the age-related drift.
- **Method constraint:** the farm species' temperature slopes are estimated from **diurnal temperature variation within each pond**, so stage and temperature are not confounded. Public-data slopes are used only to develop and test the method.
- Humidity is logged (DHT22) and examined exploratorily; no hypothesis, since its direct acoustic effect at sub-metre range is expected to be negligible.

## Out of scope

- Generalisation to other cricket species (no other-species stage labels exist).
- Temperature or humidity as classifier **inputs** — the classifier is acoustic-only; environmental data is used for compensation and confound analysis only.
- On-device inference, and the behaviour-alert system in `behavior.py`.
- The recording hardware/firmware itself.

## Traceability

| RQ | Objective | Experiments | Primary evidence |
| --- | --- | --- | --- |
| RQ1 | O1, O4 | pond-grouped stage classification | macro-F1 with CI vs chance; grouped vs ungrouped gap |
| RQ2 | O1 | same runs as RQ1 | per-stage confusion matrix |
| RQ3 | O3 | MFCC vs Perch 2.0 under identical splits | paired comparison across folds |
| RQ4 | O4 | E1 (public data); within-pond temperature fit; with vs without compensation | temperature slopes with CI; ablation |
