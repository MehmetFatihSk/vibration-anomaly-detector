#!/usr/bin/env python3
"""Topluluk modelini INT8'e nicemler ve C basliklarini uretir.

ml/09_export_int8.py'nin topluluk surumu. Nicemleme semasi, yuvarlama
kurali ve C esitligi ayni; tek fark N uyenin ayri ayri nicemlenip
model_data.h icine dizilmesi.

URETILENLER
  firmware/src/model/model_data.h  - N uye + topluluk tanimi
  test/support/golden_vectors.h    - uye 0'in katman ciktilari (bit-exact)
  test/support/golden_pipeline.h   - TOPLULUGUN uctan uca hata degerleri
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent
ART  = ROOT / "artifacts"
HDR_MODEL  = ROOT.parent / "firmware" / "src" / "model" / "model_data.h"
HDR_GOLDEN = ROOT.parent / "test" / "support" / "golden_vectors.h"
HDR_PIPE   = ROOT.parent / "test" / "support" / "golden_pipeline.h"

N_GOLDEN, WINDOW_LEN = 24, 256


# ---------------------------------------------------- nicemleme (C ile ayni)

def round_half_away(v):
    return np.sign(v) * np.floor(np.abs(v) + np.float32(0.5))


def round_sat_int8(v):
    return np.clip(round_half_away(np.float32(v)), -128, 127).astype(np.int8)


def act_params(lo, hi):
    lo, hi = float(min(lo, 0.0)), float(max(hi, 0.0))
    scale = np.float32((hi - lo) / 255.0) if hi > lo else np.float32(1.0)
    zp = int(np.clip(round_half_away(np.float32(-128.0 - lo / scale)), -128, 127))
    return scale, zp


def weight_params(W):
    m = float(np.abs(W).max())
    return np.float32(m / 127.0 if m > 0 else 1.0), 0


def q_dense(xq, Wq, bq, in_s, in_zp, w_s, w_zp, out_s, out_zp, relu):
    """core/src/vad_model.c :: vad_dense_forward ile BIREBIR ayni."""
    acc = bq + (xq.astype(np.int64) - in_zp) @ (Wq.astype(np.int64) - w_zp)
    M = np.float32(np.float32(in_s) * np.float32(w_s)) / np.float32(out_s)
    q = round_sat_int8(acc.astype(np.float32) * M + np.float32(out_zp))
    if relu:
        q = np.maximum(q, round_sat_int8(np.float32(out_zp)))
    return q


class Member:
    """Bir topluluk uyesinin nicemlenmis hali."""

    def __init__(self, Ws, bs, mu, sd, Xtr_norm):
        self.mu, self.sd = mu, sd
        h, ranges = Xtr_norm, [(Xtr_norm.min(), Xtr_norm.max())]
        for i, (W, b) in enumerate(zip(Ws, bs)):
            z = h @ W + b
            h = np.maximum(z, 0.0) if i < len(Ws) - 1 else z
            ranges.append((h.min(), h.max()))

        self.acts = [act_params(lo, hi) for lo, hi in ranges]
        self.wq_p = [weight_params(W) for W in Ws]
        self.Wq, self.bq = [], []
        for i, (W, b) in enumerate(zip(Ws, bs)):
            w_s = self.wq_p[i][0]
            self.Wq.append(np.clip(round_half_away(np.float32(W / w_s)),
                                   -128, 127).astype(np.int8))
            self.bq.append(np.round(b / (float(self.acts[i][0]) * float(w_s))
                                    ).astype(np.int32))
        self.n_layers = len(Ws)

    def forward(self, xn):
        xq = round_sat_int8(np.float32(xn) / self.acts[0][0]
                            + np.float32(self.acts[0][1]))
        h = xq
        for i in range(self.n_layers):
            h = q_dense(h, self.Wq[i], self.bq[i],
                        self.acts[i][0], self.acts[i][1],
                        self.wq_p[i][0], self.wq_p[i][1],
                        self.acts[i + 1][0], self.acts[i + 1][1],
                        relu=(i < self.n_layers - 1))
        return xq, h

    def error(self, feats_sel):
        """Gercek oznitelik vektorunden yeniden uretim hatasi (float32)."""
        xn = ((np.float32(feats_sel) - np.float32(self.mu))
              / np.float32(self.sd)).astype(np.float32)
        xq, oq = self.forward(xn)
        a = (xq.astype(np.float32) - np.float32(self.acts[0][1])) * np.float32(self.acts[0][0])
        r = (oq.astype(np.float32) - np.float32(self.acts[-1][1])) * np.float32(self.acts[-1][0])
        acc = np.float32(0.0)
        for k in range(len(a)):
            d = np.float32(a[k] - r[k]); acc = np.float32(acc + d * d)
        return np.float32(acc / np.float32(len(a)))


# ---------------------------------------------------- C yazicilari

def c_i8(name, arr):
    body = ", ".join(str(int(v)) for v in arr.ravel())
    out, line = [], "    "
    for tok in body.split(", "):
        if len(line) + len(tok) + 2 > 78:
            out.append(line.rstrip()); line = "    "
        line += tok + ", "
    out.append(line.rstrip().rstrip(","))
    return f"static const int8_t {name}[{arr.size}] = {{\n" + "\n".join(out) + "\n};\n"


def c_i32(name, arr):
    return (f"static const int32_t {name}[{arr.size}] = {{ "
            + ", ".join(str(int(v)) for v in arr.ravel()) + " };\n")


def c_f32(name, arr):
    return (f"static const float {name}[{arr.size}] = {{ "
            + ", ".join(f"{float(v):.8g}f" for v in arr.ravel()) + " };\n")


def main() -> int:
    e = np.load(ART / "ensemble_x_siz.npz")
    cols  = e["cols"]
    n_mem = int(e["n_members"])
    thr   = float(e["threshold"])
    n_layers = sum(1 for k in e.files if k.startswith("m0_W"))

    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64)[:, cols], d["y"], d["file_id"]
    Xtr = X[(y == 0) & np.isin(fid, e["train_files"])]

    members = []
    for m in range(n_mem):
        Ws = [e[f"m{m}_W{i}"] for i in range(n_layers)]
        bs = [e[f"m{m}_b{i}"] for i in range(n_layers)]
        mu, sd = e[f"m{m}_mu"], e[f"m{m}_sd"]
        members.append(Member(Ws, bs, mu, sd, (Xtr - mu) / sd))

    in_dim  = int(members[0].Wq[0].shape[0])
    max_dim = max(max(w.shape) for w in members[0].Wq)

    # ---- model_data.h ----
    L = ["/* model_data.h - OTOMATIK URETILDI: ml/15_export_ensemble.py",
         " * Elle duzenlemeyin. Yeniden uretmek icin scripti calistirin.",
         " *",
         f" * TOPLULUK: {n_mem} model, her biri "
         f"{' -> '.join(str(w.shape[0]) for w in members[0].Wq)} -> {members[0].Wq[-1].shape[1]}",
         " *",
         " * Neden topluluk: 49 saglikli kayitla egitilen tek model rastgele",
         " * baslangica duyarli (eksen kacikligi tespiti +/-6 puan oynuyor).",
         " * Uyelerin hatalari ortalaninca sapma 6.0 -> 0.2'ye dusuyor.",
         f" * Flash maliyeti: {n_mem} x ~304 bayt.",
         " */",
         "#ifndef MODEL_DATA_H", "#define MODEL_DATA_H", "",
         '#include "vad_pipeline.h"', "",
         f"#define VAD_MODEL_MEMBERS       {n_mem}",
         f"#define VAD_MODEL_LAYERS        {n_layers}",
         f"#define VAD_MODEL_INPUT_DIM     {in_dim}",
         f"#define VAD_MODEL_MAX_DIM       {max_dim}",
         f"#define VAD_MODEL_FEATURE_COUNT {len(cols)}",
         f"#define VAD_MODEL_THRESHOLD     {thr:.8g}f", "",
         "/* Modelin kullandigi oznitelik indeksleri (tum uyeler ortak). */",
         c_i8("vad_model_feature_idx", np.asarray(cols, dtype=np.int8))]

    for m, mem in enumerate(members):
        L += [f"/* ================= uye {m} ================= */"]
        for i in range(n_layers):
            L += [c_i8(f"vad_m{m}_w{i}", mem.Wq[i].T),   # C yerlesimi [out][in]
                  c_i32(f"vad_m{m}_b{i}", mem.bq[i])]
        L += [c_f32(f"vad_m{m}_mu", mem.mu), c_f32(f"vad_m{m}_sd", mem.sd)]
        L.append(f"static const vad_dense_layer_t vad_m{m}_layers[VAD_MODEL_LAYERS] = {{")
        for i in range(n_layers):
            a_in, a_out = mem.acts[i], mem.acts[i + 1]
            w_s, w_zp = mem.wq_p[i]
            L.append(
                f"    {{ vad_m{m}_w{i}, vad_m{m}_b{i}, "
                f"{mem.Wq[i].shape[0]}u, {mem.Wq[i].shape[1]}u,\n"
                f"      {{ {float(a_in[0]):.8g}f, {a_in[1]} }},"
                f" {{ {float(w_s):.8g}f, {w_zp} }},"
                f" {{ {float(a_out[0]):.8g}f, {a_out[1]} }},\n"
                f"      {'true' if i < n_layers - 1 else 'false'} }},")
        L += ["};", ""]

    L += ["/* Uyeler ve topluluk. vad_ensemble_run bu diziyi dolasip",
          " * hatalarin ortalamasini alir. */",
          f"static const vad_model_bundle_t vad_model_members[VAD_MODEL_MEMBERS] = {{"]
    for m, mem in enumerate(members):
        L.append(f"    {{ vad_m{m}_layers, VAD_MODEL_LAYERS, vad_model_feature_idx,\n"
                 f"      vad_m{m}_mu, vad_m{m}_sd, VAD_MODEL_INPUT_DIM,\n"
                 f"      {{ {float(mem.acts[0][0]):.8g}f, {mem.acts[0][1]} }},"
                 f" {{ {float(mem.acts[-1][0]):.8g}f, {mem.acts[-1][1]} }} }},")
    L += ["};", "",
          "static const vad_ensemble_t vad_model_ensemble = {",
          "    vad_model_members, VAD_MODEL_MEMBERS",
          "};", "", "#endif /* MODEL_DATA_H */"]

    HDR_MODEL.parent.mkdir(parents=True, exist_ok=True)
    HDR_MODEL.write_text("\n".join(L), encoding="utf-8")
    flash = sum(w.size + 4 * b.size for mem in members for w, b in zip(mem.Wq, mem.bq))
    print(f"yazildi -> {HDR_MODEL.relative_to(ROOT.parent)}  "
          f"({n_mem} uye, {flash} bayt)")

    # ---- golden_vectors.h: uye 0'in katman ciktilari ----
    Xn0 = (X - members[0].mu) / members[0].sd
    rng = np.random.default_rng(7)
    idx = np.concatenate([rng.choice(np.where(y == c)[0], N_GOLDEN // 3, replace=False)
                          for c in (0, 1, 2)])
    gin, gout = [], []
    for i in idx:
        xq, oq = members[0].forward(Xn0[i])
        gin.append(xq); gout.append(oq)
    gin, gout = np.stack(gin), np.stack(gout)

    g = ["/* golden_vectors.h - OTOMATIK URETILDI: ml/15_export_ensemble.py",
         " *",
         " * UYE 0'in katman ciktilari. C'deki vad_dense_forward ayni girdiler",
         " * icin BIREBIR ayni int8 degerleri uretmelidir.",
         " */",
         "#ifndef GOLDEN_VECTORS_H", "#define GOLDEN_VECTORS_H", "",
         "#include <stdint.h>", "",
         f"#define GOLDEN_COUNT {len(idx)}",
         f"#define GOLDEN_IN_DIM  {gin.shape[1]}",
         f"#define GOLDEN_OUT_DIM {gout.shape[1]}", "",
         "static const int8_t golden_input[GOLDEN_COUNT][GOLDEN_IN_DIM] = {"]
    g += ["    { " + ", ".join(f"{int(v):4d}" for v in r) + " }," for r in gin]
    g += ["};", "", "static const int8_t golden_output[GOLDEN_COUNT][GOLDEN_OUT_DIM] = {"]
    g += ["    { " + ", ".join(f"{int(v):4d}" for v in r) + " }," for r in gout]
    g += ["};", "", "#endif /* GOLDEN_VECTORS_H */"]
    HDR_GOLDEN.write_text("\n".join(g), encoding="utf-8")
    print(f"yazildi -> {HDR_GOLDEN.relative_to(ROOT.parent)}  ({len(idx)} vektor)")

    # ---- golden_pipeline.h: TOPLULUGUN uctan uca hatasi ----
    import importlib.util
    spec = importlib.util.spec_from_file_location("prep", ROOT / "02_preprocess.py")
    prep = importlib.util.module_from_spec(spec); spec.loader.exec_module(prep)

    traces = sorted((ROOT.parent / "sim" / "traces").glob("*.csv"))
    rows = []
    for t in traces[:6]:
        sig = np.loadtxt(t, delimiter=",", dtype=np.int16)
        s0 = (sig.shape[0] // 2) & ~1
        win = sig[s0:s0 + WINDOW_LEN]
        if win.shape[0] < WINDOW_LEN:
            continue
        feats = prep.features_from_window(win)[cols]
        acc = np.float32(0.0)
        for mem in members:
            acc = np.float32(acc + mem.error(feats))
        rows.append((t.stem, win, float(np.float32(acc / np.float32(len(members))))))

    p = ["/* golden_pipeline.h - OTOMATIK URETILDI: ml/15_export_ensemble.py",
         " *",
         " * HAM PENCEREDEN TOPLULUK hata degerine kadar tum hattin referansi.",
         " * vad_ensemble_run ayni pencere icin ayni hatayi uretmelidir.",
         " */",
         "#ifndef GOLDEN_PIPELINE_H", "#define GOLDEN_PIPELINE_H", "",
         "#include <stdint.h>", "",
         f"#define GP_COUNT      {len(rows)}",
         f"#define GP_WINDOW_LEN {WINDOW_LEN}", "",
         "typedef struct { const char *name; float expected_error; } gp_meta_t;", "",
         "static const gp_meta_t gp_meta[GP_COUNT] = {"]
    p += [f'    {{ "{n}", {err:.9g}f }},' for n, _w, err in rows]
    p += ["};", "", "static const int16_t gp_window[GP_COUNT][GP_WINDOW_LEN][3] = {"]
    for _n, w, _e in rows:
        p.append("  {")
        p += ["    {%6d,%6d,%6d}," % (r[0], r[1], r[2]) for r in w]
        p.append("  },")
    p += ["};", "", "#endif /* GOLDEN_PIPELINE_H */"]
    HDR_PIPE.write_text("\n".join(p), encoding="utf-8")
    print(f"yazildi -> {HDR_PIPE.relative_to(ROOT.parent)}  ({len(rows)} pencere)")
    for n, _w, err in rows:
        print(f"    {n:34s} beklenen hata {err:.6f}   esik {thr:.4f}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
