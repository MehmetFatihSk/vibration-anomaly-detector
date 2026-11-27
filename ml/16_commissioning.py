#!/usr/bin/env python3
"""DENEY: makine basina devreye alma kalibrasyonu.

SORUN
  Tek bir kuresel esik, 12-61 Hz arasindaki butun makineler icin
  kullaniliyor. Yeniden uretim hatasi hizla korele oldugu icin (+0.48)
  yuksek devirli saglikli makineler esige yaklasiyor ve yanlis alarm
  uretiyor.

ONERILEN COZUM
  Cihaz kuruldugunda makineyi SAGLIKLIYKEN bir sure izler ve esigini
  o makinenin kendi hata dagilimindan belirler. Sahadaki sistemlerin
  standart yaklasimi budur.

OLCUM PROTOKOLU (sizintisiz)
  Model : 7 katlamali CV; test edilen kayit egitimde kullanilmaz.
  Yanlis alarm : saglikli kaydin ILK yarisiyla kalibre et, IKINCI
                 yarisinda alarm var mi diye bak.
  Tespit       : ayni saglikli kayitla kalibre et, en yakin devirdeki
                 ARIZALI kayitta alarm var mi diye bak.

  Her iki durumda da kalibrasyon kaydi, modelin GORMEDIGI katmandan
  secilir.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K, SEED, N_MEMBERS, NEED = 7, 42, 5, 2
HYST = 0.6


def alarm(errors, thr_on, need=NEED):
    thr_off = thr_on * HYST
    c = 0
    for e in errors:
        if e > thr_on:
            c += 1
            if c >= need:
                return True
        elif e < thr_off:
            c = 0
        else:
            c = 0
    return False


def run(quantile: float, margin: float):
    d = np.load(ART / "features.npz")
    X = d["X"].astype(np.float64)[:, np.load(ART / "model_x_siz.npz")["cols"]]
    y, fid, hz = d["y"], d["file_id"], d["hz"].astype(np.float64)

    file_hz = {f: hz[fid == f][0] for f in np.unique(fid)}
    fault_files = {c: np.unique(fid[y == c]) for c in (1, 2)}

    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K)
    dims = [X.shape[1], X.shape[1], max(2, X.shape[1] // 2), X.shape[1], X.shape[1]]

    fp_hit = fp_n = 0
    det = {1: [0, 0], 2: [0, 0]}

    for k in range(K):
        te_f = folds[k]
        va_f = folds[(k + 1) % K]
        tr_f = np.concatenate([folds[j] for j in range(K) if j not in (k, (k + 1) % K)])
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

        err_all = np.mean([tr.recon_error(p, (X - mu) / sd) for p, mu, sd in members],
                          axis=0)

        for f in te_f:
            e = err_all[fid == f]
            half = len(e) // 2
            if half < 4:
                continue
            # Devreye alma: kaydin ilk yarisi "bilinen saglikli" donem.
            thr = float(np.quantile(e[:half], quantile)) * margin

            fp_hit += alarm(e[half:], thr); fp_n += 1

            # Ayni makinenin (en yakin devrin) arizali hali.
            for c in (1, 2):
                cand = fault_files[c]
                nearest = min(cand, key=lambda g: abs(file_hz[g] - file_hz[f]))
                det[c][0] += alarm(err_all[fid == nearest], thr)
                det[c][1] += 1

    return (fp_hit / max(fp_n, 1),
            det[1][0] / max(det[1][1], 1),
            det[2][0] / max(det[2][1], 1))


def main():
    print("Devreye alma kalibrasyonu: esik = makinenin kendi saglikli\n"
          "donemindeki hatanin yuzdeligi x guvenlik payi\n")
    print(f"{'yuzdelik':>10s}{'pay':>7s}{'YANLIS ALARM':>15s}"
          f"{'balanssizlik':>15s}{'eksen kacikligi':>18s}")
    print("-" * 66)
    for q, m in [(1.00, 1.5), (1.00, 2.0), (1.00, 3.0),
                 (0.99, 2.0), (0.99, 3.0), (0.95, 3.0)]:
        fp, d1, d2 = run(q, m)
        print(f"{q*100:9.0f}%{m:7.1f}{fp*100:14.1f}%{d1*100:14.1f}%{d2*100:17.1f}%")


if __name__ == "__main__":
    main()
