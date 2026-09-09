#!/usr/bin/env python3
"""DENEY: frekans alani oznitelikleri sonucu iyilestiriyor mu?

HIPOTEZ
  Balanssizlik donus frekansinin 1x harmoniginde, eksen kacikligi ise
  2x harmoniginde enerji yogunlastirir (klasik titresim teshisi).
  Zaman alani oznitelikleri bu ayrimi goremez.

DEVICE UYUMU
  Cihaz donus hizini bilmez. Bu yuzden IKI varyant olculur:
    (a) gercek hiz  - dosya adindan, ULASILABILIR UST SINIR
    (b) tahmini hiz - sinyalin kendisinden, CIHAZIN YAPABILECEGI
  Ikisi arasindaki fark, hiz tahmininin maliyetini gosterir.

  Pencere 512 ornek/1 kHz = 1.95 Hz cozunurluk. 256 ornekte (3.9 Hz)
  12 Hz'lik bir donus frekansi 3. binde kalirdi - cok kaba.
"""
from __future__ import annotations

import sys, time
from pathlib import Path
import numpy as np
from scipy import signal

ROOT = Path(__file__).resolve().parent
DATA, ART = ROOT / "data", ROOT / "artifacts"

FS, COLS, LSB_PER_G = 1000, (4, 5, 6), 2048
WINDOW, HOP = 256, 128   # orijinal konfig: 3.9 Hz cozunurluk
F_LO, F_HI = 10.0, 70.0          # donus frekansi arama bandi (737-3686 rpm)
CLASSES = {0: ("normal", "normal/*.csv"),
           1: ("imbalance", "imbalance/*/*.csv"),
           2: ("horizontal-misalignment", "horizontal-misalignment/*/*.csv")}


def to_int16_1khz(raw_g):
    x = signal.decimate(raw_g, 5,  ftype="fir", zero_phase=True, axis=0)
    x = signal.decimate(x,     10, ftype="fir", zero_phase=True, axis=0)
    return np.clip(np.round(x * LSB_PER_G), -32768, 32767).astype(np.int16)


def time_features(v):
    n = np.float32(len(v))
    v64 = v.astype(np.int64)
    rms  = np.float32(np.sqrt(np.float32(int((v64*v64).sum())) / n))
    mean = np.float32(int(v64.sum())) / n
    p2p  = np.float32(int(v64.max()) - int(v64.min()))
    d = v64.astype(np.float32) - mean
    cr = int(np.count_nonzero((d[:-1] > 0) & (d[1:] < 0)) +
             np.count_nonzero((d[:-1] < 0) & (d[1:] > 0)))
    zcr   = np.float32(cr) / (n - np.float32(1.0))
    crest = (p2p * np.float32(0.5)) / rms if rms > 0 else np.float32(0.0)
    return [rms, p2p, crest, zcr]


def spectrum(v):
    w = np.hanning(len(v))
    return np.abs(np.fft.rfft((v.astype(np.float64) - v.mean()) * w)) ** 2


def harmonic_ratios(psd, f_rot, df, n_harm=3):
    """1x..3x harmonik enerjisinin toplam enerjiye orani (+/-1 bin)."""
    tot = psd.sum() + 1e-12
    out = []
    for k in range(1, n_harm + 1):
        b = int(round(k * f_rot / df))
        out.append(float(psd[max(0, b-1):b+2].sum() / tot) if 0 < b < len(psd)-1 else 0.0)
    return out


def estimate_f_rot(psd, df):
    lo, hi = int(F_LO / df), int(F_HI / df)
    return float((lo + int(np.argmax(psd[lo:hi]))) * df)


def build():
    df = FS / WINDOW
    rows_t, rows_true, rows_est, ys, hzs, fids = [], [], [], [], [], []
    fid, t0 = 0, time.time()

    for label, (folder, pattern) in CLASSES.items():
        paths = sorted((DATA / folder).glob(pattern))
        for k, p in enumerate(paths):
            sig = to_int16_1khz(np.loadtxt(p, delimiter=",", usecols=COLS))
            f_true = float(p.stem)

            for s in range(0, sig.shape[0] - WINDOW + 1, HOP):
                win = sig[s:s + WINDOW]
                tf, htrue, hest = [], [], []
                # hiz tahmini: z ekseninin spektrum tepesi (en guclu kanal)
                psd_ref = spectrum(win[:, 2])
                f_est = estimate_f_rot(psd_ref, df)

                for a in range(3):
                    tf += time_features(win[:, a])
                    psd = spectrum(win[:, a])
                    htrue += harmonic_ratios(psd, f_true, df)
                    hest  += harmonic_ratios(psd, f_est,  df)

                rows_t.append(tf); rows_true.append(htrue); rows_est.append(hest)
                ys.append(label); hzs.append(f_true); fids.append(fid)
            fid += 1
            if (k + 1) % 100 == 0 or (k + 1) == len(paths):
                print(f"  {folder:24s} {k+1:4d}/{len(paths)}  ({time.time()-t0:5.1f}s)")

    np.savez_compressed(ART / "features_ext256.npz",
        T=np.asarray(rows_t, np.float32),
        Htrue=np.asarray(rows_true, np.float32),
        Hest=np.asarray(rows_est, np.float32),
        y=np.asarray(ys, np.int8), hz=np.asarray(hzs, np.float32),
        file_id=np.asarray(fids, np.int32))
    print(f"\nkaydedildi, {len(ys)} pencere, {time.time()-t0:.1f}s")


if __name__ == "__main__":
    ART.mkdir(exist_ok=True)
    build()
