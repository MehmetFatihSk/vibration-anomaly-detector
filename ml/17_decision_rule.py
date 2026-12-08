#!/usr/bin/env python3
"""DENEY: karar kurali - ardisik sayim mi, K/N cogunluk mu?

MEVCUT KURAL
  Alarm icin ust uste CONSECUTIVE_ON pencere esigi asmali. Tek bir
  pencere esigin altina duserse sayac sifirlanir. Gercek ariza
  sinyalinde bu bosluklar gorulur ve alarm gecikir.

ALTERNATIF
  Son N pencerenin en az K'si esigi asarsa alarm. Hem arizadaki
  bosluklara hem tek sivri yanlis alarma dayanikli.

OLCUM
  Devreye alma kalibrasyonu ile birlikte (en iyi mevcut yapilandirma),
  7 katlamali CV, sizintisiz. Her kural ayni hata dizileri uzerinde
  degerlendirilir; modeller bir kez egitilir.

  Gecikme de raporlanir: gec kalan alarm pratik deger tasimaz.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K_FOLDS, SEED, N_MEMBERS = 7, 42, 5
QUANTILE, MARGIN = 1.00, 1.5          # devreye alma: tepe x 1.5
HYST = 0.6


def rule_consecutive(over, need):
    """Ust uste `need` pencere. Donus: alarm penceresi (1 tabanli) veya None."""
    c = 0
    for i, o in enumerate(over):
        c = c + 1 if o else 0
        if c >= need:
            return i + 1
    return None


def rule_k_of_n(over, k, n):
    """Son n pencerenin en az k'si."""
    for i in range(len(over)):
        lo = max(0, i - n + 1)
        if sum(over[lo:i + 1]) >= k:
            return i + 1
    return None


RULES = [
    ("ardisik 2 (mevcut)", lambda o: rule_consecutive(o, 2)),
    ("ardisik 3",          lambda o: rule_consecutive(o, 3)),
    ("ardisik 5",          lambda o: rule_consecutive(o, 5)),
    ("3 / 5",              lambda o: rule_k_of_n(o, 3, 5)),
    ("5 / 8",              lambda o: rule_k_of_n(o, 5, 8)),
    ("7 / 10",             lambda o: rule_k_of_n(o, 7, 10)),
    ("10 / 16",            lambda o: rule_k_of_n(o, 10, 16)),
    ("14 / 20",            lambda o: rule_k_of_n(o, 14, 20)),
]


def main():
    d = np.load(ART / "features.npz")
    cols = np.load(ART / "model_x_siz.npz")["cols"]
    X, y, fid, hz = (d["X"].astype(np.float64)[:, cols], d["y"],
                     d["file_id"], d["hz"].astype(np.float64))

    file_hz = {f: hz[fid == f][0] for f in np.unique(fid)}
    fault_files = {c: np.unique(fid[y == c]) for c in (1, 2)}

    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K_FOLDS)
    dims = [X.shape[1], X.shape[1], max(2, X.shape[1] // 2), X.shape[1], X.shape[1]]

    # (kural adi) -> [fp_hit, fp_n, det1_hit, det1_n, det2_hit, det2_n, gecikmeler]
    acc = {name: [0, 0, 0, 0, 0, 0, []] for name, _ in RULES}

    for k in range(K_FOLDS):
        te_f, va_f = folds[k], folds[(k + 1) % K_FOLDS]
        tr_f = np.concatenate([folds[j] for j in range(K_FOLDS)
                               if j not in (k, (k + 1) % K_FOLDS)])
        sel = lambda fs: (y == 0) & np.isin(fid, fs)

        members = []
        for m in range(N_MEMBERS):
            r = np.random.default_rng(SEED + 100 * k + m)
            xtr = X[sel(tr_f)]
            mu, sd = xtr.mean(0), xtr.std(0); sd[sd < 1e-8] = 1.0
            p = tr.init_params(dims, r)
            p, _ = tr.adam_train(p, (xtr - mu) / sd, (X[sel(va_f)] - mu) / sd,
                                 tr.EPOCHS, tr.LR, tr.PATIENCE, r)
            members.append((p, mu, sd))
        err = np.mean([tr.recon_error(p, (X - mu) / sd) for p, mu, sd in members], axis=0)

        for f in te_f:
            e = err[fid == f]
            half = len(e) // 2
            if half < 4:
                continue
            thr = float(np.quantile(e[:half], QUANTILE)) * MARGIN

            # yanlis alarm: ayni kaydin ikinci yarisi
            over_h = [v > thr for v in e[half:]]
            # tespit: en yakin devirdeki arizali kayit
            for name, fn in RULES:
                a = acc[name]
                a[1] += 1
                if fn(over_h) is not None:
                    a[0] += 1

            for c in (1, 2):
                nearest = min(fault_files[c], key=lambda g: abs(file_hz[g] - file_hz[f]))
                over_f = [v > thr for v in err[fid == nearest]]
                for name, fn in RULES:
                    a = acc[name]
                    hit = fn(over_f)
                    idx = 2 if c == 1 else 4
                    a[idx + 1] += 1
                    if hit is not None:
                        a[idx] += 1
                        if c == 1:
                            a[6].append(hit)

    print("Devreye alma kalibrasyonu ile, 7 katlamali CV\n")
    print(f"{'karar kurali':22s}{'YANLIS ALARM':>14s}{'balanssizlik':>14s}"
          f"{'eksen kacikligi':>17s}{'gecikme':>10s}")
    print("-" * 78)
    for name, _ in RULES:
        fp, fpn, d1, d1n, d2, d2n, lat = acc[name]
        med = int(np.median(lat)) if lat else 0
        print(f"{name:22s}{fp/max(fpn,1)*100:13.1f}%{d1/max(d1n,1)*100:13.1f}%"
              f"{d2/max(d2n,1)*100:16.1f}%{med:8d} p")
    print("\n(gecikme: balanssizlik alarminin kacinci pencerede caldigi, ortanca)")
    print("1 pencere = 128 ornek = 128 ms")


if __name__ == "__main__":
    main()
