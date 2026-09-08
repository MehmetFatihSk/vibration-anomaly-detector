#!/usr/bin/env python3
"""MAFAULDA arsivlerini GUVENLI sekilde acar.

Bu script hicbir sey indirmez ve hicbir sey calistirmaz. Yaptigi:
  1. Her arsivin SHA-256'sini hesaplar (tekrarlanabilirlik icin)
  2. Arsivi ACMADAN icerigini denetler
  3. Supheli hicbir sey yoksa YALNIZCA .csv dosyalarini cikarir

REDDEDILEN GIRDILER
  - .csv disindaki her dosya (script, calistirilabilir, ne olursa)
  - mutlak yol (/etc/passwd gibi)
  - ".." iceren yol (zip-slip / dizin disina kacma)
  - sembolik link girdileri
  - toplam acilmis boyut MAX_TOTAL_GB'i asiyorsa (arsiv bombasi)

Cikarma sirasinda zipfile.extractall KULLANILMAZ; her dosya adi
temizlenip elle yazilir, boylece arsivdeki yol bilgisine guvenilmez.
"""
from __future__ import annotations

import hashlib
import sys
import zipfile
from pathlib import Path

DATA_DIR = Path(__file__).resolve().parent / "data"
MAX_TOTAL_GB = 20.0
ARCHIVES = ["normal.zip", "imbalance.zip", "horizontal-misalignment.zip"]


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def is_symlink(info: zipfile.ZipInfo) -> bool:
    return (info.external_attr >> 16) & 0o170000 == 0o120000


def inspect(zf: zipfile.ZipFile) -> tuple[list[zipfile.ZipInfo], list[str]]:
    """(kabul edilen csv girdileri, red gerekceleri) dondurur."""
    accepted: list[zipfile.ZipInfo] = []
    problems: list[str] = []
    total = 0

    for info in zf.infolist():
        name = info.filename
        if info.is_dir():
            continue
        if is_symlink(info):
            problems.append(f"SEMBOLIK LINK: {name}")
            continue
        p = Path(name)
        if p.is_absolute() or name.startswith("/") or "\\" in name:
            problems.append(f"MUTLAK YOL: {name}")
            continue
        if ".." in p.parts:
            problems.append(f"DIZIN DISINA KACIS: {name}")
            continue
        if p.suffix.lower() != ".csv":
            problems.append(f"CSV DEGIL: {name}")
            continue
        total += info.file_size
        accepted.append(info)

    if total > MAX_TOTAL_GB * (1 << 30):
        problems.append(f"TOPLAM BOYUT ASILDI: {total / (1<<30):.1f} GB")
    return accepted, problems


def safe_extract(zf: zipfile.ZipFile, entries: list[zipfile.ZipInfo], dest: Path) -> int:
    dest.mkdir(parents=True, exist_ok=True)
    written = 0
    for info in entries:
        # Arsivdeki yola guvenme: yeniden kur ve hedefin icinde kaldigini dogrula.
        rel = Path(*[part for part in Path(info.filename).parts if part not in ("", ".")])
        target = (dest / rel).resolve()
        if not str(target).startswith(str(dest.resolve()) + "/"):
            raise RuntimeError(f"hedef disina yazma girisimi: {info.filename}")
        target.parent.mkdir(parents=True, exist_ok=True)
        with zf.open(info) as src, target.open("wb") as out:
            while chunk := src.read(1 << 20):
                out.write(chunk)
        target.chmod(0o644)  # calistirma izni asla verilmez
        written += 1
    return written


def main() -> int:
    missing = [a for a in ARCHIVES if not (DATA_DIR / a).exists()]
    if missing:
        print("Su arsivler bulunamadi:", ", ".join(missing))
        print(f"Once indirilmeleri gerekiyor -> {DATA_DIR}")
        return 1

    for archive in ARCHIVES:
        path = DATA_DIR / archive
        print(f"\n{'='*64}\n{archive}  ({path.stat().st_size / (1<<30):.2f} GB)")
        print(f"SHA-256: {sha256(path)}")

        with zipfile.ZipFile(path) as zf:
            accepted, problems = inspect(zf)

            print(f"kabul edilen .csv dosyasi : {len(accepted)}")
            if problems:
                print(f"REDDEDILEN GIRDI          : {len(problems)}")
                for p in problems[:20]:
                    print(f"   - {p}")
                if len(problems) > 20:
                    print(f"   ... ve {len(problems) - 20} tane daha")
                serious = [p for p in problems if not p.startswith("CSV DEGIL")]
                if serious:
                    print("\nCIDDI SORUN VAR - cikarma yapilmadi.")
                    return 2
            if not accepted:
                print("Cikarilacak CSV yok.")
                continue

            dest = DATA_DIR / Path(archive).stem
            n = safe_extract(zf, accepted, dest)
            print(f"cikarildi -> {dest}  ({n} dosya)")

    print("\nTamam. Hicbir dosyaya calistirma izni verilmedi.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
