"""Implementation validation for the G1 feature extractor (scripts/g1/features_g1.py), on synthetic songs
with known rhythm and carrier. Each test names the failure it guards against."""
import sys
from pathlib import Path

import numpy as np
import pytest
import soundfile as sf

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts" / "g1"))
import features_g1 as fg  # noqa: E402


def song(sr, carrier=5000.0, pulse_hz=25.0, duty=0.4, dur=20.0, noise=0.01, seed=0):
    t = np.arange(int(dur * sr)) / sr
    gate = ((t * pulse_hz) % 1.0) < duty
    rng = np.random.default_rng(seed)
    return 0.5 * np.sin(2 * np.pi * carrier * t) * gate + noise * rng.standard_normal(len(t))


def write(tmp_path, y, sr, name="s.wav"):
    p = tmp_path / name
    sf.write(p, y, sr, subtype="FLOAT")
    return p


def test_recovers_known_rhythm_and_carrier(tmp_path):
    # Guards against wrong lag/frequency bookkeeping (e.g. envelope decimation rate mistaken for 1 kHz).
    r = fg.extract(write(tmp_path, song(44100), 44100))
    assert r["F1"] == pytest.approx(25.0, rel=0.03)
    assert r["F4"] == pytest.approx(5.0, abs=0.02)


@pytest.mark.xfail(strict=True, reason="D0 finding F-1: the frame-energy SNR in design §4.1 rates a clean song "
                   "with pulse period < frame length at ~2 dB, so it fails the 10 dB gate. Pending design review.")
def test_clean_fast_pulsed_song_passes_gate(tmp_path):
    # Guards against a gate that rejects clean recordings of fast-pulsed or continuous singers.
    r = fg.extract(write(tmp_path, song(44100), 44100))
    assert r["pass_F1"] and r["pass_F4"]


def test_native_rate_does_not_change_features(tmp_path):
    # Guards against the sample rate leaking into features (a recorder fingerprint, design §3).
    a = fg.extract(write(tmp_path, song(44100), 44100, "a.wav"))
    b = fg.extract(write(tmp_path, song(96000), 96000, "b.wav"))
    c = fg.extract(write(tmp_path, song(192000), 192000, "c.wav"))
    for k in ("F1", "F4", "F2"):
        assert b[k] == pytest.approx(a[k], rel=0.02) and c[k] == pytest.approx(a[k], rel=0.02)


def test_deterministic(tmp_path):
    # Guards against hidden randomness: the frozen extractor must give identical output on rerun.
    p = write(tmp_path, song(48000), 48000)
    a, b = fg.extract(p), fg.extract(p)
    assert all((a[k] == b[k]) or (np.isnan(a[k]) and np.isnan(b[k])) for k in a if isinstance(a[k], float))


def test_noise_only_fails_gate(tmp_path):
    # Guards against the gate passing recordings with no song (pure noise has no stable rhythm or peak).
    y = 0.05 * np.random.default_rng(1).standard_normal(20 * 44100)
    r = fg.extract(write(tmp_path, y, 44100))
    assert not r["pass_F1"] and not r["pass_F4"]


def test_out_of_band_carrier_fails_edge_check(tmp_path):
    # Guards against reporting a truncated peak when the song sits above the 20 kHz analysis band.
    r = fg.extract(write(tmp_path, song(96000, carrier=30000.0), 96000))
    assert not r["pass_F4"]
