#!/usr/bin/env python3
"""Saf NumPy autoencoder egitimi (12 -> 8 -> 4 -> 8 -> 12).

TASARIM
  * Model YALNIZCA SAGLIKLI veriyle egitilir. Anomali tanimi geregi:
    "normali yeniden uretmeyi ogren, uretemedigini anomali say."
  * Ayirma PENCERE bazli degil KAYIT bazlidir. Ayni kaydin pencereleri
    hem egitime hem teste girerse sonuc sisen bir yalan olur.
  * Standartlastirma (ortalama/std) YALNIZCA egitim setinden hesaplanir
    ve C tarafina da aktarilir - cihaz ayni donusumu yapmak zorunda.
  * Esik, saglikli DOGRULAMA setinden secilir: hedef yanlis alarm
    oranini sabitleyip tespit oranini olcuyoruz. Tersi (esigi test
    setine gore secmek) sonucu sisirir.

CIKTI: ml/artifacts/model_<varyant>.npz
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent
ART  = ROOT / "artifacts"

SEED    = 42
DIMS    = [8, 4, 8]        # gizli katmanlar; giris/cikis boyutu veriden gelir
EPOCHS  = 4000
LR      = 3e-3
PATIENCE = 400

FEATURE_NAMES = [f"{a}.{k}" for a in "xyz" for k in ("rms", "p2p", "crest", "zcr")]
CLASS_NAMES   = {0: "saglikli", 1: "imbalance", 2: "h-misalign"}


# ----------------------------------------------------------------- model

def init_params(dims: list[int], rng: np.random.Generator):
    params = []
    for i in range(len(dims) - 1):
        # He baslatma: ReLU icin uygun olcek
        W = rng.normal(0.0, np.sqrt(2.0 / dims[i]), (dims[i], dims[i + 1]))
        b = np.zeros(dims[i + 1])
        params.append([W, b])
    return params


def forward(params, x):
    """Gizli katmanlarda ReLU, cikis katmani dogrusal."""
    acts, pre = [x], []
    h = x
    for i, (W, b) in enumerate(params):
        z = h @ W + b
        pre.append(z)
        h = np.maximum(z, 0.0) if i < len(params) - 1 else z
        acts.append(h)
    return acts, pre


def backward(params, acts, pre, x):
    out = acts[-1]
    n   = x.shape[0] * x.shape[1]
    d   = 2.0 * (out - x) / n           # dL/dz_son (cikis dogrusal)

    grads = [None] * len(params)
    for i in reversed(range(len(params))):
        W, _ = params[i]
        grads[i] = [acts[i].T @ d, d.sum(axis=0)]
        if i > 0:
            d = (d @ W.T) * (pre[i - 1] > 0)   # ReLU turevi
    return grads


def adam_train(params, xtr, xval, epochs, lr, patience, rng):
    m = [[np.zeros_like(p) for p in layer] for layer in params]
    v = [[np.zeros_like(p) for p in layer] for layer in params]
    b1, b2, eps = 0.9, 0.999, 1e-8

    best, best_params, wait = np.inf, None, 0
    for t in range(1, epochs + 1):
        acts, pre = forward(params, xtr)
        grads = backward(params, acts, pre, xtr)

        for li in range(len(params)):
            for pi in range(2):
                g = grads[li][pi]
                m[li][pi] = b1 * m[li][pi] + (1 - b1) * g
                v[li][pi] = b2 * v[li][pi] + (1 - b2) * g * g
                mh = m[li][pi] / (1 - b1 ** t)
                vh = v[li][pi] / (1 - b2 ** t)
                params[li][pi] -= lr * mh / (np.sqrt(vh) + eps)

        if t % 20 == 0 or t == 1:
            vl = float(np.mean((forward(params, xval)[0][-1] - xval) ** 2))
            if vl < best - 1e-7:
                best, wait = vl, 0
                best_params = [[p.copy() for p in layer] for layer in params]
            else:
                wait += 20
                if wait >= patience:
                    print(f"    erken durdurma @ epoch {t}, en iyi val MSE {best:.5f}")
                    break
    return best_params if best_params is not None else params, best


def recon_error(params, x):
    return np.mean((forward(params, x)[0][-1] - x) ** 2, axis=1)


# ----------------------------------------------------------------- degerlendirme

def evaluate(name, cols, X, y, fid, rng):
    print(f"\n{'='*70}\nVARYANT: {name}   ({len(cols)} oznitelik: "
          f"{', '.join(FEATURE_NAMES[c] for c in cols)})\n{'='*70}")

    Xs = X[:, cols]

    # --- KAYIT bazli ayirma (saglikli kayitlar) ---
    healthy_files = np.unique(fid[y == 0])
    rng.shuffle(healthy_files)
    n = len(healthy_files)
    tr_f = set(healthy_files[: int(0.70 * n)])
    va_f = set(healthy_files[int(0.70 * n): int(0.85 * n)])
    te_f = set(healthy_files[int(0.85 * n):])

    sel = lambda fs: (y == 0) & np.isin(fid, list(fs))
    xtr_raw, xva_raw, xte_raw = Xs[sel(tr_f)], Xs[sel(va_f)], Xs[sel(te_f)]
    print(f"saglikli kayit: egitim {len(tr_f)} / dogrulama {len(va_f)} / test {len(te_f)}")
    print(f"saglikli pencere: {len(xtr_raw)} / {len(xva_raw)} / {len(xte_raw)}")

    # --- standartlastirma: YALNIZCA egitim setinden ---
    mu  = xtr_raw.mean(axis=0)
    sd  = xtr_raw.std(axis=0)
    sd[sd < 1e-8] = 1.0
    norm = lambda a: (a - mu) / sd

    xtr, xva, xte = norm(xtr_raw), norm(xva_raw), norm(xte_raw)

    # --- egitim ---
    dims = [len(cols)] + DIMS + [len(cols)]
    params = init_params(dims, rng)
    params, val_mse = adam_train(params, xtr, xva, EPOCHS, LR, PATIENCE, rng)
    n_par = sum(W.size + b.size for W, b in params)
    print(f"parametre sayisi: {n_par}")

    # --- esik: saglikli DOGRULAMA setinden, hedef yanlis alarm oranina gore ---
    err_va = recon_error(params, xva)
    results = {}
    for fpr in (0.05, 0.01):
        thr = float(np.quantile(err_va, 1 - fpr))
        row = {}
        # tutulan saglikli test seti -> gercek yanlis alarm orani
        row["saglikli (yanlis alarm)"] = float(np.mean(recon_error(params, xte) > thr))
        for c in (1, 2):
            e = recon_error(params, norm(Xs[y == c]))
            row[CLASS_NAMES[c]] = float(np.mean(e > thr))
        results[fpr] = (thr, row)

    # --- BASELINE: RMS 3-sigma (egitim saglikli istatistiginden) ---
    rms_cols = [i for i, c in enumerate(cols) if FEATURE_NAMES[c].endswith("rms")]
    zsc = lambda a: np.max(np.abs((a[:, rms_cols] - mu[rms_cols]) / sd[rms_cols]), axis=1)
    base = {"saglikli (yanlis alarm)": float(np.mean(zsc(xte_raw) > 3.0))}
    for c in (1, 2):
        base[CLASS_NAMES[c]] = float(np.mean(zsc(Xs[y == c]) > 3.0))

    # --- rapor ---
    print(f"\n{'':26s}{'AE @5% FPR':>12s}{'AE @1% FPR':>12s}{'RMS 3-sigma':>13s}")
    for k in ("saglikli (yanlis alarm)", "imbalance", "h-misalign"):
        print(f"{k:26s}{results[0.05][1][k]*100:11.1f}%{results[0.01][1][k]*100:11.1f}%"
              f"{base[k]*100:12.1f}%")

    np.savez(ART / f"model_{name}.npz",
             **{f"W{i}": W for i, (W, _) in enumerate(params)},
             **{f"b{i}": b for i, (_, b) in enumerate(params)},
             mu=mu, sd=sd, cols=np.asarray(cols),
             thr05=results[0.05][0], thr01=results[0.01][0],
             # Degerlendirmenin egitim kayitlarini gormemesi icin ayrim saklanir
             train_files=np.asarray(sorted(tr_f)),
             val_files=np.asarray(sorted(va_f)),
             test_files=np.asarray(sorted(te_f)))
    return results


def main() -> int:
    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64), d["y"], d["file_id"]
    print(f"pencere {X.shape[0]}, oznitelik {X.shape[1]}, kayit {fid.max()+1}")

    evaluate("tum",   list(range(12)),  X, y, fid, np.random.default_rng(SEED))
    evaluate("x_siz", list(range(4, 12)), X, y, fid, np.random.default_rng(SEED))
    return 0


if __name__ == "__main__":
    sys.exit(main())
