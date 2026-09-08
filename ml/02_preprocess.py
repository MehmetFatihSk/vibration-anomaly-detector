#!/usr/bin/env python3
"""MAFAULDA ham kayitlarindan oznitelik tablosu uretir.

ZINCIR
  50 kHz ham CSV -> anti-alias + 50x alt-orneklem -> 1 kHz
                 -> int16 (MPU6050 ham formati)
                 -> 256 orneklik pencereler (%50 ortusme)
                 -> eksen basina 4 oznitelik = 12 sayi

TASARIM KARARLARI (veriden turetildi, varsayim degil)
  * Kolon 5-7 (overhang uc eksenli ivmeolcer) kullanilir. Hiz eslenmis
    olcumde arizali/saglikli RMS orani burada 2.03x, underhang'de 1.40x.
  * int16 olcegi 2048 LSB/g, yani MPU6050'nin +/-16g kademesi. Veri
    setindeki tepe ivme 8.5 g; +/-8g kademesi kirpardi.
  * Takometre (kolon 1) ve mikrofon (kolon 8) KULLANILMAZ - MPU6050'de
    karsiliklari yok, kullanmak simulasyon gercekligini bozardi.
    Donus frekansi zaten dosya adinda yaziyor.

OZNITELIK HESABI, core/src/vad_features.c ILE BIREBIR AYNIDIR:
  toplamlar int64'te (tam), sonra float32 aritmetigi. Ayni yuvarlama,
  ayni sifir-gecis tanimi (ortalama etrafinda, sifir sapma taraf
  degistirmez). Asama 4'teki golden vektor testi bu esitligi dogrulayacak.
"""
from __future__ import annotations

import sys
import time
from pathlib import Path

import numpy as np
from scipy import signal

ROOT     = Path(__file__).resolve().parent
DATA     = ROOT / "data"
ARTIFACT = ROOT / "artifacts"

FS_IN, FS_OUT = 50_000, 1_000
COLS          = (4, 5, 6)      # overhang uc eksenli (axial, radial, tangential)
LSB_PER_G     = 2048           # MPU6050 +/-16g
WINDOW, HOP   = 256, 128

CLASSES = {                     # etiket -> (klasor, alt desen)
    0: ("normal",                  "normal/*.csv"),
    1: ("imbalance",               "imbalance/*/*.csv"),
    2: ("horizontal-misalignment", "horizontal-misalignment/*/*.csv"),
}


def features_from_window(win: np.ndarray) -> np.ndarray:
    """win: (WINDOW, 3) int16 -> (12,) float32.

    vad_features.c'nin birebir kopyasi. Toplamlar tam (int64), geri
    kalan float32 - C tarafiyla ayni sayilari uretmek icin."""
    out = np.empty(12, dtype=np.float32)
    n   = np.float32(win.shape[0])

    for axis in range(3):
        v      = win[:, axis].astype(np.int64)
        sum_sq = np.float32(int((v * v).sum()))
        mean   = np.float32(int(v.sum())) / n
        rms    = np.float32(np.sqrt(sum_sq / n))
        p2p    = np.float32(int(v.max()) - int(v.min()))

        d = v.astype(np.float32) - mean
        crossings = int(np.count_nonzero((d[:-1] > 0) & (d[1:] < 0)) +
                        np.count_nonzero((d[:-1] < 0) & (d[1:] > 0)))
        zcr = np.float32(crossings) / (n - np.float32(1.0))

        crest = (p2p * np.float32(0.5)) / rms if rms > 0 else np.float32(0.0)

        b = axis * 4
        out[b:b + 4] = (rms, p2p, crest, zcr)
    return out


def to_int16_1khz(raw_g: np.ndarray) -> np.ndarray:
    """50 kHz float (g) -> 1 kHz int16 (MPU6050 ham)."""
    # 50 = 5 x 10 kademeli: tek adimda 50x indirmek FIR filtresini
    # gereksiz uzatir ve gecis bandini bozar.
    x = signal.decimate(raw_g, 5,  ftype="fir", zero_phase=True, axis=0)
    x = signal.decimate(x,     10, ftype="fir", zero_phase=True, axis=0)
    q = np.round(x * LSB_PER_G)
    return np.clip(q, -32768, 32767).astype(np.int16)


def main() -> int:
    ARTIFACT.mkdir(parents=True, exist_ok=True)

    X, y, hz, file_id = [], [], [], []
    fid, t0 = 0, time.time()

    for label, (folder, pattern) in CLASSES.items():
        paths = sorted((DATA / folder).glob(pattern))
        if not paths:
            print(f"UYARI: {folder} altinda dosya yok — 01_extract.py calisti mi?")
            continue

        for k, p in enumerate(paths):
            raw = np.loadtxt(p, delimiter=",", usecols=COLS)
            sig = to_int16_1khz(raw)

            for s in range(0, sig.shape[0] - WINDOW + 1, HOP):
                X.append(features_from_window(sig[s:s + WINDOW]))
                y.append(label)
                hz.append(float(p.stem))   # dosya adi = donus frekansi (Hz)
                file_id.append(fid)
            fid += 1

            if (k + 1) % 50 == 0 or (k + 1) == len(paths):
                print(f"  {folder:24s} {k+1:4d}/{len(paths)}  "
                      f"pencere={len(X):6d}  ({time.time()-t0:5.1f}s)")

    if not X:
        print("Hic veri islenmedi.")
        return 1

    X  = np.stack(X).astype(np.float32)
    y  = np.asarray(y, dtype=np.int8)
    hz = np.asarray(hz, dtype=np.float32)
    fi = np.asarray(file_id, dtype=np.int32)

    out = ARTIFACT / "features.npz"
    np.savez_compressed(out, X=X, y=y, hz=hz, file_id=fi)

    print(f"\nkaydedildi -> {out}  ({out.stat().st_size/1e6:.1f} MB)")
    print(f"pencere sayisi: {X.shape[0]}, oznitelik: {X.shape[1]}, kayit: {fid}")
    for label, (folder, _) in CLASSES.items():
        print(f"  {folder:24s} {int((y == label).sum()):6d} pencere")
    print(f"\nsure: {time.time()-t0:.1f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
