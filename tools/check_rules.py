#!/usr/bin/env python3
"""Mimari kurallari denetler. CI'da her push'ta kosar.

Bu proje iki iddia tasiyor:
  1. Dinamik bellek kullanilmaz
  2. core/ donanimdan ve isletim sisteminden bagimsizdir

Iddialar README'de yaziyor. Bu script onlari YAPTIRIMA cevirir: kural
ihlal edilirse derleme degil, CI duser ve sebebi yazar.

Yorumlar ve string sabitleri ayiklanir - dokumantasyonda "malloc" gecmesi
ihlal degildir, kodda gecmesi ihlaldir.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def strip_comments_and_strings(src: str) -> str:
    """C/C++ yorumlarini ve string sabitlerini bosluga cevirir.
    Satir sayisi korunur ki hata mesajinda dogru satir gosterilebilsin."""
    out, i, n = [], 0, len(src)
    while i < n:
        c = src[i]
        if c == "/" and i + 1 < n and src[i + 1] == "/":
            while i < n and src[i] != "\n":
                out.append(" "); i += 1
        elif c == "/" and i + 1 < n and src[i + 1] == "*":
            out.append("  "); i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                out.append("\n" if src[i] == "\n" else " "); i += 1
            out.append("  "); i += 2
        elif c in "\"'":
            quote = c
            out.append(" "); i += 1
            while i < n and src[i] != quote:
                if src[i] == "\\":
                    out.append("  "); i += 2
                    continue
                out.append("\n" if src[i] == "\n" else " "); i += 1
            out.append(" "); i += 1
        else:
            out.append(c); i += 1
    return "".join(out)


RULES = [
    # (baslik, dosya kokleri, uzantilar, yasak desen, aciklama)
    ("Dinamik bellek",
     ["core", "firmware/src", "sim"], (".c", ".h", ".cpp"),
     r"\b(malloc|calloc|realloc|free)\s*\(|\bnew\s+[A-Za-z_]|\bdelete\s*\[?\]?\s+",
     "Bu projede dinamik tahsis yoktur; tamponlar cagiran tarafindan verilir."),

    ("core/ donanim bagimsizligi",
     ["core"], (".c", ".h"),
     r"#\s*include\s*[<\"](Arduino\.h|freertos/|esp_|driver/|Wire\.h)",
     "core/ hem macOS host testlerinde hem ESP32'de derlenir; donanim "
     "basligi iceremez."),

    ("core/ icinde stdio yok",
     ["core"], (".c", ".h"),
     r"#\s*include\s*<stdio\.h>|\b(printf|fprintf|puts)\s*\(",
     "core/ ciktiya yazmaz; raporlama cagiran katmanin isidir."),
]


def main() -> int:
    failures = 0
    for title, roots, exts, pattern, why in RULES:
        rx = re.compile(pattern)
        hits = []
        for root in roots:
            base = ROOT / root
            if not base.exists():
                continue
            for f in sorted(base.rglob("*")):
                if f.suffix not in exts or "unity" in f.parts:
                    continue
                code = strip_comments_and_strings(f.read_text(encoding="utf-8", errors="replace"))
                for lineno, line in enumerate(code.splitlines(), 1):
                    m = rx.search(line)
                    if m:
                        hits.append((f.relative_to(ROOT), lineno, m.group(0).strip()))

        status = "GECTI" if not hits else "DUSTU"
        print(f"[{status}] {title}")
        if hits:
            failures += 1
            print(f"         {why}")
            for path, lineno, what in hits[:10]:
                print(f"         {path}:{lineno}: '{what}'")
            if len(hits) > 10:
                print(f"         ... ve {len(hits) - 10} tane daha")

    print()
    if failures:
        print(f"{failures} kural ihlal edildi.")
        return 1
    print("Tum mimari kurallar saglaniyor.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
