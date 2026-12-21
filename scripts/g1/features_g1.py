"""G1 front end, features F1–F6 and signal-quality gate (docs/g1_design.md §3–§4.1).

Deterministic: no random draws. Each recording is processed independently, so results do not depend
on batch composition. Every tunable value lives in Config; D0 calibration varies only those.
"""
from dataclasses import asdict, dataclass
from math import gcd

import numpy as np
import soundfile as sf
from scipy import signal

SR = 44100
ENV_STEP = 44  # envelope decimation: 44.1 kHz / 44 ≈ 1.002 kHz ("downsampled to 1 kHz" in the design)


@dataclass(frozen=True)
class Config:
    band_lo: float = 1000.0
    band_hi: float = 20000.0
    cap_s: float = 120.0
    win_s: float = 5.0
    frame_s: float = 0.050
    hop_s: float = 0.025
    signal_pct: float = 80.0          # signal frames: top 20 % by band energy
    background_pct: float = 20.0      # background frames: bottom 20 %
    nfft: int = 8192
    env_lp_hz: float = 150.0
    ac_lag_ms: tuple = (5, 500)
    mod_band: tuple = (1.0, 100.0)
    n_mfcc: int = 20
    # gate
    snr_db: float = 10.0
    rhythm_clarity: float = 0.2
    peak_prom_db: float = 6.0
    edge_khz: float = 0.5
    cons_f4: float = 0.05
    cons_f1: float = 0.10
    min_windows_consistency: int = 2

    def as_dict(self):
        return asdict(self)


def decode(path, cap_s):
    """Mono float64 at native rate, first cap_s seconds."""
    info = sf.info(str(path))
    y, sr = sf.read(str(path), frames=int(cap_s * info.samplerate), dtype="float64", always_2d=True)
    return y.mean(axis=1), sr


def front_end(y, sr, cfg):
    if sr != SR:
        g = gcd(int(sr), SR)
        y = signal.resample_poly(y, SR // g, int(sr) // g)
    sos = signal.butter(8, [cfg.band_lo, min(cfg.band_hi, 0.999 * SR / 2)], btype="band", fs=SR, output="sos")
    return signal.sosfiltfilt(sos, y)


def frame_energy(x, cfg):
    fl, hp = int(cfg.frame_s * SR), int(cfg.hop_s * SR)
    n = 1 + max(0, (len(x) - fl) // hp)
    idx = np.arange(fl)[None, :] + hp * np.arange(n)[:, None]
    frames = x[idx]
    return frames, (frames ** 2).mean(axis=1), hp


def window_features(xw, frames_w, sig_mask_w, cfg):
    out = {}
    # spectral: mean power spectrum of signal frames in this window
    if sig_mask_w.any():
        win = np.hanning(frames_w.shape[1])
        P = (np.abs(np.fft.rfft(frames_w[sig_mask_w] * win, n=cfg.nfft, axis=1)) ** 2).mean(axis=0)
        f = np.fft.rfftfreq(cfg.nfft, 1 / SR)
        band = (f >= cfg.band_lo) & (f <= cfg.band_hi)
        Pb, fb = P[band], f[band]
        k = Pb.argmax()
        out["F4"] = fb[k] / 1000
        out["F4_prom_db"] = 10 * np.log10(Pb[k] / np.median(Pb))
        out["F5"] = (fb * Pb).sum() / Pb.sum() / 1000
    # rhythm: envelope autocorrelation and modulation spectrum
    env = np.abs(signal.hilbert(xw))
    sos = signal.butter(4, cfg.env_lp_hz, fs=SR, output="sos")
    env = signal.sosfiltfilt(sos, env)[::ENV_STEP]
    fs_env = SR / ENV_STEP
    env = env - env.mean()
    if env.std() > 0:
        ac = np.correlate(env, env, mode="full")[len(env) - 1:]
        ac = ac / ac[0]
        lo, hi = int(cfg.ac_lag_ms[0] * fs_env / 1000), int(cfg.ac_lag_ms[1] * fs_env / 1000)
        seg = ac[lo:hi]
        pk, props = signal.find_peaks(seg, height=-1)
        if len(pk):
            j = pk[props["peak_heights"].argmax()]
            out["F1"] = fs_env / (lo + j)
            out["F1_clarity"] = seg[j]
        M = np.abs(np.fft.rfft(env)) ** 2
        fm = np.fft.rfftfreq(len(env), 1 / fs_env)
        mb = (fm >= cfg.mod_band[0]) & (fm <= cfg.mod_band[1])
        if M[mb].sum() > 0:
            out["F2"] = fm[mb][M[mb].argmax()]
            out["F3"] = (fm[mb] * M[mb]).sum() / M[mb].sum()
    return out


def mfcc_signal_frames(x, sig_mask, cfg):
    import librosa
    fl, hp = int(cfg.frame_s * SR), int(cfg.hop_s * SR)
    S = np.abs(librosa.stft(x, n_fft=2048, win_length=2048, hop_length=hp, center=False)) ** 2
    mel = librosa.feature.melspectrogram(S=S, sr=SR, n_mels=64, fmin=cfg.band_lo, fmax=cfg.band_hi)
    mf = librosa.feature.mfcc(S=librosa.power_to_db(mel), n_mfcc=cfg.n_mfcc)
    m = sig_mask[: mf.shape[1]]
    if m.sum() < 2:
        return {}
    sel = mf[:, m]
    out = {f"F6_mean_{i}": v for i, v in enumerate(sel.mean(axis=1))}
    out.update({f"F6_sd_{i}": v for i, v in enumerate(sel.std(axis=1))})
    return out


def extract(path, cfg=Config()):
    y, sr = decode(path, cfg.cap_s)
    x = front_end(y, sr, cfg)
    frames, E, hp = frame_energy(x, cfg)
    rec = dict(native_sr=sr, duration_s=len(y) / sr)
    if len(E) < 10 or E.max() <= 0:
        rec["error"] = "too short or silent"
        return rec
    t_sig, t_bg = np.percentile(E, cfg.signal_pct), np.percentile(E, cfg.background_pct)
    sig, bg = E >= t_sig, E <= t_bg
    rec["snr_db"] = 10 * np.log10(E[sig].mean() / max(E[bg].mean(), 1e-30))
    wl = int(cfg.win_s * SR)
    n_win = max(1, len(x) // wl)
    per = []
    for w in range(n_win):
        a, b = w * wl, min((w + 1) * wl, len(x)) if n_win > 1 else len(x)
        fi = np.where((np.arange(len(E)) * hp >= a) & (np.arange(len(E)) * hp + frames.shape[1] <= b))[0]
        per.append(window_features(x[a:b], frames[fi], sig[fi], cfg))
    keys = ["F1", "F1_clarity", "F2", "F3", "F4", "F4_prom_db", "F5"]
    for k in keys:
        v = np.array([p[k] for p in per if k in p])
        rec[k] = float(np.median(v)) if len(v) else np.nan
        if k in ("F1", "F4"):
            rec[f"{k}_n_windows"] = len(v)
            rec[f"{k}_cons"] = float((np.percentile(v, 75) - np.percentile(v, 25)) / np.median(v)) if len(v) >= 2 else np.nan
    rec.update(mfcc_signal_frames(x, sig, cfg))
    rec.update(gate(rec, cfg))
    return rec


def gate(r, cfg):
    snr_ok = r["snr_db"] >= cfg.snr_db
    def cons_ok(k, lim):
        if r[f"{k}_n_windows"] < cfg.min_windows_consistency:
            return False
        return bool(r[f"{k}_cons"] <= lim)
    f1 = snr_ok and np.isfinite(r["F1"]) and r["F1_clarity"] >= cfg.rhythm_clarity and cons_ok("F1", cfg.cons_f1)
    edge = np.isfinite(r["F4"]) and (r["F4"] - cfg.band_lo / 1000 > cfg.edge_khz) and (cfg.band_hi / 1000 - r["F4"] > cfg.edge_khz)
    f4 = snr_ok and np.isfinite(r["F4"]) and r["F4_prom_db"] >= cfg.peak_prom_db and edge and cons_ok("F4", cfg.cons_f4)
    return dict(pass_snr=bool(snr_ok), pass_F1=bool(f1), pass_F4=bool(f4),
                pass_F2=bool(snr_ok and np.isfinite(r["F2"])), pass_F5=bool(snr_ok and np.isfinite(r["F5"])))
