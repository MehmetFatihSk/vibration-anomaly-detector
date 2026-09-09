#!/usr/bin/env python3
"""Egitilmis NumPy modelini INT8'e nicemler ve C basliklarini uretir.

URETILEN DOSYALAR
  firmware/src/model/model_data.h  - agirliklar, bias'lar, nicemleme
                                     parametreleri, normalizasyon, esik
  test/support/golden_vectors.h    - Python'un nicemlenmis cikarim
                                     sonuclari; C testi bunlarla BIREBIR
                                     esitligi dogrular

BU DOSYADAKI q_dense(), core/src/vad_model.c'nin SATIRSATIR kopyasidir:
  - tamsayi birikim (int64 -> int32 semantigi)
  - M = (in_scale * w_scale) / out_scale, float32'de
  - yuvarlama: half away from zero, zero_point EKLENDIKTEN SONRA
  - kirpma tamsayiya donusumden once
  - ReLU alt siniri 0 degil out_zp
Bu esitlik bozulursa golden test duser - sessiz sapma yerine gurultulu hata.
"""
from __future__ import annotations

import sys
from pathlib import Path
import numpy as np

ROOT = Path(__file__).resolve().parent
ART  = ROOT / "artifacts"
HDR_MODEL  = ROOT.parent / "firmware" / "src" / "model" / "model_data.h"
HDR_GOLDEN = ROOT.parent / "test" / "support" / "golden_vectors.h"

N_GOLDEN = 24
FEATURE_NAMES = [f"{a}.{k}" for a in "xyz" for k in ("rms", "p2p", "crest", "zcr")]


# --------------------------------------------------- nicemleme yardimcilari

def round_half_away(v):
    """vad_quant.c'deki round_half_away ile ayni: 0.5 -> 1, -0.5 -> -1."""
    return np.sign(v) * np.floor(np.abs(v) + np.float32(0.5))


def round_sat_int8(v):
    """vad_round_saturate_int8: yuvarla, sonra [-128,127] kirp."""
    return np.clip(round_half_away(np.float32(v)), -128, 127).astype(np.int8)


def act_params(lo, hi):
    """Aktivasyon icin asimetrik nicemleme parametreleri."""
    lo, hi = float(min(lo, 0.0)), float(max(hi, 0.0))
    scale = np.float32((hi - lo) / 255.0) if hi > lo else np.float32(1.0)
    zp = int(np.clip(round_half_away(np.float32(-128.0 - lo / scale)), -128, 127))
    return scale, zp


def weight_params(W):
    """Agirliklar simetrik (zero_point = 0) - standart pratik."""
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


# --------------------------------------------------- C basligi yazicilari

def c_int8_array(name, arr):
    body = ", ".join(str(int(v)) for v in arr.ravel())
    wrapped = []
    while body:
        cut = body.rfind(",", 0, 76)
        cut = len(body) if cut < 0 else cut + 1
        wrapped.append("    " + body[:cut].strip())
        body = body[cut:].strip()
    return f"static const int8_t {name}[{arr.size}] = {{\n" + "\n".join(wrapped) + "\n};\n"


def c_i32_array(name, arr):
    body = ", ".join(str(int(v)) for v in arr.ravel())
    return f"static const int32_t {name}[{arr.size}] = {{ {body} }};\n"


def c_f32_array(name, arr):
    body = ", ".join(f"{float(v):.8g}f" for v in arr.ravel())
    return f"static const float {name}[{arr.size}] = {{ {body} }};\n"


def main() -> int:
    m = np.load(ART / "model_x_siz.npz")
    Ws = [m[f"W{i}"] for i in range(4)]
    bs = [m[f"b{i}"] for i in range(4)]
    mu, sd, cols = m["mu"], m["sd"], m["cols"]
    thr = float(m["thr01"])

    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64)[:, cols], d["y"], d["file_id"]
    train_files = m["train_files"]
    Xtr = (X[(y == 0) & np.isin(fid, train_files)] - mu) / sd

    # --- aktivasyon araliklari: EGITIM verisinden ---
    # Kalibrasyon min/max ile. Persentil kirpmasi (99.9/99.99) denendi ve
    # DAHA KOTU cikti: bu agin aktivasyonlarinda sorunlu aykiri deger yok,
    # kirpmak gercek sinyali atiyor. Spearman 0.990 -> 0.946'ya dusuyordu.
    h, ranges = Xtr, []
    ranges.append((h.min(), h.max()))
    for i, (W, b) in enumerate(zip(Ws, bs)):
        z = h @ W + b
        h = np.maximum(z, 0.0) if i < 3 else z
        ranges.append((h.min(), h.max()))

    acts = [act_params(lo, hi) for lo, hi in ranges]
    wq_p = [weight_params(W) for W in Ws]

    # --- agirlik / bias nicemleme ---
    Wq, bq = [], []
    for i, (W, b) in enumerate(zip(Ws, bs)):
        w_s, _ = wq_p[i]
        in_s   = acts[i][0]
        Wq.append(np.clip(round_half_away(np.float32(W / w_s)), -128, 127).astype(np.int8))
        # bias olcegi in_scale*w_scale, zero_point 0 (TFLite ile ayni kural)
        bq.append(np.round(b / (float(in_s) * float(w_s))).astype(np.int32))

    def quant_forward(xn):
        xq = round_sat_int8(np.float32(xn) / acts[0][0] + np.float32(acts[0][1]))
        h = xq
        for i in range(4):
            h = q_dense(h, Wq[i], bq[i],
                        acts[i][0], acts[i][1], wq_p[i][0], wq_p[i][1],
                        acts[i+1][0], acts[i+1][1], relu=(i < 3))
        return xq, h

    # --- float vs INT8 karsilastirmasi ---
    def float_err(xn):
        h = xn
        for i, (W, b) in enumerate(zip(Ws, bs)):
            z = h @ W + b
            h = np.maximum(z, 0.0) if i < 3 else z
        return np.mean((h - xn) ** 2, axis=1)

    Xn_all = (X - mu) / sd
    ef = float_err(Xn_all)
    eq = []
    for i in range(Xn_all.shape[0]):
        xq, oq = quant_forward(Xn_all[i])
        a = (xq.astype(np.float32) - acts[0][1]) * acts[0][0]
        r = (oq.astype(np.float32) - acts[4][1]) * acts[4][0]
        eq.append(float(np.mean((a - r) ** 2)))
    eq = np.asarray(eq)
    # Anlamli olcut Spearman: esik INT8 hatalarindan yeniden hesaplandigi
    # icin mutlak olcek degil SIRALAMA onemli.
    from scipy.stats import spearmanr
    print(f"float vs INT8  Pearson {np.corrcoef(ef, eq)[0,1]:.3f}  "
          f"Spearman {spearmanr(ef, eq).statistic:.3f}  <- sıralama korunumu")

    # ESIK INT8 MODELINDEN: cihaz INT8 kosuyor, float esigi gecerli degil.
    val_mask = (y == 0) & np.isin(fid, m["val_files"])
    thr = float(np.quantile(eq[val_mask], 0.99))

    def rec_alarm(err, on, need=2):
        off = on * 0.6
        c = 0
        for v in err:
            if v > on:
                c += 1
                if c >= need: return True
            else:
                c = 0
        return False

    print(f"\nINT8 modelin kayit bazli performansi (esik {thr:.6g}):")
    print(f"  {'sinif':14s}{'ardisik=2':>12s}{'ardisik=3':>12s}")
    for c, nm in ((0, "saglikli(FP)"), (1, "imbalance"), (2, "h-misalign")):
        files = m["test_files"] if c == 0 else np.unique(fid[y == c])
        r = [np.mean([rec_alarm(eq[fid == f], thr, nd) for f in files]) for nd in (2, 3)]
        print(f"  {nm:14s}{r[0]*100:11.1f}%{r[1]*100:11.1f}%")
    print()

    # --- model_data.h ---
    n_par = sum(w.size for w in Wq) + sum(b.size for b in bq)
    flash = sum(w.size for w in Wq) + 4 * sum(b.size for b in bq)
    lines = [
        "/* model_data.h - OTOMATIK URETILDI: ml/09_export_int8.py",
        " * Elle duzenlemeyin. Yeniden uretmek icin scripti calistirin.",
        " *",
        f" * Mimari    : {' -> '.join(str(W.shape[0]) for W in Ws)} -> {Ws[-1].shape[1]}",
        f" * Parametre : {n_par}",
        f" * Flash     : {flash} bayt (agirlik int8 + bias int32)",
        " */",
        "#ifndef MODEL_DATA_H", "#define MODEL_DATA_H", "",
        '#include "vad_pipeline.h"', "",
        f"#define VAD_MODEL_LAYERS      {len(Ws)}",
        f"#define VAD_MODEL_INPUT_DIM   {Ws[0].shape[0]}",
        f"#define VAD_MODEL_MAX_DIM     {max(max(W.shape) for W in Ws)}", "",
        "/* Modelin kullandigi oznitelik indeksleri (vad_features cikisinda). */",
        f"#define VAD_MODEL_FEATURE_COUNT {len(cols)}",
        c_int8_array("vad_model_feature_idx", np.asarray(cols, dtype=np.int8)),
        "/* Standartlastirma: xn = (x - mu) / sd. Egitim setinden hesaplandi. */",
        c_f32_array("vad_model_mu", mu),
        c_f32_array("vad_model_sd", sd), "",
        "/* Anomali esigi (hedef pencere yanlis alarm orani %1). */",
        f"#define VAD_MODEL_THRESHOLD   {thr:.8g}f", "",
        "/* Giris tensorunun nicemleme parametreleri. */",
        f"#define VAD_MODEL_IN_SCALE    {float(acts[0][0]):.8g}f",
        f"#define VAD_MODEL_IN_ZP       {acts[0][1]}", "",
        f"#define VAD_MODEL_OUT_SCALE   {float(acts[4][0]):.8g}f",
        f"#define VAD_MODEL_OUT_ZP      {acts[4][1]}", "",
    ]
    for i in range(4):
        lines += [f"/* --- katman {i}: {Ws[i].shape[0]} -> {Ws[i].shape[1]}"
                  f"{' (ReLU)' if i < 3 else ' (dogrusal)'} --- */",
                  c_int8_array(f"vad_w{i}", Wq[i].T),   # C yerlesimi: [out][in]
                  c_i32_array(f"vad_b{i}", bq[i]), ""]

    lines += ["/* Katman tablosu. vad_model.h'deki vad_dense_layer_t ile uyumlu. */",
              "static const vad_dense_layer_t vad_model_layers[VAD_MODEL_LAYERS] = {"]
    for i in range(4):
        lines.append(
            f"    {{ vad_w{i}, vad_b{i}, {Ws[i].shape[0]}u, {Ws[i].shape[1]}u,\n"
            f"      {{ {float(acts[i][0]):.8g}f, {acts[i][1]} }},"
            f" {{ {float(wq_p[i][0]):.8g}f, {wq_p[i][1]} }},"
            f" {{ {float(acts[i+1][0]):.8g}f, {acts[i+1][1]} }},\n"
            f"      {'true' if i < 3 else 'false'} }},")
    lines += ["};", "",
              "/* Hattin tamamini tanimlayan paket. core/vad_pipeline.c bunu alir;",
              " * boylece vad_sim ve ESP32 gorevi AYNI kodu cagirir. */",
              "static const vad_model_bundle_t vad_model_bundle = {",
              "    vad_model_layers, VAD_MODEL_LAYERS,",
              "    vad_model_feature_idx, vad_model_mu, vad_model_sd,",
              "    VAD_MODEL_INPUT_DIM,",
              "    { VAD_MODEL_IN_SCALE,  VAD_MODEL_IN_ZP  },",
              "    { VAD_MODEL_OUT_SCALE, VAD_MODEL_OUT_ZP }",
              "};", "", "#endif /* MODEL_DATA_H */"]
    HDR_MODEL.parent.mkdir(parents=True, exist_ok=True)
    HDR_MODEL.write_text("\n".join(lines), encoding="utf-8")
    print(f"yazildi -> {HDR_MODEL.relative_to(ROOT.parent)}  ({flash} bayt model)")

    # --- golden_vectors.h: her siniftan ornek ---
    rng = np.random.default_rng(7)
    idx = np.concatenate([rng.choice(np.where(y == c)[0], N_GOLDEN // 3, replace=False)
                          for c in (0, 1, 2)])
    gin, gout = [], []
    for i in idx:
        xq, oq = quant_forward(Xn_all[i])
        gin.append(xq); gout.append(oq)
    gin, gout = np.stack(gin), np.stack(gout)

    g = ["/* golden_vectors.h - OTOMATIK URETILDI: ml/09_export_int8.py",
         " *",
         " * Python'daki nicemlenmis modelin girdi/cikti ciftleri. C testi",
         " * ayni girdiler icin BIREBIR ayni int8 ciktilari uretmek zorundadir.",
         " * Tek bir deger tutmazsa yuvarlama veya nicemleme kurallari",
         " * ayrismis demektir.",
         " */",
         "#ifndef GOLDEN_VECTORS_H", "#define GOLDEN_VECTORS_H", "",
         "#include <stdint.h>", "",
         f"#define GOLDEN_COUNT {len(idx)}",
         f"#define GOLDEN_IN_DIM  {gin.shape[1]}",
         f"#define GOLDEN_OUT_DIM {gout.shape[1]}", ""]
    g.append(f"static const int8_t golden_input[GOLDEN_COUNT][GOLDEN_IN_DIM] = {{")
    for r in gin:
        g.append("    { " + ", ".join(f"{int(v):4d}" for v in r) + " },")
    g += ["};", ""]
    g.append(f"static const int8_t golden_output[GOLDEN_COUNT][GOLDEN_OUT_DIM] = {{")
    for r in gout:
        g.append("    { " + ", ".join(f"{int(v):4d}" for v in r) + " },")
    g += ["};", "", "#endif /* GOLDEN_VECTORS_H */"]
    HDR_GOLDEN.parent.mkdir(parents=True, exist_ok=True)
    HDR_GOLDEN.write_text("\n".join(g), encoding="utf-8")
    print(f"yazildi -> {HDR_GOLDEN.relative_to(ROOT.parent)}  ({len(idx)} vektor)")

    export_pipeline_golden(Ws, bs, mu, sd, cols, acts, wq_p, Wq, bq)
    return 0


# --------------------------------------------------- uctan uca golden

WINDOW_LEN = 256


def export_pipeline_golden(Ws, bs, mu, sd, cols, acts, wq_p, Wq, bq):
    """HAM PENCEREDEN hata degerine kadar tum hattin golden verisi.

    Model-ici golden vektorler yalnizca katmanlari dogruluyordu. Bu ise
    oznitelik cikarimi, oznitelik secimi, standartlastirma, nicemleme,
    katmanlar ve hata hesabinin TAMAMINI kapsar."""
    import importlib.util
    spec = importlib.util.spec_from_file_location("prep", ROOT / "02_preprocess.py")
    prep = importlib.util.module_from_spec(spec); spec.loader.exec_module(prep)

    traces = sorted((ROOT.parent / "sim" / "traces").glob("*.csv"))
    if not traces:
        print("ATLANDI: sim/traces bos (once ml/10_export_sim_traces.py)")
        return

    rows = []
    for t in traces[:6]:
        sig = np.loadtxt(t, delimiter=",", dtype=np.int16)
        # kayittan ortadan bir pencere al
        s0 = (sig.shape[0] // 2) & ~1
        win = sig[s0:s0 + WINDOW_LEN]
        if win.shape[0] < WINDOW_LEN:
            continue

        feats = prep.features_from_window(win)                    # 12 oznitelik
        xn = ((feats[cols].astype(np.float32) - np.float32(mu))
              / np.float32(sd)).astype(np.float32)

        xq = round_sat_int8(np.float32(xn) / acts[0][0] + np.float32(acts[0][1]))
        h = xq
        for i in range(4):
            h = q_dense(h, Wq[i], bq[i], acts[i][0], acts[i][1],
                        wq_p[i][0], wq_p[i][1], acts[i+1][0], acts[i+1][1],
                        relu=(i < 3))

        a = (xq.astype(np.float32) - np.float32(acts[0][1])) * np.float32(acts[0][0])
        r = (h.astype(np.float32)  - np.float32(acts[4][1])) * np.float32(acts[4][0])
        acc = np.float32(0.0)
        for k in range(len(a)):                       # C ile ayni: float32 birikim
            d = np.float32(a[k] - r[k]); acc = np.float32(acc + d * d)
        err = float(np.float32(acc / np.float32(len(a))))
        rows.append((t.stem, win, err))

    out = ROOT.parent / "test" / "support" / "golden_pipeline.h"
    g = ["/* golden_pipeline.h - OTOMATIK URETILDI: ml/09_export_int8.py",
         " *",
         " * HAM PENCEREDEN hata degerine kadar TUM hattin referans verisi.",
         " * vad_pipeline_run ayni pencere icin ayni hatayi uretmelidir.",
         " * Kapsanan adimlar: oznitelik cikarimi, oznitelik secimi,",
         " * standartlastirma, INT8 nicemleme, 4 katman, yeniden uretim hatasi.",
         " */",
         "#ifndef GOLDEN_PIPELINE_H", "#define GOLDEN_PIPELINE_H", "",
         "#include <stdint.h>", "",
         f"#define GP_COUNT      {len(rows)}",
         f"#define GP_WINDOW_LEN {WINDOW_LEN}", "",
         "typedef struct { const char *name; float expected_error; } gp_meta_t;", ""]

    g.append("static const gp_meta_t gp_meta[GP_COUNT] = {")
    for name, _w, err in rows:
        g.append(f'    {{ "{name}", {err:.9g}f }},')
    g += ["};", ""]

    g.append("static const int16_t gp_window[GP_COUNT][GP_WINDOW_LEN][3] = {")
    for _name, w, _e in rows:
        g.append("  {")
        for r_ in w:
            g.append("    {%6d,%6d,%6d}," % (r_[0], r_[1], r_[2]))
        g.append("  },")
    g += ["};", "", "#endif /* GOLDEN_PIPELINE_H */"]

    out.write_text("\n".join(g), encoding="utf-8")
    print(f"yazildi -> {out.relative_to(ROOT.parent)}  "
          f"({len(rows)} pencere, {out.stat().st_size/1024:.0f} KB)")
    for name, _w, err in rows:
        print(f"    {name:34s} beklenen hata {err:.6f}")


if __name__ == "__main__":
    sys.exit(main())
