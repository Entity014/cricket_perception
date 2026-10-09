# G0 — Data Integrity Audit (sound → temperature, InsectSet459)

Status: **PASS — restricted scope** (closed 2026-10-09). Primary cohort frozen at **7 species / 320 sessions**; recordings without time enter only the post-hoc supplementary arm (A2).
Scope: recorded ambient temperature from public Orthoptera recordings; no audio is read during G0.

## Source

- InsectSet459 v1.1, Zenodo record 18554693, file `InsectSet459_Train_Val_Test_Annotation.csv` (md5 `f3cb378e2c3b8ba5704f37ee0bb6d8a6`, verified).
- README definition: *"temperature measured at the time of recording by the recordist in celsius"*.
- Target is **recorded ambient temperature**, not insect body temperature.

## Findings so far (2026-10-09)

| Check | Result | Verdict |
| --- | --- | --- |
| Coverage | 4,908 / 26,297 rows have temperature; all from xeno-canto, all Orthoptera | PASS |
| Provenance | contributor and observation present for every row; XC ID parsable for all 4,908 (unique) | PASS |
| Outliers | 60.0 °C ×2 (same contributor), 47.1 °C → exclude; 3.5 °C → flag | PASS with exclusions |
| Precision | 77 % integers, 11 % `.5`; multiples of 5 = 25 % (mild heaping). Rounding alone bounds error at ±0.5 °C; measurement and reporting error come on top and are not quantified | PASS with caveat |
| Independence | 1 file per observation, so observation grouping provides **no** protection; sessions need date/time/location | **BLOCKED** |
| Recorders | 87 contributors, 14 with ≥ 10 observations; top 2 hold 62 % | caveat |
| Within-recorder variation | 48 % of temperature variance is within species × contributor (10.2 of 21.2) — variation exists but may still be confounded by season, time of day or session | caveat |
| Published split | species-classification Train/Val/Test, not recorder- or session-disjoint | not used |

Pre-session species pool (metadata only: ≥ 30 observations, ≥ 3 contributors, ≥ 1 contributor with ≥ 5 observations spanning ≥ 5 °C, leave-one-contributor-out temperature support ≥ 0.8): **22 species, 1,309 observations**. This pool must be recomputed with sessions as the unit.

## Session contract (fixed before metadata is fetched)

1. **Fields used:** recorder, date, time, latitude, longitude, locality, XC ID, equipment (if present).
2. **Seed group:** recorder + date.
3. **Split a seed group** into separate sessions when consecutive recordings (sorted by time) differ by more than **G minutes** or more than **D km** (haversine).
   - Primary: **G = 60 min, D = 1 km**.
   - Sensitivity: (30 min, 0.5 km), (120 min, 5 km), and recorder + date only (coarsest).
4. **`session_uncertain`:** any recording missing date, time (including `?`), or coordinates. Never treated as independent — such recordings are excluded from held-out test sets and reported separately.
5. **Re-evaluate eligibility** with independent sessions as the unit: sessions per species, recorders with temperature variation across sessions, and feasibility of a recorder-disjoint split. A species stays eligible only if it passes under the primary thresholds; the sensitivity settings are reported, not used to rescue species.

### Amendment A1 (2026-10-09, after inspecting the field list of 5 records, before any analysis)

The API returns `method` (e.g. `studio recording`), `dvc` (recorder), `mic`, `smp`, `type`, `sex`, `stage`, `temp`, `rmk`, `date`, `time`, `lat`, `lon`, `loc`.

- **Studio recordings:** `lat`/`lon`/`loc` describe where the animal was collected, not where it was recorded. For these, the distance criterion is not applied; sessions are split on the time gap only (same G values).
- **Stratify by method:** every G0 count and later R0–R3 result is reported separately for field and studio recordings, since studio temperature is plausibly set or controlled while field temperature co-varies with season and time of day.
- **Temperature consistency:** compare the annotation `temperature` with the API `temp` field; mismatches go to the exclusion log.
- **Equipment:** `dvc` + `mic` is recorded as a candidate recording-condition variable for the metadata-only negative control.

## Results with sessions (2026-10-09)

Metadata snapshot: 4,908 / 4,908 XC IDs fetched (0 failures) via `fetch_xc_metadata.py --by-recordist`. Outputs in `runs/g0/` (`sessions.csv`, `exclusions.csv`, `eligibility_*.csv`).

1. **Exclusions:** 3 temperature outliers. Annotation `temperature` matches API `temp` for every other record (0 mismatches).
2. **Method:** studio 2,858 (58 %), field 2,037, unknown 10. Stage field: 4,463 `adult`, 36 `uncertain`.
3. **`session_uncertain`: 1,731 recordings (35 %)** — 1,716 with time `?` plus 15 field recordings that have a time but no coordinates (disjoint sets; 1,716 + 15 = 1,731). Concentrated in three recorders (K.-G. Heller 811, S. Ingrisch 564, B. Odé 388) and mostly studio (1,413). A parser bug that treated `HH:MM:SS` times as missing (50 rows) was fixed before these numbers.
4. **Sessions (certain recordings only, 3,174):**

| Setting | Sessions | Recordings / session | Eligible species | Eligible sessions |
| --- | --- | --- | --- | --- |
| **primary 60 min / 1 km** | **1,954** | 1.62 | **7** | **320** |
| 30 min / 0.5 km | 2,278 | 1.39 | 7 | 353 |
| 120 min / 5 km | 1,677 | 1.89 | 7 | 298 |
| recorder + date | 1,296 | 2.45 | 7 | 281 |

   The eligible set is the same size under every setting.

5. **Eligible species (primary):** *Tettigonia viridissima* (57 sessions, 19 recorders), *Platycleis albopunctata* (56, 12), *Phaneroptera nana* (56, 10), *Poecilimon affinis* (39, 3), *Oecanthus pellucens* (39, 14), *Pseudochorthippus parallelus* (38, 13), *Decticus albifrons* (35, 10). One tree cricket (*Oecanthus*); the rest are katydids and one grasshopper.
6. **By method:** field only → 4 eligible (*T. viridissima*, *P. albopunctata*, *P. parallelus*, *D. albifrons*); studio only → 0. Studio recordings carry little within-species, within-recorder temperature variation (leave-one-recorder-out support mostly < 0.8), consistent with fixed lab temperatures.
7. **Near-misses (not rescued, per contract):** *Gryllus campestris* field — 54 sessions, 15 recorders, support 0.76 (< 0.8); *Oecanthus pellucens* field-only — 27 sessions (< 30).

### Interpretation

- The independent unit is now defined and the eligibility result is insensitive to the session thresholds.
- Scope shrinks from 22 candidate species (observation unit) to **7** (session unit); about 35–57 sessions per species, so per-species confidence intervals will be wide.
- Field and studio recordings differ in how temperature varies; R0–R3 must keep reporting them separately.
- Residual confounding by season and time of day (field) remains untested — that belongs to R0, not G0.

## Amendment A2 — recovery of recordings without time (post-hoc, supplementary only)

Decided 2026-10-09 **after** the primary results above were seen; it can never change the primary cohort.

- **Rule:** a recording with a date but time `?` is grouped as one session per recorder + date, in a namespace separate from time-confirmed sessions. The 15 field recordings without coordinates stay uncertain.
- **Arms:** primary-only vs primary + recovered, with the primary eligibility gate unchanged.
- **No promotion:** species that pass only in the recovered arm are not added to the primary cohort.
- **Result:** 1,716 recordings → 854 recovered sessions. Eligible: **21 species / 1,077 sessions**; all 7 primary species remain eligible (none lost). Would-be additions, not promoted: *Barbitistes yersini*, *Bicolorana bicolor*, *Chorthippus biguttulus*, *C. brunneus*, *C. mollis*, *Conocephalus fuscus*, *Decticus verrucivorus*, *Ephippiger diurnus*, *Gryllus campestris*, *Isophya modestior*, *Pholidoptera griseoaptera*, *Poecilimon ornatus*, *Roeseliana roeselii*, *Tettigonia cantans*.
- **Known weakness:** 147 recorder-days hold both recovered and time-confirmed sessions; those may belong to the same outing, so the recovered arm can overstate independence.

## G0 verdict

| Item | Status |
| --- | --- |
| Metadata integrity | PASS |
| Temperature label consistency | PASS (3 outliers excluded; annotation = API for all others) |
| Session independence (operational definition) | PASS for the eligible subset |
| Primary cohort | **7 species / 320 sessions — frozen** |
| Sensitivity to session thresholds | STABLE (7 species under all four settings) |
| Missing-time recovery | POST-HOC / SUPPLEMENTARY (21 species / 1,077 sessions) |
| **G0 overall** | **PASS — restricted scope** |

Caveats carried into G1:

- `session_uncertain` means independence cannot be certified by the defined method, not that the recordings are poor.
- Stability of the eligibility decision across thresholds says nothing about whether acoustic signal or model results will be stable.
- Rounding bounds label error at ±0.5 °C only under the rounding-to-nearest assumption; measurement and reporting error are additional and unquantified.
- Within-recorder temperature variation may still be confounded by season, time of day or session.

## Reproducibility

- Key: read from `XC_API_KEY` or `~/.config/xeno-canto/api_key`; never committed.
- Raw snapshot: one JSON per XC ID under `runs/g0/xc_raw/` (gitignored), fetched by `scripts/g0/fetch_xc_metadata.py`.
- Outputs (`runs/g0/`, regenerated by `scripts/g0/sessions.py`): `sessions.csv` (session assignment for every arm), `exclusions.csv`, `eligibility_<setting>.csv`, `eligibility_primary_plus_recovered.csv`. Verdict: this document.
