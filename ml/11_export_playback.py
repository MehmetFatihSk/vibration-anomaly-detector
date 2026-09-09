#!/usr/bin/env python3
"""Flash'a gomulecek oynatma verisini uretir (playback_data.h).

NEDEN GEREKLI: Wokwi'nin MPU6050 modeli gercekci titresim uretemez -
sabit veya gurultulu deger dondurur. Anomali dedektorunu anlamli sekilde
gostermek icin GERCEK bir makine kaydi flash'a gomulur ve hal_imu
katmani onu sensor okumasi gibi sunar.

SENARYO: ilk yari SAGLIKLI, ikinci yari ARIZALI. Boylece cihaz once
sessiz kalir, sonra alarma gecer - LED'in sondugu ve yandigi gorulur.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent
TRACES = ROOT.parent / "sim" / "traces"
OUT    = ROOT.parent / "firmware" / "src" / "model" / "playback_data.h"

HALF = 2500          # her bolumden ornek sayisi (1 kHz'de 2.5 saniye)


def load(name: str) -> np.ndarray:
    p = TRACES / name
    if not p.exists():
        sys.exit(f"iz bulunamadi: {p} — once ml/10_export_sim_traces.py")
    return np.loadtxt(p, delimiter=",", dtype=np.int16)


def main() -> int:
    healthy = load("saglikli_29.4912Hz.csv")[:HALF]
    faulty  = load("imbalance_35g_29.9008Hz.csv")[:HALF]
    data = np.vstack([healthy, faulty])

    rows = []
    for r in data:
        rows.append("    { %6d, %6d, %6d }," % (r[0], r[1], r[2]))

    hdr = f"""/* playback_data.h - OTOMATIK URETILDI: ml/11_export_playback.py
 * Elle duzenlemeyin.
 *
 * Wokwi'nin MPU6050 modeli gercekci titresim uretemedigi icin GERCEK bir
 * MAFAULDA kaydi flash'a gomulur ve hal_imu tarafindan sensor okumasi
 * gibi sunulur. Veri 1 kHz'e alt-orneklenmis, MPU6050'nin +/-16g
 * kademesindeki ham int16 formatina cevrilmistir (2048 LSB/g).
 *
 * SENARYO
 *   ornek 0      .. {HALF-1:<6d} : SAGLIKLI  (saglikli_29.4912Hz)
 *   ornek {HALF:<6d} .. {len(data)-1:<6d} : ARIZALI   (imbalance_35g_29.9008Hz)
 *
 * Kaynak: MAFAULDA, UFRJ - https://www02.smt.ufrj.br/~offshore/mfs/
 */
#ifndef PLAYBACK_DATA_H
#define PLAYBACK_DATA_H

#include <stdint.h>

#define PLAYBACK_SAMPLE_COUNT {len(data)}
#define PLAYBACK_FAULT_START  {HALF}
#define PLAYBACK_RATE_HZ      1000

/* {{ x, y, z }} - MPU6050 ham int16, +/-16g kademesi */
static const int16_t playback_data[PLAYBACK_SAMPLE_COUNT][3] = {{
{chr(10).join(rows)}
}};

#endif /* PLAYBACK_DATA_H */
"""
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(hdr, encoding="utf-8")
    kb = OUT.stat().st_size / 1024
    print(f"yazildi -> {OUT.relative_to(ROOT.parent)}")
    print(f"  {len(data)} ornek ({len(data)/1000:.1f} s @1kHz), flash'ta "
          f"{len(data)*3*2/1024:.1f} KB, kaynak dosya {kb:.0f} KB")
    return 0


if __name__ == "__main__":
    sys.exit(main())
