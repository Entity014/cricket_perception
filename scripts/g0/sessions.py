"""G0 session assignment, exclusion log and species eligibility, per docs/g0_audit.md (contract + A1).

Usage:
    python scripts/g0/sessions.py <InsectSet459_annotation.csv> [--raw runs/g0/xc_raw] [--out runs/g0]
"""
import argparse
import json
from pathlib import Path

import numpy as np
import pandas as pd

# Fixed before the metadata was fetched — see docs/g0_audit.md. Primary first.
SETTINGS = {
    "primary_60min_1km": (60, 1.0),
    "sens_30min_0.5km": (30, 0.5),
    "sens_120min_5km": (120, 5.0),
    "sens_recorder_date": (None, None),
}
OUTLIER_LOW, OUTLIER_HIGH = 0.0, 45.0
ELIG = dict(min_sessions=30, min_recorders=3, varying_recorder_sessions=5, varying_range_c=5.0, min_support=0.8)


def load_api(raw_dir: Path) -> pd.DataFrame:
    rows = []
    for f in raw_dir.glob("*.json"):
        recs = json.loads(f.read_text()).get("recordings", [])
        if len(recs) == 1:
            rows.append(recs[0])
    df = pd.DataFrame(rows)
    keep = ["id", "rec", "date", "time", "lat", "lon", "loc", "cnt", "method", "type", "sex", "stage", "temp", "dvc", "mic", "smp"]
    return df[[c for c in keep if c in df.columns]].rename(columns={"id": "xc_id"})


def haversine_km(lat1, lon1, lat2, lon2):
    lat1, lon1, lat2, lon2 = map(np.radians, (lat1, lon1, lat2, lon2))
    h = np.sin((lat2 - lat1) / 2) ** 2 + np.cos(lat1) * np.cos(lat2) * np.sin((lon2 - lon1) / 2) ** 2
    return 2 * 6371 * np.arcsin(np.sqrt(h))


def assign_sessions(df: pd.DataFrame, gap_min, dist_km) -> pd.Series:
    """Session id per row; NaN for session_uncertain rows."""
    sid = pd.Series(np.nan, index=df.index, dtype=object)
    ok = df["certain"]
    for (rec, date), g in df[ok].groupby(["rec", "date"]):
        g = g.sort_values("minutes")
        if gap_min is None:
            sid[g.index] = f"{rec}|{date}|0"
            continue
        k, prev = 0, None
        for idx, r in g.iterrows():
            if prev is not None:
                new = r.minutes - prev.minutes > gap_min
                # A1: studio coordinates are collection sites, so distance only splits field sessions
                if not new and r.method != "studio recording" and prev.method != "studio recording":
                    new = haversine_km(prev.lat, prev.lon, r.lat, r.lon) > dist_km
                k += new
            sid[idx] = f"{rec}|{date}|{k}"
            prev = r
    return sid


def eligibility(df: pd.DataFrame, session_col: str) -> pd.DataFrame:
    d = df[df[session_col].notna()]
    # one temperature per session for counting support: session mean
    s = d.groupby([session_col]).agg(species=("species_name", "first"), rec=("rec", "first"), t=("t", "mean"),
                                     n_species=("species_name", "nunique"))
    s = s.reset_index().merge(
        d.groupby([session_col, "species_name"]).t.mean().rename("t_sp").reset_index(), on=session_col)
    s = s.drop(columns=["species", "t"]).rename(columns={"species_name": "species", "t_sp": "t"})
    rows = []
    for sp, g in s.groupby("species"):
        gr = g.groupby("rec").agg(sessions=(session_col, "nunique"), tmin=("t", "min"), tmax=("t", "max"))
        varying = ((gr.sessions >= ELIG["varying_recorder_sessions"]) & (gr.tmax - gr.tmin >= ELIG["varying_range_c"])).sum()
        inside = total = 0
        for rec in gr.index:
            te, tr = g[g.rec == rec], g[g.rec != rec]
            if len(tr):
                inside += te.t.between(tr.t.min(), tr.t.max()).sum()
                total += len(te)
        rows.append(dict(species=sp, sessions=g[session_col].nunique(), recorders=len(gr), varying_recorders=varying,
                         t_sd=g.t.std(), loco_support=inside / total if total else np.nan))
    e = pd.DataFrame(rows)
    e["eligible"] = ((e.sessions >= ELIG["min_sessions"]) & (e.recorders >= ELIG["min_recorders"])
                     & (e.varying_recorders >= 1) & (e.loco_support >= ELIG["min_support"]))
    return e


def main():
    p = argparse.ArgumentParser()
    p.add_argument("annotation_csv")
    p.add_argument("--raw", default="runs/g0/xc_raw")
    p.add_argument("--out", default="runs/g0")
    args = p.parse_args()
    out = Path(args.out)

    ann = pd.read_csv(args.annotation_csv)
    ann["t"] = pd.to_numeric(ann["temperature"], errors="coerce")
    ann = ann[ann.t.notna()].copy()
    ann["xc_id"] = ann["observation"].str.extract(r"xeno-canto\.org/(\d+)")[0]
    api = load_api(Path(args.raw))
    df = ann.merge(api, on="xc_id", how="left", indicator=True)

    excl = []
    def exclude(mask, reason):
        for i in df[mask & ~df.index.isin([e[0] for e in excl])].index:
            excl.append((i, reason))
    exclude(df["_merge"] == "left_only", "no API metadata")
    exclude((df.t < OUTLIER_LOW) | (df.t > OUTLIER_HIGH), "temperature outlier")
    api_t = pd.to_numeric(df.get("temp"), errors="coerce")
    exclude(api_t.notna() & (abs(api_t - df.t) > 0.05), "annotation temp != API temp")
    excluded = pd.Series(dict(excl), dtype=object)
    df["excluded"] = excluded.reindex(df.index)

    lat = pd.to_numeric(df.get("lat"), errors="coerce")
    lon = pd.to_numeric(df.get("lon"), errors="coerce")
    hhmm = df.get("time", pd.Series(index=df.index, dtype=object)).astype(str).str.extract(r"^(\d{1,2}):(\d{2})(?::\d{2})?$").astype(float)
    df["lat"], df["lon"] = lat, lon
    df["minutes"] = hhmm[0] * 60 + hhmm[1]
    date_ok = df.get("date", pd.Series(index=df.index, dtype=object)).astype(str).str.match(r"^\d{4}-\d{2}-\d{2}$")
    studio = df.get("method", pd.Series(index=df.index, dtype=object)).eq("studio recording")
    df["certain"] = df.excluded.isna() & date_ok & df.minutes.notna() & (studio | (lat.notna() & lon.notna()))

    for name, (g, dkm) in SETTINGS.items():
        df[f"session_{name}"] = assign_sessions(df, g, dkm)

    out.mkdir(parents=True, exist_ok=True)
    df.drop(columns=["_merge"]).to_csv(out / "sessions.csv", index=False)
    df[df.excluded.notna()][["xc_id", "species_name", "contributor", "t", "excluded"]].to_csv(out / "exclusions.csv", index=False)

    print(f"rows {len(df)}; with API metadata {(df._merge == 'both').sum()}; excluded {df.excluded.notna().sum()}")
    print(df.excluded.value_counts().to_string())
    kept = df[df.excluded.isna()]
    print(f"\nmethod among kept:\n{kept.get('method').value_counts(dropna=False).to_string()}")
    print(f"\nsession_uncertain among kept: {(~kept.certain).sum()} "
          f"(no date {(~date_ok[kept.index]).sum()}, no time {kept.minutes.isna().sum()}, "
          f"field without coords {(~studio[kept.index] & (kept.lat.isna() | kept.lon.isna())).sum()})")

    summary = []
    for name in SETTINGS:
        col = f"session_{name}"
        e = eligibility(kept, col)
        e.to_csv(out / f"eligibility_{name}.csv", index=False)
        n_sess = kept[col].nunique()
        summary.append(dict(setting=name, sessions=n_sess, recordings=kept[col].notna().sum(),
                            files_per_session=kept[col].notna().sum() / max(n_sess, 1),
                            eligible_species=int(e.eligible.sum()), eligible_sessions=int(e[e.eligible].sessions.sum())))
    print("\n" + pd.DataFrame(summary).round(2).to_string(index=False))
    prim = pd.read_csv(out / "eligibility_primary_60min_1km.csv")
    print("\nprimary eligible species:\n" + prim[prim.eligible].sort_values("sessions", ascending=False).round(2).to_string(index=False))
    # Amendment A2 (post-hoc, supplementary only): recordings with a date but no time are grouped as
    # one session per recorder + date, kept apart from time-confirmed sessions. Never changes the
    # primary cohort, even if a species would pass here.
    no_time = kept.minutes.isna() & date_ok[kept.index]
    rec_col = "session_primary_plus_recovered"
    kept = kept.assign(**{rec_col: kept["session_primary_60min_1km"]})
    kept.loc[no_time, rec_col] = "RECOVERED|" + kept.loc[no_time, "rec"].astype(str) + "|" + kept.loc[no_time, "date"].astype(str)
    shared_days = set(zip(kept[no_time].rec, kept[no_time].date)) & set(zip(kept[kept.certain].rec, kept[kept.certain].date))
    e_rec = eligibility(kept, rec_col)
    e_rec.to_csv(out / "eligibility_primary_plus_recovered.csv", index=False)
    prim_set = set(prim[prim.eligible].species)
    rec_set = set(e_rec[e_rec.eligible].species)
    print(f"\n[A2 supplementary] recovered recordings {no_time.sum()}, recovered sessions "
          f"{kept.loc[no_time, rec_col].nunique()}, recorder-days also holding confirmed sessions {len(shared_days)}")
    print(f"  eligible species {len(rec_set)}, sessions {int(e_rec[e_rec.eligible].sessions.sum())}; "
          f"would-be additions (NOT promoted): {sorted(rec_set - prim_set)}; lost: {sorted(prim_set - rec_set)}")
    print(e_rec[e_rec.eligible | e_rec.species.isin(prim_set)].sort_values("sessions", ascending=False).round(2).to_string(index=False))

    for m in ["field recording", "studio recording"]:
        sub = kept[kept.get("method") == m]
        if len(sub):
            e = eligibility(sub, "session_primary_60min_1km")
            print(f"\n[{m}] recordings {len(sub)}, sessions {sub['session_primary_60min_1km'].nunique()}, eligible species {int(e.eligible.sum())}")


if __name__ == "__main__":
    main()
