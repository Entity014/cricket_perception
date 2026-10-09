# Design: Robustness Module (Mic + Temperature) for Acoustic Growth-Stage Classifier

Status: approved by user 2026-09-09; §3/§4 revised 2026-09-09; **revised 2026-10-09** — species generalization and continual pretraining removed, temperature compensation added (see [Revision history](#revision-history)).
Context: application paper (EUSIPCO 2027) on acoustic-only cricket growth-stage classification. Objectives and RQs: [docs/objectives.md](../../objectives.md). Literature: [docs/literature_review.md](../../literature_review.md).

## Problem

The classifier must give results driven by the crickets' sound, not by recording conditions. Two condition axes are in scope:

1. **Microphone / deployment variability** — different mic models, per-unit hardware variance (same ESP32 + mic BOM), and different pond acoustics.
2. **Temperature** — crickets are ectotherms; temperature shifts both temporal and spectral song features (E1: in *P. guttiventris* syllable rate ≈ +2.0 %/°C, carrier frequency ≈ +1.0 %/°C, linear over 24–33 °C). Because the farm is organised as 1 pond = 1 stage, any temperature difference between ponds would otherwise be confounded with stage (RQ4).

Constraint: ESP32 firmware sends raw WAV to a server/PC — no on-device inference.

## Current pipeline (baseline)

```
raw audio (ESP32 → server/PC, WAV)
  → audio_utils.py (load/trim/resample)
  → features.py (hand-crafted 53-dim: MFCC mean/std, spectral, chroma, ZCR, RMS, ACI)
  → classifier.py (SongTypeClassifier — lightweight, <10ms CPU inference)
```

`classifier.py` still targets `SONG_TYPES`; it is renamed toward growth stage only once the farm's stage taxonomy is confirmed (see [[project-growth-stage-pivot]]).

## Design

### 1. Mic-robustness normalization (before feature extraction)

- Per-clip loudness normalization (RMS or LUFS-style) to remove gain differences between mic units/models.
- High-pass filter to remove DC offset / low-frequency hum.
- New function in `audio_utils.py`: `normalize_clip(y, sr) -> y_normalized`, applied identically at train and inference time.

### 2. Mic-simulation augmentation (extends `augmentation.py`, training only)

- Random gain jitter (unit-to-unit sensitivity).
- Random EQ / band-pass from a small bank of approximate mic frequency-response curves (cross-model variability).
- Noise-floor injection at varying SNR (fans, distance, pond acoustics).

New functions must compose with the existing augmentation pipeline.

### 3. Representation: frozen Perch 2.0 + lightweight head, vs MFCC baseline (RQ3)

- **Main:** frozen **Perch 2.0** embeddings → linear probe or small MLP head trained on the farm's labelled stage data.
- **Baseline:** existing 53-dim handcrafted features (`features.py`) → same head family.
- Both are evaluated under identical pond-grouped splits.

Rationale (revised 2026-10-09, after reading PULSE in full): the earlier "PULSE beats Perch ~3×" figure (macro F1 0.21 vs 0.07) compared against Perch used **zero-shot**. Our setting trains a head on local labels, which matches PULSE's "probe Perch" condition — there the insect specialist gains only 0.009 F1 (0.338 vs 0.329, no CIs). Continual pretraining is therefore not worth its cost for this paper.

### 4. Temperature compensation (new, RQ4)

Per-feature linear correction to a reference temperature T_ref (default 25 °C):

```text
f_comp = f − b_f · (T − T_ref)
```

- **Which features:** interpretable acoustic features whose temperature slope is significant — at least syllable/pulse rate and carrier frequency. Perch embeddings are not compensated directly; instead, H4b is tested by checking whether predictions depend on temperature with vs without compensated features available.
- **Estimating b_f:** mixed model `f ~ T + (1 | group)`. For farm data, `group` = pond and the slope comes from **within-pond diurnal temperature variation**, so stage and temperature are not confounded. Public data (*P. guttiventris*, E1) is used only to develop and test the method — slopes are species-specific and are re-estimated on the farm species.
- **Model form:** linear by default; compare against quadratic and log-linear (Q10) fits and keep linear unless curvature is significant.
- **Extrapolation guard:** compensation is valid within the calibration temperature range, extended by at most 2 °C at each end. Outside that, the clip is flagged as out-of-range rather than corrected.
- **Inputs:** temperature comes from the DHT22 log matched to each clip's timestamp. Temperature is used only for compensation and confound analysis — never as a classifier input.
- **Location:** new module `src/cricket_perception/temperature.py` — `fit_slopes(df, features, group) -> Slopes`, `compensate(df, slopes, t_ref) -> df` (adds out-of-range flag).

### 5. Model flow

```mermaid
flowchart TD
    subgraph Calibration -- once per species / farm
        T1[Features + DHT22 temperature\nper clip, grouped by pond] --> T2[fit_slopes\nmixed model f ~ T + 1 per pond]
        T2 --> T3[Per-feature slopes b_f\n+ valid temperature range]
    end

    subgraph Training -- farm labelled data, pond-grouped CV
        E[Raw WAV] --> F[normalize_clip\nloudness norm + high-pass]
        F --> G[Mic-simulation augmentation\ntraining only]
        G --> H1[Perch 2.0 frozen\nembedding]
        G --> H2[Handcrafted features]
        H2 --> C[compensate\nto T_ref using b_f]
        T3 --> C
        H1 --> I[Classifier head\nlinear / small MLP]
        C --> I
        I --> J[Growth-stage prediction]
    end
```

Inference path (no augmentation): `Raw WAV → normalize_clip → features/embedding → compensate (if in range) → head → prediction`.

### 6. Testing

- `normalize_clip`: silence input, near-full-scale input, very short clips.
- Augmentation functions: output shape/dtype preserved; deterministic under a fixed seed.
- `temperature.py`:
  - recovers a known slope from synthetic data with a random intercept per group;
  - compensation is the identity at T = T_ref;
  - clips outside the calibrated range ± 2 °C are flagged, not corrected.
- Integration: embedding/features + head round-trip on a small synthetic labelled set, matching the existing `SongTypeClassifier.save/load/predict` contract.

## Out of scope

- **Species generalization** (removed 2026-10-09): no other-species stage labels exist, and the former silhouette-score proxy measured species separability rather than stage transfer. Moved to future work; it becomes testable only with stage-labelled data from a second species (e.g. *Acheta domesticus*) via leave-one-species-out evaluation.
- **Continual pretraining of Perch 2.0 on insect corpora** (removed 2026-10-09; see §3 rationale).
- Fine-tuning the backbone on farm data — Perch stays frozen.
- Temperature or humidity as classifier inputs.
- On-device (ESP32) inference and distillation to an edge model.
- Growth-stage label collection / taxonomy confirmation (blocked on farm visit).

## Open questions for implementation time

- Whether handcrafted features are concatenated with the Perch embedding in the main model, or kept as a separate baseline only.
- Exact syllable-rate estimator for farm soundscapes (many overlapping callers) — E1's envelope autocorrelation worked on single-individual recordings and was quantised to 1 ms.
- Humidity: logged and explored only; add compensation only if farm data shows a significant within-pond effect.

## Revision history

- **2026-09-09** — initial design: mic normalization + augmentation; species generalization via Perch 2.0 + PULSE-style continual pretraining, evaluated by silhouette score on InsectSet459.
- **2026-10-09** — dropped species generalization and continual pretraining (PULSE full read: gain over a Perch linear probe is 0.009 F1); representation is frozen Perch 2.0 + head vs MFCC; added temperature compensation (§4) based on E1. Title changed from "Mic + Species" to "Mic + Temperature".
