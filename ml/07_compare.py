#!/usr/bin/env python3
"""Oznitelik kumelerini AYNI kosullarda karsilastirir (7-katlamali CV)."""
from __future__ import annotations
import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K, SEED, CONSECUTIVE_ON, TARGET_FPR = 7, 42, 2, 0.01


def alarm(e, on, off):
    c = 0
    for v in e:
        if v > on:
            c += 1
            if c >= CONSECUTIVE_ON: return True
        else:
            c = 0
    return False


def crossval(Xs, y, fid):
    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K)
    n = Xs.shape[1]
    # 03_train_autoencoder ile AYNI kural: gizli katman n, darbogaz n/2.
    # (n=8 icin 8-8-4-8-8, yani onceki kosularla birebir ayni mimari)
    dims = [n, n, max(2, n // 2), n, n]

    fp_t = fp_n = 0; det = {1: [], 2: []}
    for k in range(K):
        te_f, va_f = folds[k], folds[(k+1) % K]
        tr_f = np.concatenate([folds[j] for j in range(K) if j not in (k, (k+1) % K)])
        sel = lambda fs: (y == 0) & np.isin(fid, fs)

        xtr = Xs[sel(tr_f)]
        mu, sd = xtr.mean(0), xtr.std(0); sd[sd < 1e-8] = 1.0
        nrm = lambda a: (a - mu) / sd

        p = tr.init_params(dims, rng)
        p, _ = tr.adam_train(p, nrm(xtr), nrm(Xs[sel(va_f)]), tr.EPOCHS, tr.LR, tr.PATIENCE, rng)

        on = float(np.quantile(tr.recon_error(p, nrm(Xs[sel(va_f)])), 1 - TARGET_FPR))
        off = on * 0.6
        err = tr.recon_error(p, nrm(Xs))
        for f in te_f:
            fp_t += alarm(err[fid == f], on, off); fp_n += 1
        for c in (1, 2):
            det[c].append(np.mean([alarm(err[fid == f], on, off) for f in np.unique(fid[y == c])]))
    return fp_t/fp_n, np.mean(det[1]), np.mean(det[2])


def main():
    d = np.load(ART / "features_ext256.npz")
    T, Ht, He = d["T"].astype(np.float64), d["Htrue"].astype(np.float64), d["Hest"].astype(np.float64)
    y, fid = d["y"], d["file_id"]

    T8, Ht6, He6 = T[:, 4:], Ht[:, 3:], He[:, 3:]      # x ekseni haric
    logT = T8.copy(); logT[:, [0,1,4,5]] = np.log1p(logT[:, [0,1,4,5]])  # rms & p2p

    variants = [
        ("A zaman (mevcut)",          T8),
        ("B zaman + spektral(tahmin)", np.hstack([T8, He6])),
        ("C zaman + spektral(gercek)", np.hstack([T8, Ht6])),
    ]

    print(f"7-katlamali CV, hedef pencere-FPR %1, pencere={T.shape[0]}\n")
    print(f"{'varyant':28s}{'n':>3s}{'YANLIS ALARM':>14s}{'imbalance':>12s}{'h-misalign':>12s}")
    print("-" * 69)
    for name, X in variants:
        fp, d1, d2 = crossval(X, y, fid)
        print(f"{name:28s}{X.shape[1]:3d}{fp*100:13.1f}%{d1*100:11.1f}%{d2*100:11.1f}%")


if __name__ == "__main__":
    main()
