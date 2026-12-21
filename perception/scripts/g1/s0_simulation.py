"""G1-S0: operating characteristics of the G1 rev 2 decision rules on real cohort metadata with
synthetic acoustic features. Contract: docs/g1_s0.md. No audio is read.

Usage:
    python scripts/g1/s0_simulation.py [--reps 1000] [--scenarios N0,N3,...] [--workers 14] [--out runs/g1/s0]
"""
import os

for _v in ("OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")  # one BLAS thread per worker; avoids oversubscription

import argparse
import math
import time
import unicodedata
from multiprocessing import Pool
from pathlib import Path

import numpy as np
import pandas as pd
from scipy.stats import norm, t as t_dist

ALPHAS = np.array([0.01, 0.1, 1.0, 10.0, 100.0])
N_PERM_A, N_PERM_C3, N_BOOT = 999, 199, 2000
MISSING_P, PI_REC = 0.10, 0.30
DELTA_PRED, TOST_MARGIN = 1.0, 0.5
MU = {"F1": 20.0, "F4": 10.0}            # Hz, kHz
K = {"F1": 0.02, "F4": 0.01}             # fractional change per °C (E1 magnitudes)
SCENARIOS = {
    "N0": dict(kind="null", rho=0.0), "N3": dict(kind="null", rho=0.3), "N6": dict(kind="null", rho=0.6),
    "W": dict(kind="signal", delta=0.5, rho=0.3), "B": dict(kind="signal", delta=1.0, rho=0.3),
    "M": dict(kind="signal", delta=1.5, rho=0.3), "S": dict(kind="signal", delta=2.0, rho=0.3),
    "H1": dict(kind="device", rho=0.3), "H2": dict(kind="recorder", rho=0.3), "H3": dict(kind="studio_only", rho=0.3),
}


# ---------------------------------------------------------------- data

def norm_dvc(x):
    if not isinstance(x, str):
        return "UNKNOWN"
    s = " ".join(unicodedata.normalize("NFKC", x).split()).lower()
    return "UNKNOWN" if s in ("", "?", "unknown") else s


def load_cohort(g0_dir="runs/g0"):
    d = pd.read_csv(f"{g0_dir}/sessions.csv", low_memory=False)
    e = pd.read_csv(f"{g0_dir}/eligibility_primary_60min_1km.csv")
    cohort = set(e[e.eligible].species)
    c = d[d.excluded.isna() & d.certain & d.species_name.isin(cohort)].copy()
    c["dvc_n"] = c["dvc"].map(norm_dvc)
    c["dt"] = pd.to_datetime(c["date"]) + pd.to_timedelta(c["minutes"], unit="m")
    g = c.groupby(["species_name", "session_primary_60min_1km"])
    s = g.agg(T=("t", "mean"), rec=("rec", "first"), method=("method", lambda x: x.mode().iloc[0]),
              dt=("dt", "min"), lat=("lat", "mean"), smp=("smp", lambda x: pd.to_numeric(x).min()),
              dvc=("dvc_n", lambda x: x.mode().iloc[0])).reset_index()
    s = s.rename(columns={"species_name": "species", "session_primary_60min_1km": "session"})
    s["doy"] = s.dt.dt.dayofyear
    s["tod"] = s.dt.dt.hour * 60 + s.dt.dt.minute
    s["month"] = s.dt.dt.to_period("M").astype(str)
    s["studio"] = (s.method == "studio recording").astype(float)
    s["field"] = (s.method == "field recording").astype(float)
    s["lat_f"] = np.where(s.field == 1, s.lat.fillna(0.0), 0.0)
    s = s.sort_values(["species", "rec", "dt"]).reset_index(drop=True)
    return s


def season_tod(df):
    return np.column_stack([np.sin(2 * np.pi * df.doy / 365.25), np.cos(2 * np.pi * df.doy / 365.25),
                            np.sin(2 * np.pi * df.tod / 1440), np.cos(2 * np.pi * df.tod / 1440)])


def ctx_matrix(df):  # C2a inputs (and the non-recorder part of M0)
    return np.column_stack([df.studio, df.field, season_tod(df), df.lat_f])


# ---------------------------------------------------------------- calibration of σ

def expected_abs(c, tau):
    """E|c + N(0, tau²)| elementwise."""
    tau = max(tau, 1e-12)
    return tau * math.sqrt(2 / math.pi) * np.exp(-c ** 2 / (2 * tau ** 2)) + c * (1 - 2 * norm.cdf(-c / tau))


def oracle_delta(T, sigma):
    """MAE(species mean) − MAE(oracle linear predictor from the mean of the two feature readouts)."""
    t = T - T.mean()
    v = t.var()
    noise_var = sigma ** 2 / 2
    beta = v / (v + noise_var)
    return np.abs(t).mean() - expected_abs((1 - beta) * t, beta * math.sqrt(noise_var)).mean()


def calibrate_sigma(T, delta):
    lo, hi = 1e-3, 200.0
    if oracle_delta(T, lo) < delta:
        return np.nan
    for _ in range(80):
        mid = math.sqrt(lo * hi)
        lo, hi = (mid, hi) if oracle_delta(T, mid) > delta else (lo, mid)
    return math.sqrt(lo * hi)


# ---------------------------------------------------------------- synthetic features

def ar1_noise(rng, groups_sorted, rho, sd):
    """AR(1) noise with marginal sd within each group; rows are already in time order within group."""
    z = rng.standard_normal(len(groups_sorted))
    out = np.empty_like(z)
    prev_g = None
    for i, g in enumerate(groups_sorted):
        out[i] = z[i] if g != prev_g else rho * out[i - 1] + math.sqrt(1 - rho ** 2) * z[i]
        prev_g = g
    return out * sd


def make_features(rng, s, sc, sigmas, nuis_fit, means):
    feats = {}
    for k in ("F1", "F4"):
        A = np.empty(len(s))
        for sp, idx in s.groupby("species").indices.items():
            sub = s.iloc[idx]
            # contract: signal → its own Δ; null → σ of B (Δ = 1.0); shortcut / method scenarios → σ of Δ = 1.5
            level = sc["delta"] if sc["kind"] == "signal" else (1.0 if sc["kind"] == "null" else 1.5)
            sig = sigmas[level][sp]
            recs = sub.rec.values
            ur = {r: rng.normal(0, math.sqrt(PI_REC) * sig) for r in np.unique(recs)}
            noise = np.array([ur[r] for r in recs]) + ar1_noise(rng, recs, sc["rho"], math.sqrt(1 - PI_REC) * sig)
            Ts = sub["T"].values
            if sc["kind"] == "signal":
                base = Ts
            elif sc["kind"] == "null":
                base = nuis_fit[idx]
            elif sc["kind"] == "device":
                base = means["dvc"][idx]
            elif sc["kind"] == "recorder":
                base = means["rec"][idx]
            elif sc["kind"] == "studio_only":
                base = np.where(sub.studio.values == 1, Ts, Ts.mean())
            A[idx] = base + noise - Ts.mean()
        F = MU[k] * (1 + K[k] * A)
        F[rng.random(len(s)) < MISSING_P] = np.nan
        feats[k] = F
    return feats


# ---------------------------------------------------------------- linear algebra helpers

def basis(X, tol=1e-9):
    if X.shape[1] == 0:
        return np.zeros((X.shape[0], 0))
    U, S, _ = np.linalg.svd(X, full_matrices=False)
    return U[:, S > tol * S.max()]


def rss(Q, Y):
    R = Y - Q @ (Q.T @ Y)
    return (R ** 2).sum(axis=0)


def ols_slope(X, y, col):
    """OLS of y on X; returns coefficient and SE of column col."""
    beta, *_ = np.linalg.lstsq(X, y, rcond=None)
    resid = y - X @ beta
    df = X.shape[0] - np.linalg.matrix_rank(X)
    if df < 1:
        return np.nan, np.nan
    s2 = resid @ resid / df
    cov = s2 * np.linalg.pinv(X.T @ X)
    return beta[col], math.sqrt(max(cov[col, col], 0))


def dersimonian_laird(b, se):
    ok = np.isfinite(b) & np.isfinite(se) & (se > 0)
    b, se = b[ok], se[ok]
    if len(b) < 2:
        return np.nan, np.nan
    w = 1 / se ** 2
    bf = (w * b).sum() / w.sum()
    Q = (w * (b - bf) ** 2).sum()
    tau2 = max(0.0, (Q - (len(b) - 1)) / (w.sum() - (w ** 2).sum() / w.sum()))
    ws = 1 / (se ** 2 + tau2)
    return (ws * b).sum() / ws.sum(), math.sqrt(1 / ws.sum())


# ---------------------------------------------------------------- G1-A

def g1a(rng, s, feats):
    per = []
    for sp, idx in s.groupby("species").indices.items():
        sub = s.iloc[idx]
        F = np.column_stack([feats["F1"][idx], feats["F4"][idx]])
        cc = np.isfinite(F).all(axis=1)
        sub, F = sub[cc], F[cc]
        y = sub["T"].values
        n = len(y)
        recs = sub.rec.values
        rec_d = pd.get_dummies(sub.rec).values.astype(float)
        meth_d = pd.get_dummies(sub.method).values.astype(float)
        Z0 = np.column_stack([rec_d, meth_d, season_tod(sub)])
        Q0, Q1 = basis(Z0), basis(np.column_stack([Z0, F]))
        q, df1 = Q1.shape[1] - Q0.shape[1], n - Q1.shape[1]
        rec = dict(species=sp, n=n, valid=q >= 1 and df1 >= 2)
        # slopes in %/°C: feature ~ T + Z0
        Xs = np.column_stack([Z0, y])
        for j, k in enumerate(("F1", "F4")):
            b, se = ols_slope(Xs, F[:, j], Xs.shape[1] - 1)
            m = F[:, j].mean()
            rec[f"slope_{k}"], rec[f"se_{k}"] = 100 * b / m, 100 * se / m
        if not rec["valid"]:
            per.append(rec)
            continue
        Fstat = lambda Y: ((rss(Q0, Y) - rss(Q1, Y)) / q) / (rss(Q1, Y) / df1)
        rec["F_obs"] = Fstat(y[:, None])[0]
        yhat0 = Q0 @ (Q0.T @ y)
        e0 = y - yhat0
        # P0: permute residuals within recorder
        keys = rng.random((N_PERM_A, n)) + pd.factorize(recs)[0][None, :]
        perm0 = np.argsort(keys, axis=1)
        rec["F_P0"] = Fstat(yhat0[:, None] + e0[perm0].T)
        # P1: block permutation, blocks = recorder × month, rows already time-ordered within recorder
        blocks = (sub.rec + "|" + sub.month).values
        rec["n_blocks"] = len(np.unique(blocks))
        if rec["n_blocks"] >= 5:
            bcode = pd.factorize(blocks)[0]
            rcode = pd.factorize(recs)[0]
            order = np.arange(n)
            Y1 = np.empty((n, N_PERM_A))
            for p in range(N_PERM_A):
                bkey = rng.random(bcode.max() + 1)
                seq = np.lexsort((order, bkey[bcode], rcode))  # residual sequence after shuffling block order
                Y1[:, p] = yhat0 + e0[seq]                    # positions: original time order per recorder
            rec["F_P1"] = Fstat(Y1)
        # P2: parametric AR(1) null
        same = recs[1:] == recs[:-1]
        a, b = e0[:-1][same], e0[1:][same]
        rho_hat = float(np.clip(np.corrcoef(a, b)[0, 1], -0.95, 0.95)) if same.sum() > 2 and a.std() > 0 and b.std() > 0 else 0.0
        sd_hat = math.sqrt(rss(Q0, y[:, None])[0] / max(n - Q0.shape[1], 1))
        Y2 = np.column_stack([yhat0 + ar1_noise(rng, recs, rho_hat, sd_hat) for _ in range(N_PERM_A)])
        rec["F_P2"] = Fstat(Y2)
        rec["rho_hat"] = rho_hat
        per.append(rec)

    out = {}
    pooled = {}
    for k in ("F1", "F4"):
        b = np.array([r[f"slope_{k}"] for r in per])
        se = np.array([r[f"se_{k}"] for r in per])
        est, sep = dersimonian_laird(b, se)
        pooled[k] = (est, sep)
        out[f"pooled_{k}"], out[f"pooled_se_{k}"] = est, sep
    ci_excl0 = any(np.isfinite(pooled[k][0]) and abs(pooled[k][0]) - 1.96 * pooled[k][1] > 0 for k in ("F1", "F4"))
    tost_both = all(np.isfinite(pooled[k][0]) and abs(pooled[k][0]) + 1.645 * pooled[k][1] < TOST_MARGIN for k in ("F1", "F4"))
    for proc in ("P0", "P1", "P2"):
        valid = [r for r in per if r["valid"] and f"F_{proc}" in r]
        if len(valid) < 4:
            out[f"A_{proc}_p"], out[f"A_{proc}"] = np.nan, "UNRESOLVED"
            continue
        S_obs = sum(r["F_obs"] for r in valid)
        S_null = np.sum([r[f"F_{proc}"] for r in valid], axis=0)
        p = (1 + (S_null >= S_obs).sum()) / (N_PERM_A + 1)
        out[f"A_{proc}_p"] = p
        out[f"A_{proc}"] = "PASS" if (p < 0.05 and ci_excl0) else ("FAIL" if tost_both else "UNRESOLVED")
    return out


IDENT = dict(min_q=2, min_df=5, min_informative=10, min_coverage=0.30)  # proposed rev-3 identifiability rule


def g1a_repair(rng, s, feats, ident_rules=False):
    """S0b R-A: M0 with recorder × device cell fixed effects; block permutation (cell × month) within cell.
    ident_rules=True additionally marks a species invalid when the proposed identifiability rule fails."""
    per = []
    for sp, idx in s.groupby("species").indices.items():
        sub = s.iloc[idx].copy()
        F = np.column_stack([feats["F1"][idx], feats["F4"][idx]])
        cc = np.isfinite(F).all(axis=1)
        sub, F = sub[cc], F[cc]
        sub["cell"] = sub.rec + "|" + sub.dvc
        order = np.lexsort((sub.dt.values, sub.cell.values))  # contiguous cells, time order inside
        sub, F = sub.iloc[order], F[order]
        y = sub["T"].values
        n = len(y)
        cells = sub.cell.values
        cell_d = pd.get_dummies(sub.cell).values.astype(float)
        meth_d = pd.get_dummies(sub.method).values.astype(float)
        Z0 = np.column_stack([cell_d, meth_d, season_tod(sub)])
        Q0, Q1 = basis(Z0), basis(np.column_stack([Z0, F]))
        q, df1 = Q1.shape[1] - Q0.shape[1], n - Q1.shape[1]
        rec = dict(valid=q >= 1 and df1 >= 2)
        Xs = np.column_stack([Z0, y])
        for j, k in enumerate(("F1", "F4")):
            b, se = ols_slope(Xs, F[:, j], Xs.shape[1] - 1)
            m = F[:, j].mean()
            rec[f"slope_{k}"], rec[f"se_{k}"] = 100 * b / m, 100 * se / m
        blocks = (sub.cell + "|" + sub.month).values
        if ident_rules:
            c = sub.groupby("cell")["T"].agg(["size", "nunique"])
            informative = int(c[(c["size"] >= 2) & (c["nunique"] >= 2)]["size"].sum())
            nb = pd.Series(blocks).groupby(cells).nunique()
            coverage = float((pd.Series(cells).map(nb) >= 2).mean())
            rec["valid"] = rec["valid"] and q >= IDENT["min_q"] and df1 >= IDENT["min_df"] \
                and informative >= IDENT["min_informative"] and coverage >= IDENT["min_coverage"]
        if rec["valid"] and len(np.unique(blocks)) >= 5:
            Fstat = lambda Y: ((rss(Q0, Y) - rss(Q1, Y)) / q) / (rss(Q1, Y) / df1)
            rec["F_obs"] = Fstat(y[:, None])[0]
            yhat0 = Q0 @ (Q0.T @ y)
            e0 = y - yhat0
            bcode, ccode, pos = pd.factorize(blocks)[0], pd.factorize(cells)[0], np.arange(n)
            Y1 = np.empty((n, N_PERM_A))
            for p in range(N_PERM_A):
                bkey = rng.random(bcode.max() + 1)
                Y1[:, p] = yhat0 + e0[np.lexsort((pos, bkey[bcode], ccode))]
            rec["F_P1R"] = Fstat(Y1)
        per.append(rec)
    out = {}
    pooled = {}
    for k in ("F1", "F4"):
        est, sep = dersimonian_laird(np.array([r[f"slope_{k}"] for r in per]), np.array([r[f"se_{k}"] for r in per]))
        pooled[k] = (est, sep)
        out[f"pooledR_{k}"], out[f"pooledR_se_{k}"] = est, sep
    ci_excl0 = any(np.isfinite(pooled[k][0]) and abs(pooled[k][0]) - 1.96 * pooled[k][1] > 0 for k in ("F1", "F4"))
    tost_both = all(np.isfinite(pooled[k][0]) and abs(pooled[k][0]) + 1.645 * pooled[k][1] < TOST_MARGIN for k in ("F1", "F4"))
    valid = [r for r in per if "F_P1R" in r]
    out["n_valid_P1R"] = len(valid)
    if len(valid) < 4:
        out["A_P1R_p"], out["A_P1R"] = np.nan, "UNRESOLVED"
        return out
    S_obs = sum(r["F_obs"] for r in valid)
    S_null = np.sum([r["F_P1R"] for r in valid], axis=0)
    p = (1 + (S_null >= S_obs).sum()) / (N_PERM_A + 1)
    out["A_P1R_p"] = p
    out["A_P1R"] = "PASS" if (p < 0.05 and ci_excl0) else ("FAIL" if tost_both else "UNRESOLVED")
    return out


# ---------------------------------------------------------------- G1-P

def ridge_multi(Xf, Yf, Xp, alpha):
    mu, sd = Xf.mean(0), Xf.std(0)
    sd[sd == 0] = 1.0
    Xs, Xps = (Xf - mu) / sd, (Xp - mu) / sd
    ym = Yf.mean(0)
    B = np.linalg.solve(Xs.T @ Xs + alpha * np.eye(Xs.shape[1]), Xs.T @ (Yf - ym))
    return Xps @ B + ym


def ridge_path(Xf, Yf, Xp):
    """Predictions for every α in ALPHAS from one eigendecomposition: shape (n_alpha, n_pred, m).
    Identical to calling ridge_multi once per α."""
    mu, sd = Xf.mean(0), Xf.std(0)
    sd[sd == 0] = 1.0
    Xs, Xps = (Xf - mu) / sd, (Xp - mu) / sd
    ym = Yf.mean(0)
    lam, V = np.linalg.eigh(Xs.T @ Xs)
    XtY = V.T @ (Xs.T @ (Yf - ym))          # p × m
    XpV = Xps @ V                            # n_pred × p
    return np.stack([XpV @ (XtY / (lam + a)[:, None]) + ym for a in ALPHAS])


def ridge_loro(build, fit_idx, groups, Y, pred_idx):
    """Ridge with α chosen per column by inner leave-one-group-out. build(fit, pred) -> (Xf, Xp)."""
    ug = np.unique(groups[fit_idx])
    m = Y.shape[1]
    if len(ug) >= 2:
        sse = np.zeros((len(ALPHAS), m))
        for g in ug:
            inner_f = fit_idx[groups[fit_idx] != g]
            inner_p = fit_idx[groups[fit_idx] == g]
            Xf, Xp = build(inner_f, inner_p)
            sse += ((ridge_path(Xf, Y[inner_f], Xp) - Y[inner_p][None]) ** 2).sum(1)
        choice = sse.argmin(0)
    else:
        choice = np.full(m, 2)
    Xf, Xp = build(fit_idx, pred_idx)
    path = ridge_path(Xf, Y[fit_idx], Xp)
    return path[choice, :, np.arange(m)].T


def g1p(rng, s, feats):
    rows = []  # one per evaluated held-out session
    c3_rows = []
    quality_limited = {}
    for sp, idx in s.groupby("species").indices.items():
        sub = s.iloc[idx].reset_index(drop=True)
        F = np.column_stack([feats["F1"][idx], feats["F4"][idx]])
        cc = np.isfinite(F).all(axis=1)
        quality_limited[sp] = (~cc).mean() > 0.30
        recs = sub.rec.values
        y = sub["T"].values
        ctx = ctx_matrix(sub)
        log_smp = np.log2(sub.smp.values.astype(float))
        dvc = sub.dvc.values

        def b_ac(f, p):
            return F[f], F[p]

        def b_c2a(f, p):
            return ctx[f], ctx[p]

        def b_c2b(f, p):
            keep = [d for d, n in pd.Series(dvc[f]).value_counts().items() if n >= 5 and d != "UNKNOWN"]
            def enc(ix):
                return np.column_stack([ctx[ix], log_smp[ix]] + [(dvc[ix] == d).astype(float) for d in keep])
            return enc(f), enc(p)

        for r in np.unique(recs):
            tr = np.where((recs != r) & cc)[0]
            te = np.where((recs == r) & cc)[0]
            if len(tr) < 5 or len(te) == 0:
                continue
            te = te[(y[te] >= y[tr].min()) & (y[te] <= y[tr].max())]
            if len(te) == 0:
                continue
            # C3 targets: T permuted within training recorders
            rcode_tr = pd.factorize(recs[tr])[0]
            within = np.argsort(rng.random((N_PERM_C3, len(tr))) + rcode_tr[None, :], axis=1)
            Yp = np.repeat(y[:, None], N_PERM_C3, axis=1)
            Yp[tr, :] = y[tr][within].T
            Y = np.column_stack([y, Yp])
            pa = ridge_loro(b_ac, tr, recs, Y, te)
            p2a = ridge_loro(b_c2a, tr, recs, y[:, None], te)[:, 0]
            p2b = ridge_loro(b_c2b, tr, recs, y[:, None], te)[:, 0]
            for j, i in enumerate(te):
                rows.append(dict(species=sp, rec=r, T=y[i], A=pa[j, 0], C1=y[tr].mean(), C2a=p2a[j], C2b=p2b[j]))
            c3_rows.append((sp, np.abs(pa[:, 1:] - y[te][:, None]).sum(0), len(te)))

    ev = pd.DataFrame(rows)
    out = {}
    if ev.empty:
        out["P"] = "UNRESOLVED"
        return out
    counts = ev.groupby("species").agg(n=("T", "size"), folds=("rec", "nunique"))
    evaluable = [sp for sp in counts.index if counts.loc[sp, "n"] >= 20 and counts.loc[sp, "folds"] >= 3
                 and not quality_limited[sp]]
    out["n_evaluable"] = len(evaluable)
    ev = ev[ev.species.isin(evaluable)]
    if len(evaluable) < 4:
        out["P"] = "UNRESOLVED"
        return out
    for m in ("A", "C1", "C2a", "C2b"):
        ev[f"e_{m}"] = (ev[m] - ev["T"]).abs()
    mae = ev.groupby("species")[["e_A", "e_C1", "e_C2a", "e_C2b"]].mean()
    out["P1"] = (mae.e_C1 - mae.e_A).mean()
    out["P2"] = (mae.e_C2b - mae.e_A).mean()
    out["P2a"] = (mae.e_C2a - mae.e_A).mean()
    # recorder-cluster bootstrap (global over recorders)
    rec_ids, inv = np.unique(ev.rec.values, return_inverse=True)
    W = rng.multinomial(len(rec_ids), np.full(len(rec_ids), 1 / len(rec_ids)), size=N_BOOT)[:, inv]  # B × rows
    sp_codes, sp_inv = np.unique(ev.species.values, return_inverse=True)
    boots = {}
    for name, a, b in (("P1", "e_C1", "e_A"), ("P2", "e_C2b", "e_A")):
        d = ev[a].values - ev[b].values
        num = np.zeros((N_BOOT, len(sp_codes)))
        den = np.zeros((N_BOOT, len(sp_codes)))
        for j in range(len(sp_codes)):
            cols = sp_inv == j
            num[:, j] = W[:, cols] @ d[cols]
            den[:, j] = W[:, cols].sum(1)
        with np.errstate(invalid="ignore", divide="ignore"):
            per_sp = np.where(den > 0, num / den, np.nan)
        macro = np.nanmean(per_sp, axis=1)
        boots[name] = (np.nanpercentile(macro, 2.5), np.nanpercentile(macro, 97.5))
        out[f"{name}_lo"], out[f"{name}_hi"] = boots[name]
        # S0b R-P interval candidates (I1 = the percentile interval above); no extra random draws
        G = len(rec_ids)
        theta = out[name]
        tq = t_dist.ppf(0.975, G - 1)
        out[f"{name}_I2_lo"], out[f"{name}_I2_hi"] = np.nanpercentile(macro, 1.25), np.nanpercentile(macro, 98.75)
        jk = []
        for g in range(G):
            keep = inv != g
            per = [d[keep & (sp_inv == j)].mean() for j in range(len(sp_codes)) if (keep & (sp_inv == j)).any()]
            jk.append(np.mean(per))
        jk = np.array(jk)
        se_jk = math.sqrt((G - 1) / G * ((jk - jk.mean()) ** 2).sum())
        out[f"{name}_I3_lo"], out[f"{name}_I3_hi"] = theta - tq * se_jk, theta + tq * se_jk
        se_b = np.nanstd(macro, ddof=1) * math.sqrt(G / (G - 1))
        out[f"{name}_I4_lo"], out[f"{name}_I4_hi"] = theta - tq * se_b, theta + tq * se_b
    # C3: macro MAE of acoustic vs each permutation
    c3 = {}
    for sp, abs_sum, n in c3_rows:
        if sp in evaluable:
            c3.setdefault(sp, [np.zeros(N_PERM_C3), 0])
            c3[sp][0] += abs_sum
            c3[sp][1] += n
    macro_c3 = np.mean([v[0] / v[1] for v in c3.values()], axis=0)
    out["C3_rank"] = (mae.e_A.mean() < macro_c3).mean()
    passed = out["P1_lo"] > DELTA_PRED and out["P2_lo"] > 0 and out["C3_rank"] >= 0.95
    out["P"] = "PASS" if passed else ("FAIL" if out["P1_hi"] < DELTA_PRED else "UNRESOLVED")
    for iv in ("I2", "I3", "I4"):
        ok = out[f"P1_{iv}_lo"] > DELTA_PRED and out[f"P2_{iv}_lo"] > 0 and out["C3_rank"] >= 0.95
        out[f"P_{iv}"] = "PASS" if ok else ("FAIL" if out[f"P1_{iv}_hi"] < DELTA_PRED else "UNRESOLVED")
    return out


# ---------------------------------------------------------------- driver

CTX = {}


def init(s, sigmas, nuis_fit, means):
    CTX.update(s=s, sigmas=sigmas, nuis_fit=nuis_fit, means=means)


def run_one(args):
    scen, rep = args
    rng = np.random.default_rng([0, list(SCENARIOS).index(scen), rep])
    s = CTX["s"]
    feats = make_features(rng, s, SCENARIOS[scen], CTX["sigmas"], CTX["nuis_fit"], CTX["means"])
    out = dict(scenario=scen, rep=rep)
    out.update(g1a(rng, s, feats))
    out.update(g1p(rng, s, feats))
    # S0b: separate stream so every S0 quantity above is reproduced exactly
    out.update(g1a_repair(np.random.default_rng([0, list(SCENARIOS).index(scen), rep, 1]), s, feats))
    return out


def prepare(s):
    sigmas = {}
    for delta in (0.5, 1.0, 1.5, 2.0):
        sigmas[delta] = {sp: calibrate_sigma(g["T"].values, delta) for sp, g in s.groupby("species")}
    nuis_fit = np.empty(len(s))
    for sp, idx in s.groupby("species").indices.items():
        sub = s.iloc[idx]
        X = np.column_stack([np.ones(len(sub)), sub.studio, season_tod(sub)])
        beta, *_ = np.linalg.lstsq(X, sub["T"].values, rcond=None)
        nuis_fit[idx] = X @ beta
    means = {"dvc": np.where(s.dvc == "UNKNOWN", s.groupby("species")["T"].transform("mean"),
                             s.groupby("dvc")["T"].transform("mean")),
             "rec": s.groupby("rec")["T"].transform("mean").values}
    return sigmas, nuis_fit, means


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--reps", type=int, default=1000)
    p.add_argument("--scenarios", default=",".join(SCENARIOS))
    p.add_argument("--workers", type=int, default=14)
    p.add_argument("--out", default="runs/g1/s0")
    args = p.parse_args()
    s = load_cohort()
    sigmas, nuis_fit, means = prepare(s)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    pd.DataFrame(sigmas).to_csv(out / "sigma_by_species.csv")
    print(f"cohort species-sessions {len(s)}, unique sessions {s.session.nunique()}", flush=True)
    t0 = time.time()
    with Pool(args.workers, initializer=init, initargs=(s, sigmas, nuis_fit, means)) as pool:
        for sc in args.scenarios.split(","):
            part = out / f"replicates_{sc}.csv"
            if part.exists():  # checkpoint: one file per finished scenario
                print(f"{sc}: cached", flush=True)
                continue
            res = []
            for i, r in enumerate(pool.imap_unordered(run_one, [(sc, k) for k in range(args.reps)], chunksize=4), 1):
                res.append(r)
                if i % 250 == 0:
                    print(f"{sc}: {i}/{args.reps} ({time.time() - t0:.0f}s)", flush=True)
            pd.DataFrame(res).sort_values("rep").to_csv(part, index=False)
            print(f"{sc}: done ({time.time() - t0:.0f}s)", flush=True)
    parts = [pd.read_csv(out / f"replicates_{sc}.csv") for sc in args.scenarios.split(",")]
    pd.concat(parts).to_csv(out / "replicates.csv", index=False)
    print(f"all done in {time.time() - t0:.0f}s", flush=True)


if __name__ == "__main__":
    main()
