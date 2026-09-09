#!/usr/bin/env python3
"""KAYIT bazli degerlendirme - gercek sistemin calisma sekliyle.

Cihaz tek bir pencereye bakip alarm vermez: vad_anomaly'deki histerezis
kurali geregi ust uste CONSECUTIVE_ON pencere esigi asmalidir. Pencere
bazli oran, sistemin gercek performansini KUCUK gosterir.

Burada her kaydin pencereleri sirayla histerezis mantigindan gecirilir
ve "bu kayit icin alarm calis mi" sorusu cevaplanir.
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np

ART = Path(__file__).resolve().parent / "artifacts"
CLASS_NAMES = {0: "saglikli", 1: "imbalance", 2: "h-misalign"}
CONSECUTIVE_ON = 2


def forward(Ws, bs, x):
    h = x
    for i, (W, b) in enumerate(zip(Ws, bs)):
        z = h @ W + b
        h = np.maximum(z, 0.0) if i < len(Ws) - 1 else z
    return h


def alarm_for_recording(errors: np.ndarray, thr_on: float, thr_off: float) -> bool:
    """vad_anomaly_update ile ayni mantik: cift esik + ardisik sayim."""
    on = 0
    for e in errors:
        if e > thr_on:
            on += 1
            if on >= CONSECUTIVE_ON:
                return True
        elif e < thr_off:
            on = 0
        else:
            on = 0   # olu bant sayaci sifirlar
    return False


def run(name: str):
    m = np.load(ART / f"model_{name}.npz")
    Ws = [m[f"W{i}"] for i in range(4)]
    bs = [m[f"b{i}"] for i in range(4)]
    mu, sd, cols = m["mu"], m["sd"], m["cols"]
    test_files = m["test_files"]

    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64)[:, cols], d["y"], d["file_id"]
    Xn = (X - mu) / sd
    err = np.mean((forward(Ws, bs, Xn) - Xn) ** 2, axis=1)

    print(f"\n{'='*70}\nVARYANT: {name}  ({len(cols)} oznitelik, "
          f"{sum(W.size + b.size for W, b in zip(Ws, bs))} parametre)\n{'='*70}")

    for tag, key in (("@5% pencere-FPR", "thr05"), ("@1% pencere-FPR", "thr01")):
        thr_on  = float(m[key])
        thr_off = thr_on * 0.6          # histerezis alt esigi
        print(f"\n  esik {tag}: on={thr_on:.4f}  off={thr_off:.4f}")
        print(f"  {'sinif':14s}{'kayit':>7s}{'alarm':>7s}{'oran':>9s}")
        for c in (0, 1, 2):
            # Saglikli sinifta SADECE tutulan test kayitlari: egitimde
            # gorulen kayitlar yanlis alarm oranini yapay olarak dusurur.
            files = (test_files if c == 0 else np.unique(fid[y == c]))
            hits = sum(alarm_for_recording(err[fid == f], thr_on, thr_off) for f in files)
            label = "YANLIS ALARM" if c == 0 else "tespit"
            print(f"  {CLASS_NAMES[c]:14s}{len(files):7d}{hits:7d}"
                  f"{hits/len(files)*100:8.1f}%   <- {label}")


def main() -> int:
    for name in ("tum", "x_siz"):
        run(name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
