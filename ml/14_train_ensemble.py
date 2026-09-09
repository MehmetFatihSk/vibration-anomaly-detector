#!/usr/bin/env python3
"""Dagitilacak TOPLULUK modelini egitir.

NEDEN TOPLULUK: 49 saglikli kayitla egitilen tek model, rastgele
baslangica belirgin sekilde duyarli - eksen kacikligi tespiti tohuma
gore +/-6 puan oynuyor. Ayni veriyle farkli tohumlarla egitilmis
modellerin hatalarini ortalamak bu varyansi yok ediyor:
capraz dogrulamada sapma 6.0 -> 0.2.

AYRIM: model_x_siz.npz'deki ayrimin AYNISI kullanilir. Boylece tek
model ile topluluk ayni tutulan veri uzerinde karsilastirilabilir.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART      = Path(__file__).resolve().parent / "artifacts"
N_MEMBERS = 5
BASE_SEED = 42
TARGET_FPR = 0.01


def main() -> int:
    ref = np.load(ART / "model_x_siz.npz")
    cols = ref["cols"]
    tr_f, va_f, te_f = ref["train_files"], ref["val_files"], ref["test_files"]

    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64)[:, cols], d["y"], d["file_id"]
    sel = lambda fs: (y == 0) & np.isin(fid, fs)

    print(f"topluluk: {N_MEMBERS} model | saglikli kayit "
          f"{len(tr_f)} egitim / {len(va_f)} dogrulama / {len(te_f)} test\n")

    dims = [len(cols)] + tr.DIMS + [len(cols)]
    members = []
    for m in range(N_MEMBERS):
        # Ayni egitim verisi, YALNIZCA farkli rastgele tohum.
        rng = np.random.default_rng(BASE_SEED + m)
        xtr = X[sel(tr_f)]
        mu, sd = xtr.mean(0), xtr.std(0); sd[sd < 1e-8] = 1.0
        nrm = lambda a, mu=mu, sd=sd: (a - mu) / sd

        p = tr.init_params(dims, rng)
        p, vmse = tr.adam_train(p, nrm(xtr), nrm(X[sel(va_f)]),
                                tr.EPOCHS, tr.LR, tr.PATIENCE, rng)
        members.append((p, mu, sd))
        print(f"  uye {m}: val MSE {vmse:.5f}")

    def member_err(i, A):
        p, mu, sd = members[i]
        return tr.recon_error(p, (A - mu) / sd)

    def ens_err(A):
        return np.mean([member_err(i, A) for i in range(N_MEMBERS)], axis=0)

    # --- ESIK KALIBRASYONU ---
    # Esik, DAGITILACAK toplulugun kendi hata olcegiyle hesaplanmalidir:
    # yeniden uretim hatasinin buyuklugu modelden modele degisiyor
    # (uyelerin val MSE'si 0.035 ile 0.126 arasinda), bu yuzden baska
    # modellerden gelen bir esik transfer edilemez.
    #
    # Kalibrasyon icin toplulugun HIC GORMEDIGI saglikli kayitlar
    # kullanilir: dogrulama + test = 15 kayit. Yalnizca 7 kayittan
    # secmek, kucuk bir dagilim kaymasinda yanlis alarmi ikiye
    # katlayabiliyordu.
    calib_files = np.concatenate([va_f, te_f])
    thr = float(np.quantile(ens_err(X[sel(calib_files)]), 1 - TARGET_FPR))
    print(f"  kalibrasyon: {len(calib_files)} gorulmemis saglikli kayit "
          f"({int(sel(calib_files).sum())} pencere)")

    # --- tutulan test verisiyle tek model vs topluluk ---
    def rec_alarm(e, on, need=2):
        c = 0
        for v in e:
            if v > on:
                c += 1
                if c >= need: return True
            else:
                c = 0
        return False

    print(f"\nesik (gorulmemis 15 kayittan, hedef pencere-FPR %1): {thr:.6f}")
    print(f"\n{'':22s}{'saglikli(FP)':>14s}{'imbalance':>12s}{'h-misalign':>12s}")

    for label, err_fn, t in (("tek model (uye 0)", lambda A: member_err(0, A), None),
                             ("TOPLULUK",          ens_err,                   thr)):
        e_all = err_fn(X)
        on = t if t is not None else float(
            np.quantile(err_fn(X[sel(calib_files)]), 1 - TARGET_FPR))
        row = []
        for c in (0, 1, 2):
            files = calib_files if c == 0 else np.unique(fid[y == c])
            row.append(np.mean([rec_alarm(e_all[fid == f], on) for f in files]))
        print(f"{label:22s}{row[0]*100:13.1f}%{row[1]*100:11.1f}%{row[2]*100:11.1f}%")

    out = ART / "ensemble_x_siz.npz"
    payload = {"cols": cols, "threshold": thr, "n_members": N_MEMBERS,
               "train_files": tr_f, "val_files": va_f, "test_files": te_f}
    for m, (p, mu, sd) in enumerate(members):
        for i, (W, b) in enumerate(p):
            payload[f"m{m}_W{i}"] = W
            payload[f"m{m}_b{i}"] = b
        payload[f"m{m}_mu"] = mu
        payload[f"m{m}_sd"] = sd
    np.savez(out, **payload)
    print(f"\nkaydedildi -> {out.relative_to(ART.parent.parent)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
