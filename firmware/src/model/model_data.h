/* model_data.h - OTOMATIK URETILDI: ml/09_export_int8.py
 * Elle duzenlemeyin. Yeniden uretmek icin scripti calistirin.
 *
 * Mimari    : 8 -> 8 -> 4 -> 8 -> 8
 * Parametre : 220
 * Flash     : 304 bayt (agirlik int8 + bias int32)
 */
#ifndef MODEL_DATA_H
#define MODEL_DATA_H

#include "vad_pipeline.h"

#define VAD_MODEL_LAYERS      4
#define VAD_MODEL_INPUT_DIM   8
#define VAD_MODEL_MAX_DIM     8

/* Modelin kullandigi oznitelik indeksleri (vad_features cikisinda). */
#define VAD_MODEL_FEATURE_COUNT 8
static const int8_t vad_model_feature_idx[8] = {
    4, 5, 6, 7, 8, 9, 10,
    11
};

/* Standartlastirma: xn = (x - mu) / sd. Egitim setinden hesaplandi. */
static const float vad_model_mu[8] = { 64.486875f, 313.14396f, 2.4253734f, 0.36697627f, 711.53419f, 2705.2531f, 2.0420129f, 0.19794816f };

static const float vad_model_sd[8] = { 24.724942f, 122.56871f, 0.22754937f, 0.053304828f, 315.7204f, 871.89993f, 0.4822415f, 0.078710299f };


/* Anomali esigi (hedef pencere yanlis alarm orani %1). */
#define VAD_MODEL_THRESHOLD   0.22724389f

/* Giris tensorunun nicemleme parametreleri. */
#define VAD_MODEL_IN_SCALE    0.04838613f
#define VAD_MODEL_IN_ZP       -24

#define VAD_MODEL_OUT_SCALE   0.044641286f
#define VAD_MODEL_OUT_ZP      -4

/* --- katman 0: 8 -> 8 (ReLU) --- */
static const int8_t vad_w0[64] = {
    7, -10, -5, -17, -3, 13, 17, -19, 12, -27, 20, -20, -11, -13, 1, -14, 22,
    86, -15, -15, 7, 7, 2, 22, 0, 28, -10, 10, -12, 3, 17, 15, -127, -48, -9,
    54, -6, -68, 5, -74, -61, -49, -23, -23, -36, -10, 13, 14, 21, -11, -17,
    -12, -15, -21, -2, 1, -67, -97, 7, 82, 11, -38, 8,
    -32
};

static const int32_t vad_b0[8] = { 1927, 2491, 758, 2736, 1839, -495, 2033, -232 };


/* --- katman 1: 8 -> 4 (ReLU) --- */
static const int8_t vad_w1[32] = {
    2, 36, -24, 107, -7, 79, -6, 10, -5, 64, 24, 60, -70, 32, 35, 73, 70, 49,
    22, 20, -33, -31, -30, 36, 105, -55, -11, 51, -58, 127, 69,
    65
};

static const int32_t vad_b1[4] = { 910, 1086, 530, 1969 };


/* --- katman 2: 4 -> 8 (ReLU) --- */
static const int8_t vad_w2[32] = {
    -76, 52, 51, -22, -109, 127, 9, 15, 15, 60, 27, 84, -30, -7, 25, 74, -63,
    -92, -7, -22, -43, 37, -46, 24, 3, -39, -75, -47, 72, -67, -43,
    -11
};

static const int32_t vad_b2[8] = { 2067, -1321, -1253, 1199, 0, 3444, -354, 2866 };


/* --- katman 3: 8 -> 8 (dogrusal) --- */
static const int8_t vad_w3[64] = {
    -23, 50, -4, 4, -39, 1, 26, 0, 11, 31, 14, -33, -31, -21, -40, -8, 92, -43,
    54, -118, 22, -80, 9, -30, -58, -18, 12, -34, -14, 37, -10, -45, 88, -53,
    -45, 65, 0, 71, -19, -55, 42, -39, -23, 82, -6, -45, 29, -87, -47, 17, 43,
    -7, 12, -127, 17, -3, 20, -41, 51, -94, 49, 101, 39,
    -63
};

static const int32_t vad_b3[8] = { -405, -115, 1249, 1143, 1469, 977, -1792, -1470 };


/* Katman tablosu. vad_model.h'deki vad_dense_layer_t ile uyumlu. */
static const vad_dense_layer_t vad_model_layers[VAD_MODEL_LAYERS] = {
    { vad_w0, vad_b0, 8u, 8u,
      { 0.04838613f, -24 }, { 0.011460578f, 0 }, { 0.034098599f, -128 },
      true },
    { vad_w1, vad_b1, 8u, 4u,
      { 0.034098599f, -128 }, { 0.010895928f, 0 }, { 0.028153751f, -128 },
      true },
    { vad_w2, vad_b2, 4u, 8u,
      { 0.028153751f, -128 }, { 0.016381854f, 0 }, { 0.064852409f, -128 },
      true },
    { vad_w3, vad_b3, 8u, 8u,
      { 0.064852409f, -128 }, { 0.014326091f, 0 }, { 0.044641286f, -4 },
      false },
};

/* Hattin tamamini tanimlayan paket. core/vad_pipeline.c bunu alir;
 * boylece vad_sim ve ESP32 gorevi AYNI kodu cagirir. */
static const vad_model_bundle_t vad_model_bundle = {
    vad_model_layers, VAD_MODEL_LAYERS,
    vad_model_feature_idx, vad_model_mu, vad_model_sd,
    VAD_MODEL_INPUT_DIM,
    { VAD_MODEL_IN_SCALE,  VAD_MODEL_IN_ZP  },
    { VAD_MODEL_OUT_SCALE, VAD_MODEL_OUT_ZP }
};

#endif /* MODEL_DATA_H */