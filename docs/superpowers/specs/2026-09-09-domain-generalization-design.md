# Design: Domain Generalization Module (Mic + Species) for Acoustic Growth-Stage Classifier

Status: approved by user 2026-09-09
Context: research paper (not thesis) on acoustic-only cricket growth-stage classification. See [docs/literature_review.md](../../literature_review.md).

## Problem

The classifier must generalize along two axes:
1. **Microphone/deployment variability** — different mic models/brands, per-unit hardware variance (same ESP32+mic BOM), and different pond/deployment acoustic environments.
2. **Species** — the farm raises a single, still-unidentified cricket species. No other-species labeled data will be collected during this project. Generalization to other species must be achieved without labeled data from them (zero/few-shot), and evaluated only indirectly.

Constraint confirmed with user: ESP32 firmware sends raw WAV audio to a server/PC — no on-device feature extraction or inference is required. This rules out on-device deployment concerns as a design constraint for this module.

## Current pipeline (baseline)

```
raw audio (ESP32 → server/PC, WAV)
  → audio_utils.py (load/trim/resample)
  → features.py (hand-crafted 53-dim: MFCC mean/std, spectral, chroma, ZCR, RMS, ACI)
  → classifier.py (SongTypeClassifier — lightweight, <10ms CPU inference)
```

`classifier.py` currently targets `SONG_TYPES` (behavior), not growth stage — per [[project-growth-stage-pivot]] memory, stage taxonomy is unconfirmed and no labeled dataset exists yet. This design doc scopes the *representation/generalization* layer that the future `GrowthStageClassifier` will sit on top of; it does not itself implement growth-stage label collection.

## Design

### 1. Mic-robustness normalization (new stage, before feature extraction)

Inserted between `audio_utils.py` output and feature extraction:
- Per-clip loudness normalization (RMS or LUFS-style) to remove gain differences between mic units/models.
- High-pass filter to remove DC offset / low-frequency hum introduced by hardware differences.
- Implemented as a new function in `audio_utils.py` (e.g. `normalize_clip(y, sr) -> y_normalized`), applied uniformly at train and inference time.

### 2. Mic-simulation augmentation (extends existing `augmentation.py`)

At training time only, extend the existing augmentation pipeline with:
- Random gain jitter (simulates unit-to-unit sensitivity variance).
- Random EQ/bandpass filtering drawn from a small bank of approximate mic frequency-response curves (simulates cross-model/brand variability).
- Synthetic noise-floor injection at varying SNR (simulates deployment-environment differences: fan noise, DHT sensor activity, distance from source).

This directly extends `augmentation.py`; no new module needed. New augmentation functions must compose with existing ones (audio augmentation module already integrates into the analysis pipeline per prior commits).

### 3. Species generalization: frozen pretrained embedding backbone

Replace hand-crafted MFCC/spectral features with a **frozen pretrained bioacoustic/audio embedding model** as the feature extractor:
- Candidate models to evaluate during implementation: Perch, BirdNET embedding layer, YAMNet, OpenL3. Selection criterion: coverage of invertebrate/insect-range frequencies and embedding dimensionality suitable for a lightweight downstream head. This selection is an implementation-time decision, not fixed here.
- The embedding model is frozen (no fine-tuning of its weights) — only a small classifier head (logistic regression or small MLP) is trained on the farm's single-species labeled data.
- This reuses the existing "lightweight head over precomputed features" shape of `SongTypeClassifier`, changing only the input feature space (embedding vector instead of the current 53-dim hand-crafted vector).

### 4. Evaluation: representation-transfer proxy (no other-species stage labels available)

Since no other-species growth-stage labels exist or will be collected, cross-species generalization cannot be measured directly on the target task. Instead:
- Run the same frozen embedding model over a public multi-species corpus (InsectSet459 — see [docs/references.bib](../../references.bib)).
- Compute cluster separability (e.g. silhouette score) between species in embedding space.
- Report this as indirect evidence that the embedding space encodes acoustically meaningful structure beyond the farm's single species, supporting (not proving) cross-species transfer — this framing must be stated explicitly as a limitation in the paper, not overstated as validated generalization.

### 5. Testing

- Unit tests for `normalize_clip`: silence input, clipping/near-full-scale input, very short clips.
- Unit tests for new augmentation functions: output shape/dtype preserved, deterministic given a fixed seed.
- Integration test: embedding extractor + classifier head round-trip (train on synthetic small labeled set → predict → matches existing `SongTypeClassifier.save/load/predict` interface contract).
- Evaluation script test: silhouette-score computation runs end-to-end on a small sample subset of InsectSet459 (not the full corpus, to keep tests fast).

## Out of scope

- Growth-stage label collection / taxonomy confirmation (tracked separately, blocked on farm visit).
- On-device (ESP32) inference — confirmed unnecessary since firmware ships raw audio to server/PC.
- Fine-tuning the pretrained embedding backbone itself (kept frozen to avoid overfitting to the single available species/deployment).
- Knowledge distillation to an edge-deployable model (noted as future work only, per prior discussion — not needed since inference runs server-side).

## Open questions for implementation time

- Final choice of pretrained embedding model (Perch vs BirdNET vs YAMNet vs OpenL3) — needs a quick empirical comparison on a small sample of the farm's own recordings once available.
- Whether `features.py`'s existing hand-crafted features should be kept as an optional fallback/ensemble input alongside the embedding, or fully replaced.
