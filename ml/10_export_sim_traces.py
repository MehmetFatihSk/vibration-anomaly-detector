#!/usr/bin/env python3
"""vad_sim icin 1 kHz int16 iz dosyalari uretir.

NEDEN BURADA: cihazdaki MPU6050 zaten 1 kHz'de ornekler. 50 kHz -> 1 kHz
indirme, veri setini sensore uydurma adimidir; firmware'in isi degildir.
Bu yuzden alt-orneklem Python'da kalir ve vad_sim dogrudan cihazin
gorecegi formatta veri okur: satir basina "x,y,z" int16.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np
from scipy import signal

ROOT = Path(__file__).resolve().parent
DATA = ROOT / "data"
OUT  = ROOT.parent / "sim" / "traces"
COLS, LSB_PER_G = (4, 5, 6), 2048

# Kayitlarin donus frekanslari siniflar arasinda birebir ortusmuyor.
# Bu yuzden hedef hiza EN YAKIN dosya secilir - boylece karsilastirma
# hiz farkindan degil ariza durumundan kaynaklanir.
TARGET_HZ = 30.0     # ~1800 rpm, tipik endustriyel devir

SOURCES = [
    ("saglikli",  "normal/normal"),
    ("imbalance", "imbalance/imbalance/20g"),
    ("imbalance", "imbalance/imbalance/35g"),
    ("hmisalign", "horizontal-misalignment/horizontal-misalignment/1.0mm"),
    ("hmisalign", "horizontal-misalignment/horizontal-misalignment/2.0mm"),
]


def nearest(folder: str, target: float):
    paths = list((DATA / folder).glob("*.csv"))
    return min(paths, key=lambda p: abs(float(p.stem) - target)) if paths else None


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    print(f"hedef donus frekansi: {TARGET_HZ} Hz ({TARGET_HZ*60:.0f} rpm)\n")
    for tag, folder in SOURCES:
        src = nearest(folder, TARGET_HZ)
        if src is None:
            print(f"ATLANDI (klasor bos): {folder}")
            continue
        rel = folder
        raw = np.loadtxt(src, delimiter=",", usecols=COLS)
        x = signal.decimate(raw, 5,  ftype="fir", zero_phase=True, axis=0)
        x = signal.decimate(x,     10, ftype="fir", zero_phase=True, axis=0)
        q = np.clip(np.round(x * LSB_PER_G), -32768, 32767).astype(np.int16)

        label = Path(folder).name if tag != "saglikli" else ""
        name = f"{tag}{'_' + label if label else ''}_{src.stem}Hz.csv"
        np.savetxt(OUT / name, q, fmt="%d", delimiter=",")
        print(f"{name:34s} {q.shape[0]:5d} ornek @1kHz  ({(OUT/name).stat().st_size/1024:.0f} KB)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
