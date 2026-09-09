#!/usr/bin/env python3
"""Ucuz kaldiraclarin taranmasi: darbogaz boyutu, oznitelik secimi, karar kurali.

Karar kurali (CONSECUTIVE_ON) egitimden bagimsizdir, bu yuzden her
konfigurasyon icin model BIR KEZ egitilir ve kurallar hata dizisi
uzerinde sonradan uygulanir.
"""
from __future__ import annotations
import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K, SEED, TARGET_FPR = 7, 42, 0.01
NAMES = [f"{a}.{k}" for a in "xyz" for k in ("rms", "p2p", "crest", "zcr")]


def alarm(e, on, off, need):
    c = 0
    for v in e:
        if v > on:
            c += 1
            if c >= need: return True
        elif v < off:
            c = 0
        else:
            c = 0
    return False


def run(Xs, y, fid, bottleneck, needs):
    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K)
    n = Xs.shape[1]
    dims = [n, n, bottleneck, n, n]

    acc = {nd: {"fp": 0, "n": 0, 1: [], 2: []} for nd in needs}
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
        off, err = on * 0.6, tr.recon_error(p, nrm(Xs))
        for nd in needs:
            for f in te_f:
                acc[nd]["fp"] += alarm(err[fid == f], on, off, nd); acc[nd]["n"] += 1
            for c in (1, 2):
                acc[nd][c].append(np.mean([alarm(err[fid == f], on, off, nd)
                                           for f in np.unique(fid[y == c])]))
    return {nd: (a["fp"]/a["n"], np.mean(a[1]), np.mean(a[2])) for nd, a in acc.items()}


def main():
    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64), d["y"], d["file_id"]

    sets = {
        "8 oznitelik (y,z)":        list(range(4, 12)),
        "6 oznitelik (crest'siz)":  [4, 5, 7, 8, 9, 11],
        "4 oznitelik (rms,p2p)":    [4, 5, 8, 9],
    }
    needs = (2, 3)
    print(f"7-katlamali CV, hedef pencere-FPR %1\n")
    print(f"{'oznitelik':26s}{'darbogaz':>9s}{'ardisik':>8s}"
          f"{'YANLIS ALARM':>14s}{'imbalance':>11s}{'h-misalign':>12s}")
    print("-" * 80)
    for sname, cols in sets.items():
        for bn in (2, 4, 6):
            if bn >= len(cols): continue
            res = run(X[:, cols], y, fid, bn, needs)
            for nd in needs:
                fp, d1, d2 = res[nd]
                print(f"{sname:26s}{bn:9d}{nd:8d}{fp*100:13.1f}%{d1*100:10.1f}%{d2*100:11.1f}%")


if __name__ == "__main__":
    main()
