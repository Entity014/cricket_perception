"""Fetch xeno-canto metadata (no audio) for every InsectSet459 recording with a temperature label.

Usage:
    python scripts/g0/fetch_xc_metadata.py <InsectSet459_annotation.csv> [--out runs/g0/xc_raw] [--limit N]

The API key is read from $XC_API_KEY or ~/.config/xeno-canto/api_key and is never written to disk by
this script. One JSON file per XC ID is cached, so the run can be interrupted and resumed.
"""
import argparse
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

import pandas as pd

API = "https://xeno-canto.org/api/3/recordings"
DELAY_S = 1.0  # stay polite; the API is a shared community service


def api_key() -> str:
    key = os.environ.get("XC_API_KEY")
    if not key:
        path = Path.home() / ".config" / "xeno-canto" / "api_key"
        if path.exists():
            key = path.read_text().strip()
    if not key:
        sys.exit("No API key: set XC_API_KEY or write it to ~/.config/xeno-canto/api_key")
    return key


def xc_ids(annotation_csv: str) -> list[str]:
    a = pd.read_csv(annotation_csv)
    a = a[pd.to_numeric(a["temperature"], errors="coerce").notna()]
    ids = a["observation"].str.extract(r"xeno-canto\.org/(\d+)")[0].dropna()
    return sorted(ids.unique(), key=int)


def fetch(xc_id: str, key: str) -> dict:
    url = f"{API}?{urllib.parse.urlencode({'query': f'nr:{xc_id}', 'key': key})}"
    with urllib.request.urlopen(url, timeout=30) as r:
        return json.load(r)


def fetch_by_recordist(annotation_csv: str, out: Path, key: str):
    """One paged query per recordist (500 records/page) instead of one request per ID.

    Matching records are written in the same per-ID format as the per-ID fetch, so both
    paths produce an identical snapshot layout.
    """
    a = pd.read_csv(annotation_csv)
    a = a[pd.to_numeric(a["temperature"], errors="coerce").notna()]
    a["xc_id"] = a["observation"].str.extract(r"xeno-canto\.org/(\d+)")[0]
    for rec, g in a.groupby("contributor"):
        wanted = {i for i in g.xc_id if not (out / f"{i}.json").exists()}
        if not wanted:
            continue
        page, pages, found = 1, 1, 0
        while page <= pages and wanted:
            q = urllib.parse.urlencode({"query": f'rec:"{rec}" grp:grasshoppers', "key": key,
                                        "per_page": 500, "page": page})
            try:
                with urllib.request.urlopen(f"{API}?{q}", timeout=120) as r:
                    data = json.load(r)
            except (urllib.error.URLError, TimeoutError, json.JSONDecodeError) as e:
                print(f"  {rec} page {page}: {e!r}", flush=True)
                break
            pages = int(data.get("numPages", 1))
            for recd in data.get("recordings", []):
                if recd["id"] in wanted:
                    (out / f"{recd['id']}.json").write_text(json.dumps(
                        {"numRecordings": "1", "recordings": [recd], "via": "recordist"}, ensure_ascii=False))
                    wanted.discard(recd["id"])
                    found += 1
            page += 1
            time.sleep(DELAY_S)
        print(f"{rec}: {found} found, {len(wanted)} left for per-ID fallback", flush=True)


def main():
    p = argparse.ArgumentParser()
    p.add_argument("annotation_csv")
    p.add_argument("--out", default="runs/g0/xc_raw")
    p.add_argument("--limit", type=int, default=None, help="fetch at most N new IDs (smoke test)")
    p.add_argument("--by-recordist", action="store_true", help="bulk paged queries first, then per-ID fallback")
    args = p.parse_args()

    key = api_key()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    if args.by_recordist:
        fetch_by_recordist(args.annotation_csv, out, key)
    ids = xc_ids(args.annotation_csv)
    todo = [i for i in ids if not (out / f"{i}.json").exists()]
    cached = len(ids) - len(todo)
    if args.limit:
        todo = todo[: args.limit]
    print(f"{len(ids)} IDs, {cached} cached, fetching {len(todo)}", flush=True)

    failures = []
    for n, xc_id in enumerate(todo, 1):
        try:
            data = fetch(xc_id, key)
            recs = data.get("recordings", [])
            if len(recs) != 1:
                failures.append((xc_id, f"{len(recs)} records returned"))
            (out / f"{xc_id}.json").write_text(json.dumps(data, ensure_ascii=False))
        except (urllib.error.URLError, TimeoutError, json.JSONDecodeError) as e:
            failures.append((xc_id, repr(e)))
        if n % 100 == 0:
            print(f"{n}/{len(todo)} done, {len(failures)} failures", flush=True)
        time.sleep(DELAY_S)

    if failures:
        (out.parent / "fetch_failures.tsv").write_text("".join(f"{i}\t{e}\n" for i, e in failures))
    print(f"finished: {len(todo) - len(failures)} ok, {len(failures)} failures", flush=True)


if __name__ == "__main__":
    main()
