# Design: Domain Generalization Module (Mic + Species) for Acoustic Growth-Stage Classifier

Status: approved by user 2026-09-09; §3/§4 revised 2026-09-09 after LR follow-up on embedding backbone choice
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

### 3. Species generalization: Perch 2.0 backbone + self-supervised continual pretraining (revised 2026-09-09)

Revision rationale (see chat / LR follow-up): a literature check on domain-specific vs. general-purpose embeddings showed the gap is not marginal — bioacoustic-pretrained models consistently beat general-purpose audio models (YAMNet, VGGish, AudioMAE) on transfer tasks, and PULSE (a self-supervised Orthoptera specialist) beat a general-purpose Perch baseline by macro F1 0.21 vs 0.07 — nearly 3x. Continued in-domain pretraining on top of an already-bioacoustic model gives only marginal further gains, so the leverage is in going from generic-audio → bioacoustic-specific → insect-specific, not in pretraining indefinitely.

Two-stage backbone, replacing the single frozen off-the-shelf embedding in the original design:

1. **Stage A — general bioacoustic backbone**: start from **Perch 2.0** (supervised bioacoustic foundation model, pretrained on 14,597 species including insects), frozen. This replaces YAMNet/OpenL3/generic-audio candidates entirely — the LR check found no case where a generic-audio model beat a bioacoustic one.
2. **Stage B — insect-specialist continual pretraining**: self-supervised continual pretraining of the Perch 2.0 encoder (PULSE-style) on unlabeled Orthoptera/insect audio — the public corpora **InsectSet459 + InsectSound1000** (see [docs/references.bib](../../references.bib)), plus any unlabeled field recordings the farm accumulates. Produces a specialized encoder, still frozen at classifier-training time.
3. **Classifier head**: a small head (logistic regression or small MLP) trained on the farm's single-species labeled growth-stage data, on top of the Stage B encoder's output. Same "lightweight head over precomputed features" shape as the existing `SongTypeClassifier`.

Stage A+B pretraining happens once, offline, independent of the (still-pending) farm labeled dataset — it can start as soon as InsectSet459/InsectSound1000 are downloaded, without waiting on the farm visit.

### 4. Evaluation: representation-transfer proxy (no other-species stage labels available)

Since no other-species growth-stage labels exist or will be collected, cross-species generalization cannot be measured directly on the target task. Instead:
- Run the same frozen (Stage B) embedding model over a held-out split of the public multi-species corpus (InsectSet459).
- Compute cluster separability (e.g. silhouette score) between species in embedding space.
- Report this **relative to the Stage A-only (Perch 2.0 without continual pretraining) baseline** — i.e. show the Stage B specialization actually improves insect-domain separability, not just report an absolute number. This makes the PULSE-style continual pretraining step falsifiable/justified in the paper rather than assumed.
- Frame explicitly as indirect evidence that the embedding space encodes acoustically meaningful structure beyond the farm's single species, supporting (not proving) cross-species transfer — state this as a limitation, not validated generalization.

### 5. Model flow

```mermaid
flowchart TD
    subgraph Offline pretraining -- runs once, independent of farm data
        A[InsectSet459 + InsectSound1000\nunlabeled multi-species audio] --> B[Perch 2.0\nfrozen bioacoustic backbone]
        B --> C[Self-supervised continual\npretraining, PULSE-style]
        C --> D[Specialized insect encoder\nfrozen after this point]
    end

    subgraph Training -- farm's single-species labeled data
        E[Raw WAV\nESP32 to server/PC] --> F[normalize_clip\nloudness norm + high-pass]
        F --> G[Mic-simulation augmentation\ngain jitter / EQ / noise floor]
        G --> D
        D --> H[Embedding vector]
        H --> I[Classifier head\nlogistic regression / small MLP]
        I --> J[Growth-stage prediction]
    end

    subgraph Evaluation -- proxy for cross-species generalization
        D --> K[Embed held-out InsectSet459 species]
        K --> L[Silhouette score:\nStage B encoder vs Stage A-only baseline]
    end
```

Inference-time path (no augmentation): `Raw WAV → normalize_clip → D (specialized encoder) → classifier head → prediction`.

### 5. Testing

- Unit tests for `normalize_clip`: silence input, clipping/near-full-scale input, very short clips.
- Unit tests for new augmentation functions: output shape/dtype preserved, deterministic given a fixed seed.
- Integration test: embedding extractor + classifier head round-trip (train on synthetic small labeled set → predict → matches existing `SongTypeClassifier.save/load/predict` interface contract).
- Evaluation script test: silhouette-score computation runs end-to-end on a small sample subset of InsectSet459 (not the full corpus, to keep tests fast).

## Out of scope

- Growth-stage label collection / taxonomy confirmation (tracked separately, blocked on farm visit).
- On-device (ESP32) inference — confirmed unnecessary since firmware ships raw audio to server/PC.
- Fine-tuning the Stage B encoder on the farm's own (single-species) labeled data — it stays frozen at classifier-head-training time, to avoid overfitting the backbone itself to one species/deployment. (Stage B *continual pretraining* on public unlabeled multi-species corpora is in scope — see §3; this is a different step from fine-tuning on the farm's labeled set.)
- Knowledge distillation to an edge-deployable model (noted as future work only, per prior discussion — not needed since inference runs server-side).

## Open questions for implementation time

- Exact self-supervised objective/recipe for Stage B continual pretraining (e.g. contrastive vs masked-modeling) — follow PULSE's published method as the starting point, adjust based on compute budget.
- Whether `features.py`'s existing hand-crafted features should be kept as an optional fallback/ensemble input alongside the Stage B embedding, or fully replaced.
- Whether to include the farm's own unlabeled field recordings in Stage B continual pretraining once collected (likely yes, but not required to start Stage B).
