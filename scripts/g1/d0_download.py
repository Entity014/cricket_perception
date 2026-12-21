"""Download the G1-D0 development audio (100 non-cohort XC recordings listed in configs/g1_d0_sample.csv).

Refuses any XC ID that is not in that list, and any species in the G1 primary cohort, so cohort audio
cannot be fetched through this script. Writes sha256 per file for provenance.

Usage: python scripts/g1/d0_download.py [--out runs/g1/d0/audio]
"""
import argparse
import hashlib
import json
import time
import urllib.request
from pathlib import Path

import pandas as pd


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="runs/g1/d0/audio")
    a = ap.parse_args()
    sample = pd.read_csv("configs/g1_d0_sample.csv", dtype={"xc_id": str})
    e = pd.read_csv("runs/g0/eligibility_primary_60min_1km.csv")
    cohort = set(e[e.eligible].species)
    assert not sample.species_name.isin(cohort).any(), "cohort species in development sample"
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    rows = []
    for xc_id in sample.xc_id:
        rec = json.loads(Path(f"runs/g0/xc_raw/{xc_id}.json").read_text())["recordings"][0]
        ext = Path(rec["file-name"]).suffix.lower() or ".bin"
        dest = out / f"{xc_id}{ext}"
        if not dest.exists():
            with urllib.request.urlopen(rec["file"], timeout=300) as r:  # public endpoint; no key sent
                dest.write_bytes(r.read())
            time.sleep(1.0)
        data = dest.read_bytes()
        rows.append(dict(xc_id=xc_id, file=dest.name, bytes=len(data), sha256=hashlib.sha256(data).hexdigest()))
        print(f"{xc_id} {len(data) / 1e6:.1f} MB", flush=True)
    pd.DataFrame(rows).to_csv(out.parent / "audio_manifest.csv", index=False)
    print(f"done: {len(rows)} files, {sum(r['bytes'] for r in rows) / 1e9:.2f} GB", flush=True)


if __name__ == "__main__":
    main()
