# System Tasks

Every component the paper pipeline needs, its status, and which research question it serves.
Design details: [robustness spec](superpowers/specs/2026-09-09-domain-generalization-design.md). RQs: [objectives.md](objectives.md).

## Pipeline

```mermaid
flowchart TD
    subgraph DATA
        T1[T1 Dataset adapters → manifest<br/>path, label, group, temp, time]
        T2[T2 QC + temperature join<br/>clipping, silence, voice notes]
    end
    subgraph PREPROCESS
        T3[T3 Segment + normalize_clip]
        T4[T4 Mic-sim augmentation<br/>train only]
    end
    subgraph REPRESENT
        T5[T5 Handcrafted features<br/>53-dim]
        T6[T6 Perch 2.0 frozen<br/>embedding + cache]
        T7[T7 Song parameters<br/>syllable rate, carrier]
    end
    subgraph TEMPERATURE
        T8[T8 fit_slopes per pond<br/>compensate → T_ref]
    end
    subgraph MODEL
        T9[T9 Classifier head<br/>linear / small MLP]
    end
    subgraph EVALUATE
        T10[T10 Pond-grouped CV<br/>macro-F1 + group CI, confusion matrix]
        T11[T11 Confound checks<br/>grouped vs ungrouped, prediction ~ temp]
    end
    subgraph INFRA
        T12[T12 run_experiment.py + configs → runs/]
        T13[T13 make_figures.py → paper/]
    end

    T1 --> T2 --> T3 --> T4
    T4 --> T5 & T6 & T7
    T7 --> T8
    T5 & T6 & T8 --> T9
    T9 --> T10 --> T11
    T10 & T11 --> T12 --> T13
```

## Task list

Status: ✅ exists · 🟡 partial · 🆕 new

| Task | What | Status | Code | Serves |
| --- | --- | --- | --- | --- |
| T1 | Dataset adapters producing one manifest format (`path, label, group, temp, time`) for InsectSet32, *P. guttiventris*, farm | 🆕 | `datasets.py` | all |
| T2 | QC (clipping, silence, voice-note trim) and DHT22 temperature join by timestamp | 🆕 | `datasets.py` | RQ4 |
| T3 | Segmentation + `normalize_clip` (loudness, high-pass) | 🟡 segmentation exists | `audio_utils.py` | all |
| T4 | Mic-simulation augmentation: gain jitter, EQ bank, noise floor | 🟡 base exists | `augmentation.py` | RQ1 |
| T5 | Handcrafted 53-dim features | ✅ | `features.py` | RQ3 baseline |
| T6 | Perch 2.0 embeddings, frozen, cached to disk | 🆕 | `embedding.py` | RQ3 |
| T7 | Song parameters (syllable rate, carrier frequency) | 🟡 E1 prototype, single-caller only | `song_params.py` | RQ2, RQ4 |
| T8 | Temperature `fit_slopes` / `compensate` with ±2 °C extrapolation guard | 🆕 spec ready | `temperature.py` | RQ4 |
| T9 | Classifier head (linear / small MLP); later renamed `GrowthStageClassifier` | 🟡 `SongTypeClassifier` to adapt | `classifier.py` | RQ1–3 |
| T10 | Pond-grouped CV, macro-F1 with group-level bootstrap CI, per-stage confusion matrix | 🆕 | `evaluation.py` | RQ1–3 |
| T11 | Confound checks: grouped vs ungrouped gap, prediction dependence on temperature, temperature balance across stages | 🆕 | `evaluation.py` | RQ1, RQ4 |
| T12 | `run_experiment.py` + `configs/*.yaml` → `runs/<id>/` (config, seed, git hash) | 🆕 | `scripts/` | all |
| T13 | `make_figures.py` → `paper/figures`, `paper/tables` | 🆕 | `scripts/` | all |

Module names in the Code column are proposed, not final.

## Order of work

| Can start now (public data) | Waits for farm data |
| --- | --- |
| T1 → T3 → T5 / T6 → T9 → T10 → T12, end-to-end on InsectSet32 | T2 (DHT22 join, farm QC) |
| T7, T8 developed and tested on *P. guttiventris* (E1) | T7 validated on multi-caller pond soundscapes |
| T4, T13 | T11 (needs ponds and temperature logs) |

## Not part of the paper pipeline

Kept in the repo but out of scope: `behavior.py` (hunger / mortality alerts), `realtime.py`, `clustering.py`, and `hardware/firmware/`.
