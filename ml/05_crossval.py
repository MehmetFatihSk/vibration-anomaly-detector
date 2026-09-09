#!/usr/bin/env python3
"""K-katlamali capraz dogrulama.

SORUN: tek ayirmada elimizde yalnizca 8 tutulan saglikli kayit kaliyor.
Yanlis alarm orani %12.5'lik adimlarla olculuyor - raporlanabilir bir
sayi degil.

COZUM: 49 saglikli kaydi K katmana bol. Her turda bir katman test,
bir katman dogrulama, geri kalani egitim. Sonunda HER saglikli kayit
tam bir kez test edilmis olur; yanlis alarm orani 49 uzerinden cikar.

Ariza kayitlari her turda yeniden degerlendirilir ve ortalanir.
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K, SEED, CONSECUTIVE_ON = 7, 42, 2
FEATURE_NAMES = tr.FEATURE_NAMES


def alarm(errors, thr_on, thr_off):
    on = 0
    for e in errors:
        if e > thr_on:
            on += 1
            if on >= CONSECUTIVE_ON:
                return True
        else:
            on = 0
    return False


def crossval_baseline(cols, X, y, fid, target_fpr):
    """RMS 3-sigma baseline - AE ILE AYNI kosullarda.

    Adil karsilastirma icin esik sabit 3.0 degil, AE'de oldugu gibi
    saglikli DOGRULAMA setinden hedef yanlis alarm oranina gore secilir.
    Ayni histerezis, ayni kayit bazli degerlendirme."""
    Xs = X[:, cols]
    rms_idx = [i for i, c in enumerate(cols) if FEATURE_NAMES[c].endswith("rms")]
    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K)

    fp_total = fp_n = 0
    det = {1: [], 2: []}
    for k in range(K):
        te_f, va_f = folds[k], folds[(k + 1) % K]
        tr_f = np.concatenate([folds[j] for j in range(K) if j not in (k, (k + 1) % K)])
        sel = lambda fs: (y == 0) & np.isin(fid, fs)

        base = Xs[sel(tr_f)][:, rms_idx]
        mu, sd = base.mean(axis=0), base.std(axis=0); sd[sd < 1e-8] = 1.0
        score = lambda a: np.max(np.abs((a[:, rms_idx] - mu) / sd), axis=1)

        thr_on = float(np.quantile(score(Xs[sel(va_f)]), 1 - target_fpr))
        thr_off = thr_on * 0.6
        s_all = score(Xs)

        for f in te_f:
            fp_total += alarm(s_all[fid == f], thr_on, thr_off); fp_n += 1
        for c in (1, 2):
            files = np.unique(fid[y == c])
            det[c].append(np.mean([alarm(s_all[fid == f], thr_on, thr_off) for f in files]))
    return fp_total / fp_n, np.mean(det[1]), np.mean(det[2]), np.std(det[1]), np.std(det[2])


def crossval(name, cols, X, y, fid, target_fpr):
    Xs = X[:, cols]
    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0])
    rng.shuffle(healthy)
    folds = np.array_split(healthy, K)

    fp_total = fp_n = 0
    det = {1: [], 2: []}

    for k in range(K):
        te_f = folds[k]
        va_f = folds[(k + 1) % K]
        tr_f = np.concatenate([folds[j] for j in range(K) if j not in (k, (k + 1) % K)])

        sel = lambda fs: (y == 0) & np.isin(fid, fs)
        xtr_raw = Xs[sel(tr_f)]
        mu = xtr_raw.mean(axis=0); sd = xtr_raw.std(axis=0); sd[sd < 1e-8] = 1.0
        norm = lambda a: (a - mu) / sd

        dims = [len(cols)] + tr.DIMS + [len(cols)]
        params = tr.init_params(dims, rng)
        params, _ = tr.adam_train(params, norm(xtr_raw), norm(Xs[sel(va_f)]),
                                  tr.EPOCHS, tr.LR, tr.PATIENCE, rng)

        err_va = tr.recon_error(params, norm(Xs[sel(va_f)]))
        thr_on = float(np.quantile(err_va, 1 - target_fpr))
        thr_off = thr_on * 0.6

        err_all = tr.recon_error(params, norm(Xs))
        for f in te_f:
            fp_total += alarm(err_all[fid == f], thr_on, thr_off); fp_n += 1
        for c in (1, 2):
            files = np.unique(fid[y == c])
            det[c].append(np.mean([alarm(err_all[fid == f], thr_on, thr_off) for f in files]))

    return fp_total / fp_n, np.mean(det[1]), np.mean(det[2]), np.std(det[1]), np.std(det[2])


def main() -> int:
    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64), d["y"], d["file_id"]

    print(f"{K}-katlamali capraz dogrulama, {len(np.unique(fid[y==0]))} saglikli kayit\n")
    print(f"{'yontem':16s}{'hedef':>7s}{'YANLIS ALARM':>14s}{'imbalance':>18s}{'h-misalign':>18s}")
    print("-" * 68)
    rows = []
    for name, cols in (("tum", list(range(12))), ("x_siz", list(range(4, 12)))):
        for fpr in (0.05, 0.01):
            rows.append((f"AE {name}", fpr) + crossval(name, cols, X, y, fid, fpr))
    for name, cols in (("tum", list(range(12))), ("x_siz", list(range(4, 12)))):
        for fpr in (0.05, 0.01):
            rows.append((f"RMS-3sig {name}", fpr) + crossval_baseline(cols, X, y, fid, fpr))

    for tag, fpr, fp, d1, d2, s1, s2 in rows:
        print(f"{tag:16s}{fpr*100:6.0f}%{fp*100:13.1f}%"
              f"{d1*100:13.1f}%±{s1*100:3.0f}{d2*100:13.1f}%±{s2*100:3.0f}")
    print("\n(yanlis alarm 49 saglikli kaydin tamami uzerinden; tespit oranlari "
          f"{K} tur ortalamasi ± standart sapma)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
