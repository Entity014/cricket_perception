# G1 — Biological Signal Validation: Design (DRAFT FOR REVIEW, rev 3.1)

Status: **DESIGN REVIEW — revision 3.1** — not frozen, no audio opened. Values marked *PROPOSED* become binding only when this document is set to **CONTRACT FROZEN** in a commit.
Pipeline: `G0 CLOSED (d3f2877) → G1 DESIGN REVIEW → PARITY CHECK → DEV CALIBRATION (non-cohort audio only) → G1 CONTRACT FROZEN → COHORT AUDIO ACCESS → G1 EXPERIMENT → G1 VERDICT`. Development audio access and cohort audio access are separate authorisation boundaries.
Inputs: [g0_audit.md](g0_audit.md) (primary cohort), `runs/g0/sessions.csv`. Evidence for rev 3: [g1_s0.md](g1_s0.md) (S0 at `6ddb2fe`, S0b at `f94d9ce`).

Revision 3 (2026-10-09) adopts two **simulation-informed amendments made before any cohort audio access**, each with a mechanism-level justification and tested against the S0 null and alternative scenarios:

- **G1-A → P1R** (§6.1): recorder × device fixed effects with within-cell block permutation. This replaces the |r₁| switch; S0 showed that only block permutation holds Type I error under temporal dependence, and S0b showed that the device term removes the device-switch shortcut.
- **G1-P → interval I2** (§6.4): selected by the preregistered fallback; it carries a mandatory coverage limitation.
- Identifiability reporting is added (§6.1), and expectation statements are reworded (§7).

δ_pred = 1.0 °C, the TOST margin and the 7-species / 320-session cohort are unchanged.

Revision 2 (2026-10-09) addressed review round 1: δ split into δ_pred and δ_label (§7); confirmatory features F1 + F4 (§4); C2 split into C2a/C2b (§6.3); field-only kept secondary (§6.4); calibration logging and outcome-blind criteria (§5); blockers B1–B4 (§6.1, §6.4, §7); carrier wording (§4.1).

## 1. Question and hypothesis

Does sound carry information about recorded ambient temperature beyond species and recorder?

**H1:** I(T ; X_acoustic | S, R) > 0, where T = recorded ambient temperature (°C), X_acoustic = acoustic features, S = species, R = recorder.

G1 does not test H1 in full generality. It tests H1 **through a prespecified feature family under a prespecified model class** (§4, §6). A G1 FAIL therefore means "no association for these features under these models", never I(T ; X_acoustic | S, R) = 0. Nothing in G1 is a causal claim.

Two separate verdicts (§7):

- **G1-A — association:** association between the confirmatory features and temperature within recorder × device cells, after nuisance adjustment.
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

### 6.1 G1-A — association (within recorder × device cell)

Per species, on the **matched complete-case subset** — sessions with both F1 and F4 passing the gate — so that M0R and M1R are fitted on identical observations. A **cell** is recorder × normalised device (`dvc`, normalised per §6.3; `UNKNOWN` is its own level within a recorder).

- **M0R (nuisance):** T ~ cell (fixed effect) + method + sin/cos(day-of-year) + sin/cos(time-of-day)
- **M1R:** M0R + F1 + F4

Why the cell, not the recorder: 25 of 81 species × recorder pairs switch devices across sessions. A device shifts the features, and if switches co-occur with temperature, a recorder-only M0 leaves a device-driven association that recorder-blocked inference cannot remove (S0 scenario H1: false PASS 0.087). Within a cell the device is constant and is absorbed by the fixed effect (S0b: 0.008).

**Test — P1R, block Freedman–Lane:**

1. Fit M0R; keep fitted values T̂₀ and residuals e₀.
2. Blocks = cell × calendar month. Within each cell, rows are in time order; for each permutation, shuffle the order of that cell's blocks and lay the residual sequence back onto the cell's original time-ordered positions: `T_perm = T̂₀ + e₀_perm`.
3. Refit M0R and M1R on `T_perm`; record the partial F for {F1, F4}.
4. Per-species p = share of permuted F ≥ observed F; 10,000 permutations, seed 0.

Exchangeability assumption: within a cell, residual blocks are exchangeable. Fixed-effect cells define the nuisance structure; permutation blocks define which residuals are exchanged. Residuals in single-block cells never move: 37–62 % of sessions per species can move (metadata, [g1_s0.md](g1_s0.md) §S0c).

**Validity and identifiability (*PROPOSED* in rev 3.1, checked in S0c).** A species' test is **NOT IDENTIFIABLE** — excluded from the combined statistic and counted as invalid — if, on its analysed complete-case subset:

- there are fewer than 5 cell × month blocks;
- the rank increment of {F1, F4} over M0R is < 2;
- the residual df of M1R is < 5;
- fewer than 10 sessions lie in informative cells;
- fewer than 30 % of sessions lie in cells with ≥ 2 blocks.

The thresholds were fixed from metadata and simulation only, before any audio. In S0c the rule kept null rejection ≤ 0.055 and raised PASS at oracle Δ = 1.0 °C from 0.86 to 0.92.

**Simulated operating characteristics** (S0b, 1,000 replicates each, synthetic features on real metadata):

- Null rejection 0.036 / 0.044 / 0.063 at residual autocorrelation 0 / 0.3 / 0.6; 0.046 under the device shortcut.
- PASS 0.86 at oracle Δ = 1.0 °C; 0.44 at 0.5 °C.

**Identifiability (mandatory report, computed on the analysed complete-case subset):**

- design-matrix rank of M0R and M1R, and the residual degrees of freedom per species;
- number of cells; number of informative cells (≥ 2 independent sessions **and** non-constant T); number of sessions in informative cells — only these inform the within-cell association;
- number of cell × month blocks, singleton blocks, share of sessions that can move, and log₁₀ of distinct block orders;
- the NOT IDENTIFIABLE status per species, and which rule triggered it.

Metadata-only preview, before the quality gate:

| Species | Sessions | Cells | Informative cells | Sessions in informative cells | Residual df after F1 + F4 | Cell × month blocks |
| --- | --- | --- | --- | --- | --- | --- |
| *D. albifrons* | 35 | 16 | 6 | 24 | 12 | 20 |
| *O. pellucens* | 39 | 23 | 4 | 18 | 9 | 31 |
| *P. nana* | 56 | 18 | 9 | 36 | 32 | 24 |
| *P. albopunctata* | 56 | 22 | 9 | 41 | 27 | 36 |
| *P. affinis* | 39 | 10 | 8 | 36 | 22 | 16 |
| *P. parallelus* | 38 | 23 | 7 | 21 | 9 | 29 |
| *T. viridissima* | 57 | 31 | 8 | 34 | 19 | 39 |
| **Total** | 320 | 143 | 51 | **210** | — | — |

So 210 of 320 species-sessions carry within-cell information, against 267 with recorder-only cells. M0R is rank-deficient by construction (method is collinear with cells), which the projection handles by using the column space. File: `runs/g1/identifiability_metadata.csv`.

**Combined statistic:** sum of per-species partial F, with each species permuted independently. Sessions shared between species make per-species statistics mildly dependent. **Sensitivity (de-duplicated):** each shared session is kept only in the species with fewer sessions (ties broken alphabetically) and the test is repeated.

**Effect sizes:** per species, F1 ~ T + M0R terms and F4 ~ T + M0R terms (cell fixed effects), giving slopes in %/°C relative to the species mean. These are pooled across species by random-effects meta-analysis (DerSimonian–Laird).

**Equivalence (TOST):** margin ±0.5 %/°C for each of F1 and F4, tested on the pooled slope with α = 0.05 per side (equivalently, the 90 % CI lies inside the margin).

- F1: temporal song parameters in ectotherm Orthoptera typically change by a few %/°C (E1: 2.0 %/°C), so ±0.5 %/°C means less than a quarter of that.
- F4: published effects range from ≈ 0 (*G. firmus*) to ≈ 1 %/°C (E1), so ±0.5 %/°C separates "no meaningful shift" from an E1-sized shift.
- **Limited power for equivalence:** with cell fixed effects the slope standard errors are larger, and in S0b the nulls ended UNRESOLVED in 96–99 % of replicates rather than FAIL. The margin is **not** widened to make FAIL reachable; a G1-A null outcome is expected to read UNRESOLVED, which is a limit of what this design can identify, not evidence of no association.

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

`dvc` normalisation (deterministic, temperature-blind, fixed now): keep raw `dvc` and `mic` unchanged; Unicode NFKC, trim and collapse whitespace, lowercase; `""`, `"?"`, `"unknown"` and missing → `UNKNOWN`; no alias merging and no inference from recorder identity. Any alias dictionary added during calibration is versioned and hashed before cohort audio access. Coverage of device metadata is reported.
| C3 permutation | confirmatory model refitted with T permuted within training-fold recorder blocks (1,000 permutations) | null distribution under recorder structure |

Recorder identity is never an input. Unseen device categories at test time map to "other". C2a and C2b are negative controls, not causal evidence.

**Secondary contrast:** incremental value, (C2b + F1 + F4) vs C2b, which asks whether acoustic features add information beyond the strongest shortcut set.

### 6.4 Estimands and inference

- **Primary contrasts (confirmatory model, LORO, common evaluation set):**
  - P1: ΔMAE vs C1 = MAE(C1) − MAE(acoustic)
  - P2: ΔMAE vs C2b = MAE(C2b) − MAE(acoustic)
- **Aggregation:** macro-average over evaluable species. Evaluable means ≥ 3 LORO folds, ≥ 20 sessions in the common evaluation set, and not quality-limited.
- **Uncertainty — interval I2, recorder-cluster percentile bootstrap at 97.5 %:** resample **recorders** (globally, across species) with replacement, 2,000 replicates, seed 0; the interval is the 1.25th–98.75th percentiles of the macro ΔMAE. A drawn recorder brings all its out-of-fold predictions for every species, so shared sessions and cross-species recorder overlap stay intact, then the macro ΔMAE is recomputed. No multiway clustering is needed, since no session spans recorders (§2).
- **Mandatory coverage statement:** "I2 was selected under the preregistered fallback rule. Its nominal 95 % interval exhibited minimum empirical coverage of 91.3 % across the evaluated simulation scenarios." No candidate interval reached ≥ 0.94 coverage in every scenario (S0b), so I2 is not described as a calibrated 95 % interval, and a G1-P PASS is not claimed to carry more confidence than the simulation supports.
- **Interpretation limit:** this bootstrap resamples fixed out-of-fold predictions. It quantifies uncertainty in the observed cross-validated performance, not the variability from retraining on a new sample of recorders.
- **Secondary:** ΔMAE vs C2a; incremental contrast; MAE, RMSE and bias per species; F1–F5 and MFCC models; extrapolation set.
- **Field-only (secondary):** the same analyses restricted to field sessions. A species not evaluable on field data alone is reported **NOT EVALUABLE**, never FAIL. The primary cohort stays at 7 species.

## 7. Decision rules (*PROPOSED*)

- **δ_pred = 1.0 °C** — minimum practically meaningful improvement over C1. Provisional research margin; not derived from a deployment tolerance.
- **δ_label** — label resolution (±0.5 °C rounding bound plus unquantified measurement and reporting error). Discussed under uncertainty only; never a decision threshold.

**G1-A** (confirmatory family F1 + F4, linear model)

| Verdict | Rule |
| --- | --- |
| PASS | combined P1R p < 0.05, **and** the pooled slope of F1 or F4 has a 95 % CI excluding 0 |
| FAIL | TOST establishes equivalence within ±0.5 %/°C for **both** F1 and F4 |
| UNRESOLVED | otherwise; or fewer than 4 species with a valid, identifiable test (§6.1) |

**G1-P** (confirmatory model, LORO)

| Verdict | Rule |
| --- | --- |
| PASS | P1: I2 lower bound > δ_pred, **and** P2: I2 lower bound > 0, **and** the acoustic model beats ≥ 95 % of C3 permutations on macro MAE |
| FAIL | P1: I2 upper bound < δ_pred — reported as **"FAIL — practical margin not met"**; P2 is still reported in full |
| UNRESOLVED | otherwise; or fewer than 4 evaluable species |

Notes:

- PASS requires confidence that the improvement over C1 **exceeds** δ_pred, not merely that it is positive.
- Beating C1 but not C2b means acoustic information cannot be separated from context and equipment shortcuts. That yields UNRESOLVED, not PASS.
- Secondary models (F1–F5, MFCC) and the field-only analysis cannot change a G1-A or G1-P verdict.
- **Expectations (S0/S0b, simulated scenarios only):**
  - The probability of a G1-P PASS rises steeply as the oracle improvement approaches 2 °C (I2: 0.027 at 1.5 °C, 0.628 at 2.0 °C).
  - No deterministic minimum improvement guarantees PASS, because PASS also depends on uncertainty, cluster structure and model capacity.
  - No false PASS was observed under the null or shortcut scenarios (1,000 replicates each). This bounds the rate; it does not make it zero.

## 8. Implementation parity

- The G1 experiment calls the same functions that produced S0b/S0c: `g1a_repair(..., ident_rules=True)` and `g1p` in `scripts/g1/s0_simulation.py`, with real features in place of synthetic ones. S0c verified that these reproduce S0b exactly.
- The only intended differences from the simulation are the permutation counts, which change p-value resolution but not validity: 10,000 (G1-A) and 1,000 (C3) instead of 999 and 199.

## 9. Freeze rules

- After freeze, §3–§7 change only through labelled post-hoc amendments, which are reported separately and cannot alter the verdict.
- §5 adjustments are allowed only before cohort audio is decoded, within the listed parameters, using outcome-blind criteria, with every candidate logged.
- No test-fold result may inform features, thresholds or hyperparameters.

## 10. Status of review points

| Point | Resolution |
| --- | --- |
| Power of G1-P (rev 2 §9.1) | Quantified by S0/S0b; not feasibility-limited (PASS 0.628 at oracle 2 °C with I2) |
| Temporal-dependence switch (rev 2 §9.2) | Replaced: block permutation is primary outright (P1R) |
| `dvc` normalisation (rev 2 §9.3) | Fixed in §6.3; alias dictionary, if any, versioned before audio |
| P1R implementation parity (rev 3 review) | PASS — S0c reproduces S0b exactly |
| Identifiability rule (rev 3 review) | PROPOSED in rev 3.1; checked in S0c |
| Remaining limitation | I2 under-covers the recorder-shortcut scenario (0.913); reported, not repaired |
| Cohort audio | **BLOCKED** until the contract is frozen and development calibration (§5) is committed |
