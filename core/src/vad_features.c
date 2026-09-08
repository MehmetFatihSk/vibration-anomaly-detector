/* vad_features.c - Pencereden 12 elemanli oznitelik vektoru cikarimi.
 *
 * Her eksen bagimsiz islenir; eksen basina tek gecis toplamlari toplanir,
 * ikinci gecis yalnizca sifir gecisleri icin yapilir (ortalama once
 * bilinmek zorunda oldugu icin kacinilmaz).
 *
 * Durum tutulmaz, bellek ayrilmaz: saf fonksiyon.
 */
#include "vad_features.h"

#include <math.h>

/* Eksene indeksle erisim. Struct'i int16_t dizisine cast etmek dolgu (padding)
 * varsayimi gerektirirdi; switch tasinabilir ve derleyici zaten optimize eder. */
static int16_t axis_value(const vad_sample_t *s, uint16_t axis)
{
    switch (axis) {
        case 0u:  return s->x;
        case 1u:  return s->y;
        default:  return s->z;
    }
}

static void extract_axis(const vad_sample_t *window,
                         uint16_t            n,
                         uint16_t            axis,
                         float              *dst)
{
    /* 64-bit birikim: n=65535 ve |v|=32767 sinirinda kare toplami 32 bite
     * sigmaz. Pratikte n=256 olacak ama dogruluk varsayima birakilmaz. */
    int64_t sum    = 0;
    int64_t sum_sq = 0;
    int16_t vmin   = axis_value(&window[0], axis);
    int16_t vmax   = vmin;

    for (uint16_t i = 0u; i < n; i++) {
        const int16_t v = axis_value(&window[i], axis);
        sum    += (int64_t)v;
        sum_sq += (int64_t)v * (int64_t)v;
        if (v < vmin) { vmin = v; }
        if (v > vmax) { vmax = v; }
    }

    const float nf   = (float)n;
    const float mean = (float)sum / nf;
    const float rms  = sqrtf((float)sum_sq / nf);
    const float p2p  = (float)((int32_t)vmax - (int32_t)vmin);

    /* Sifir gecisleri ORTALAMA etrafinda sayilir; ivmeolcerdeki yer cekimi
     * ofseti yuzunden mutlak sifir anlamsizdir. Sapmasi tam sifir olan ornek
     * taraf degistirmis sayilmaz. */
    uint16_t crossings = 0u;
    float    prev      = (float)axis_value(&window[0], axis) - mean;
    for (uint16_t i = 1u; i < n; i++) {
        const float cur = (float)axis_value(&window[i], axis) - mean;
        if (((prev > 0.0f) && (cur < 0.0f)) ||
            ((prev < 0.0f) && (cur > 0.0f))) {
            crossings = (uint16_t)(crossings + 1u);
        }
        prev = cur;
    }

    dst[VAD_FEAT_RMS] = rms;
    dst[VAD_FEAT_P2P] = p2p;
    /* Crest: genlikten bagimsiz "sivrilik". rms sifirken tanimsiz oldugu icin
     * 0 doner - sifir sinyalin sivriligi yoktur. */
    dst[VAD_FEAT_CREST] = (rms > 0.0f) ? ((p2p * 0.5f) / rms) : 0.0f;
    dst[VAD_FEAT_ZCR]   = (float)crossings / (nf - 1.0f);
}

vad_status_t vad_features_extract(const vad_sample_t *window,
                                  uint16_t            n,
                                  float              *out,
                                  uint16_t            out_len)
{
    if ((window == NULL) || (out == NULL)) {
        return VAD_ERR_NULL;
    }
    if (n < 2u) {
        return VAD_ERR_PARAM; /* zcr icin en az bir ornek cifti gerekir */
    }
    if (out_len < VAD_FEATURE_COUNT) {
        return VAD_ERR_PARAM; /* out'a dokunulmaz */
    }

    for (uint16_t axis = 0u; axis < VAD_AXIS_COUNT; axis++) {
        extract_axis(window, n, axis, &out[axis * VAD_FEATURES_PER_AXIS]);
    }
    return VAD_OK;
}
