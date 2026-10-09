# G1 — Biological Signal Validation: Design (DRAFT FOR REVIEW, rev 2)

Status: **DESIGN REVIEW — revision 2** — not frozen, no audio opened. Values marked *PROPOSED* become binding only when this document is set to **CONTRACT FROZEN** in a commit.
Pipeline: `G0 CLOSED (d3f2877) → G1 DESIGN REVIEW → G1 CONTRACT FROZEN → DEV CALIBRATION → AUDIO ACCESS → G1 EXPERIMENT → G1 VERDICT`
Inputs: [g0_audit.md](g0_audit.md) (primary cohort), `runs/g0/sessions.csv`.

Revision 2 (2026-10-09) addresses review round 1: δ split into δ_pred and δ_label (§7); confirmatory features F1 + F4 (§4); C2 split into C2a/C2b (§6.3); field-only kept secondary (§6.4); calibration logging and outcome-blind criteria (§5); blockers B1–B4 (§6.1, §6.4, §7); carrier wording (§4.1).

## 1. Question and hypothesis

Does sound carry information about recorded ambient temperature beyond species and recorder?

**H1:** I(T ; X_acoustic | S, R) > 0, where T = recorded ambient temperature (°C), X_acoustic = acoustic features, S = species, R = recorder.

G1 does not test H1 in full generality. It tests H1 **through a prespecified feature family under a prespecified model class** (§4, §6). A G1 FAIL therefore means "no association for these features under these models", never I(T ; X_acoustic | S, R) = 0. Nothing in G1 is a causal claim.

Two separate verdicts (§7):

- **G1-A — association:** within-recorder association between the confirmatory features and temperature, after nuisance adjustment.
- **G1-P — held-out prediction:** acoustic features predict temperature for recorders never used in fitting.

## 2. Cohort and unit (from G0, fixed)

| Item | Value |
| --- | --- |
| Species | *Decticus albifrons*, *Oecanthus pellucens*, *Phaneroptera nana*, *Platycleis albopunctata*, *Poecilimon affinis*, *Pseudochorthippus parallelus*, *Tettigonia viridissima* |
| Units | 320 species-sessions = **289 unique sessions**, 437 recordings |
| Unit of analysis | species × session (primary session definition, 60 min / 1 km) |
| Target | session mean of recorded ambient temperature (varies within a session in 10 % of sessions) |
| Excluded | A2 recovered recordings, `session_uncertain`, non-cohort species (except as development data, §5) |

Structural fact used in §6.4: a session ID is built from recorder + date + index, so **every session belongs to exactly one recorder**; sessions shared by two cohort species are always within one recorder.

| Species | Sessions | Field / studio | Recorders | Largest recorder share | LORO in-support sessions | Temp SD (°C) |
| --- | --- | --- | --- | --- | --- | --- |
| *D. albifrons* | 35 | 34 / 1 | 10 | 0.49 | 30 | 4.00 |
| *O. pellucens* | 39 | 27 / 12 | 14 | 0.41 | 36 | 3.63 |
| *P. nana* | 56 | 20 / 36 | 10 | 0.39 | 55 | 4.61 |
| *P. albopunctata* | 56 | 49 / 7 | 12 | 0.27 | 51 | 5.34 |
| *P. affinis* | 39 | 11 / 28 | 3 | 0.44 | 34 | 4.62 |
| *P. parallelus* | 38 | 36 / 2 | 13 | 0.32 | 34 | 5.45 |
| *T. viridissima* | 57 | 51 / 6 | 19 | 0.32 | 54 | 6.42 |

## 3. Standard front end

Native sample rates range from 44.1 kHz to 384 kHz and are tied to equipment.

- Decode → mono → **resample to 44.1 kHz** → analysis band **1–20 kHz** (*PROPOSED*, may be revised only in calibration, §5).
- At most the first **120 s** per recording, in 5 s windows (*PROPOSED*, calibration-revisable).
- Secondary full-band carrier (up to 0.45 × native rate) only for native rate ≥ 96 kHz, reported separately.

Resampling equalises the rate, not the recording chain: microphone frequency response and other chain artefacts remain. That residual is what control C2b (§6.3) probes.

## 4. Features (closed list)

Frames: 50 ms, hop 25 ms, in the analysis band. **Signal frames** = top 20 % by band energy per recording; **background frames** = bottom 20 %.

| ID | Feature | Definition | Role |
| --- | --- | --- | --- |
| F1 | Rhythm rate (Hz) | 1 / lag of the highest autocorrelation peak, lag 5–500 ms, of the band-limited Hilbert envelope (smoothed, downsampled to 1 kHz) | **confirmatory** |
| F4 | Dominant spectral peak (kHz) | peak of the mean power spectrum of signal frames (Welch, 8192-point) | **confirmatory** |
| F2 | Modulation peak (Hz) | maximum of the envelope modulation spectrum, 1–100 Hz | secondary |
| F3 | Modulation centroid (Hz) | centroid of the envelope modulation spectrum, 1–100 Hz | secondary |
| F5 | Spectral centroid (kHz) | centroid of the mean power spectrum of signal frames | secondary |
| F6 | MFCC | 20 coefficients, mean and SD over signal frames (40 values) | secondary model only |

F2 is kept because it may carry information in songs without a clear period, where F1 is unreliable; it is secondary because F1 and F2 both measure periodicity. This assignment is fixed now and is not revisited after cohort audio is decoded.

- **Confirmatory model:** F1 + F4.
- **Secondary models:** F1–F5 (all interpretable); F6 (MFCC).
- Perch 2.0 and learned representations: out of scope (R1/R2).

Aggregation: per 5 s window → median per recording → mean per session over recordings that pass the gate.

### 4.1 Signal-quality gate (per recording, per feature)

| Check | *PROPOSED* rule | Applies to |
| --- | --- | --- |
| Band SNR | signal-frame vs background-frame energy ≥ 10 dB | all |
| Rhythm clarity | autocorrelation peak height ≥ 0.2 | F1 |
| Peak prominence | ≥ 6 dB above the band's median spectral level | F4 |
| Band edge | F4 not within 0.5 kHz of either band edge | F4 |
| Window consistency | across 5 s windows: IQR / median ≤ 5 % for F4, ≤ 10 % for F1 | F1, F4 |

F4 is the **dominant spectral peak**, not a verified fundamental or carrier. Window consistency stops the peak from jumping between components across windows, but it cannot detect a harmonic that is chosen consistently. Results are interpreted as properties of the dominant peak.

A failing recording contributes nothing to that feature. A species with > 30 % of sessions missing a confirmatory feature is **quality-limited**: excluded from macro estimands, still reported.

## 5. Development calibration

- **Data:** stratified sample of 100 recordings from non-cohort species, balanced across field/studio and native sample rate, seed 0, from the 4,349 non-cohort recordings.
- **Adjustable:** band limits, 120 s cap, window length, gate thresholds in §4.1. Nothing else.
- **Allowed criteria (outcome-blind):** gate pass rate; within-recording window-to-window stability of F1/F4; agreement of F1/F4 with visual inspection of spectrogram and envelope on a fixed subset of 20 recordings; failure modes found (clipping, voice notes, noise peaks).
- **Forbidden:** any use of temperature in development data, including correlation, model fit or error, when choosing a configuration.
- **Log:** every candidate configuration tried, its criterion values and the reason for the final choice, committed to `runs/g1/calibration_log.md` and summarised in this document at freeze.
- Cohort audio is never decoded before the frozen thresholds and `runs/g1/folds.csv` are committed.

## 6. Analyses

### 6.1 G1-A — association (within-recorder)

Per species, on the **matched complete-case subset** — sessions with both F1 and F4 passing the gate — so that M0 and M1 are fitted on identical observations:

- **M0 (nuisance):** T ~ recorder (fixed effect) + method + sin/cos(day-of-year) + sin/cos(time-of-day)
- **M1:** M0 + F1 + F4

**Test — Freedman–Lane residual permutation:**

1. Fit M0; keep fitted values T̂₀ and residuals e₀.
2. For each permutation, permute e₀ **within recorder blocks** and form `T_perm = T̂₀ + e₀_perm`.
3. Refit M0 and M1 on `T_perm`; record the partial F for {F1, F4}.
4. Per-species p = share of permuted F ≥ observed F; 10,000 permutations, seed 0.

Exchangeability assumption: within a recorder, nuisance-adjusted residuals are exchangeable.

**Temporal-dependence check (*PROPOSED*):** within each recorder, order residuals by date and time and compute lag-1 autocorrelation pooled over recorders. If |r₁| > 0.3, switch to **block permutation**, with blocks = recorder × month, permuting whole blocks of residuals. If a species then has fewer than 5 blocks, its G1-A is UNRESOLVED.

**Combined statistic:** sum of per-species partial F, with each species permuted independently. Sessions shared between species make per-species statistics mildly dependent. **Sensitivity (de-duplicated):** each shared session is kept only in the species with fewer sessions (ties broken alphabetically) and the test is repeated.

**Effect sizes:** per species, F1 ~ T + nuisance + recorder FE and F4 ~ T + nuisance + recorder FE, giving slopes in %/°C relative to the species mean. These are pooled across species by random-effects meta-analysis (DerSimonian–Laird).

**Equivalence (TOST):** margin ±0.5 %/°C for each of F1 and F4, tested on the pooled slope with α = 0.05 per side (equivalently, the 90 % CI lies inside the margin).

- F1: temporal song parameters in ectotherm Orthoptera typically change by a few %/°C (E1: 2.0 %/°C), so ±0.5 %/°C means less than a quarter of that.
- F4: published effects range from ≈ 0 (*G. firmus*) to ≈ 1 %/°C (E1), so ±0.5 %/°C separates "no meaningful shift" from an E1-sized shift.

**Missingness report:** per feature and species, the share failing the gate, and the temperature mean and SD of included vs excluded sessions (standardised mean difference). An SMD > 0.25 is flagged as possible selection bias.

**Confounder notes:** time-of-day exists for every primary session. Day-of-year does not remove site, habitat or weather effects. Latitude is a field-only context variable (studio coordinates mark collection sites).

### 6.2 G1-P — held-out prediction

- **Split:** leave-one-recorder-out (LORO) within each species; folds fixed from metadata in `runs/g1/folds.csv` at freeze.
- **Model:** ridge on standardised features. Scaler and α are fitted on training recorders only, with α chosen by inner LORO over {0.01, 0.1, 1, 10, 100}. The held-out recorder contributes nothing to fitting.
- **Common evaluation set:** a held-out session is evaluated only if it has all confirmatory features and its temperature lies inside the training recorders' range. **The acoustic model and every control are scored on this identical set**, so all ΔMAE are paired. Out-of-support sessions are reported separately as extrapolation.
- **Secondary split:** session-disjoint 5-fold within species. It describes within-recorder predictability and is never used for the verdict.

### 6.3 Controls (same folds, same evaluation set)

| Control | Inputs | Role |
| --- | --- | --- |
| C1 train-mean | none | species temperature prior |
| C2a context | method, sin/cos(day-of-year), sin/cos(time-of-day), latitude (field only; studio coded as missing with an indicator) | context shortcut |
| C2b context + equipment | C2a + log₂(native sample rate) + device category (`dvc` values with ≥ 5 training sessions, else "other") | stronger shortcut control: equipment and recording chain |
| C3 permutation | confirmatory model refitted with T permuted within training-fold recorder blocks (1,000 permutations) | null distribution under recorder structure |

Recorder identity is never an input. Unseen device categories at test time map to "other". C2a and C2b are negative controls, not causal evidence.

**Secondary contrast:** incremental value, (C2b + F1 + F4) vs C2b, which asks whether acoustic features add information beyond the strongest shortcut set.

### 6.4 Estimands and inference

- **Primary contrasts (confirmatory model, LORO, common evaluation set):**
  - P1: ΔMAE vs C1 = MAE(C1) − MAE(acoustic)
  - P2: ΔMAE vs C2b = MAE(C2b) − MAE(acoustic)
- **Aggregation:** macro-average over evaluable species. Evaluable means ≥ 3 LORO folds, ≥ 20 sessions in the common evaluation set, and not quality-limited.
- **Uncertainty — recorder-cluster bootstrap on out-of-fold predictions:** resample **recorders** (globally, across species) with replacement, 2,000 replicates, seed 0. A drawn recorder brings all its out-of-fold predictions for every species, so shared sessions and cross-species recorder overlap stay intact, then the macro ΔMAE is recomputed. No multiway clustering is needed, since no session spans recorders (§2).
- **Interpretation limit:** this bootstrap resamples fixed out-of-fold predictions. It quantifies uncertainty in the observed cross-validated performance, not the variability from retraining on a new sample of recorders.
- **Secondary:** ΔMAE vs C2a; incremental contrast; MAE, RMSE and bias per species; F1–F5 and MFCC models; extrapolation set.
- **Field-only (secondary):** the same analyses restricted to field sessions. A species not evaluable on field data alone is reported **NOT EVALUABLE**, never FAIL. The primary cohort stays at 7 species.

## 7. Decision rules (*PROPOSED*)

- **δ_pred = 1.0 °C** — minimum practically meaningful improvement over C1. Provisional research margin; not derived from a deployment tolerance.
- **δ_label** — label resolution (±0.5 °C rounding bound plus unquantified measurement and reporting error). Discussed under uncertainty only; never a decision threshold.

**G1-A** (confirmatory family F1 + F4, linear model)

| Verdict | Rule |
| --- | --- |
| PASS | combined Freedman–Lane p < 0.05, **and** the pooled slope of F1 or F4 has a 95 % CI excluding 0 |
| FAIL | TOST establishes equivalence within ±0.5 %/°C for **both** F1 and F4 |
| UNRESOLVED | otherwise; or fewer than 4 species with a valid test (§6.1 block rule) |

**G1-P** (confirmatory model, LORO)

| Verdict | Rule |
| --- | --- |
| PASS | P1: 95 % CI lower bound > δ_pred, **and** P2: 95 % CI lower bound > 0, **and** the acoustic model beats ≥ 95 % of C3 permutations on macro MAE |
| FAIL | P1: 95 % CI upper bound < δ_pred |
| UNRESOLVED | otherwise; or fewer than 4 evaluable species |

Notes:

- PASS requires confidence that the improvement over C1 **exceeds** δ_pred, not merely that it is positive.
- Beating C1 but not C2b means acoustic information cannot be separated from context and equipment shortcuts. That yields UNRESOLVED, not PASS.
- Secondary models (F1–F5, MFCC) and the field-only analysis cannot change a G1-A or G1-P verdict.

## 8. Freeze rules

- After freeze, §3–§7 change only through labelled post-hoc amendments, which are reported separately and cannot alter the verdict.
- §5 adjustments are allowed only before cohort audio is decoded, within the listed parameters, using outcome-blind criteria, with every candidate logged.
- No test-fold result may inform features, thresholds or hyperparameters.

## 9. Open points for review (rev 2)

1. **Power:** with 30–55 evaluable sessions per species, "CI lower > 1.0 °C" may be hard to reach even with a real effect; UNRESOLVED is a likely outcome. Is that acceptable, or should a feasibility simulation (using metadata-only temperature distributions and assumed effect sizes) be run before freeze?
2. **|r₁| > 0.3 switch** to block permutation: is the threshold acceptable, or should block permutation be primary outright?
3. **Device category** in C2b relies on free-text `dvc`; normalisation rules (case, model aliases) need fixing during calibration, without using temperature.
