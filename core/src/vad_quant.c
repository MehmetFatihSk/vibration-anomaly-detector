/* vad_quant.c - Affine (per-tensor) INT8 nicemleme.
 *
 * Kirpma (clamp) TAMSAYIYA DONUSUMDEN ONCE, float alaninda yapilir.
 * Sebebi standart bir kural: aralik disi bir float'i tamsayiya donusturmek
 * C'de TANIMSIZ DAVRANISTIR. 1e30f degerini once [-128, 127] araligina
 * cekip sonra cast etmek bu tuzagi tamamen ortadan kaldirir; ayrica
 * UBSan altinda kosan testler bunu dogrular.
 */
#include "vad_quant.h"

#include <math.h>

#define Q_MIN (-128.0f)
#define Q_MAX ( 127.0f)

/* "half away from zero": 0.5 -> 1, -0.5 -> -1, 2.5 -> 3.
 * NumPy'nin np.round'u (banker yuvarlamasi) 2.5 icin 2 verirdi; Python
 * export hatti bu yuzden np.sign(x) * np.floor(np.abs(x) + 0.5) kullanir. */
static float round_half_away(float v)
{
    return (v >= 0.0f) ? floorf(v + 0.5f) : ceilf(v - 0.5f);
}

int8_t vad_round_saturate_int8(float v)
{
    if (isnan(v)) {
        return 0; /* tamsayiya donusum tanimsiz olurdu */
    }
    v = round_half_away(v);
    if (v < Q_MIN) { v = Q_MIN; }
    if (v > Q_MAX) { v = Q_MAX; }
    return (int8_t)v; /* artik aralik icinde: cast guvenli */
}

int8_t vad_quantize_scalar(float x, vad_quant_params_t p)
{
    /* NaN'in isareti yoktur; doygunluga gidemez, "sifir" karsiligina duser. */
    if (isnan(x) || !(p.scale > 0.0f)) {
        return vad_round_saturate_int8((float)p.zero_point);
    }

    /* +/-sonsuz burada dogal olarak +/-sonsuz kalir ve clamp'te doygunlasir. */
    const float scaled = round_half_away(x / p.scale) + (float)p.zero_point;
    return vad_round_saturate_int8(scaled);
}

float vad_dequantize_scalar(int8_t q, vad_quant_params_t p)
{
    return p.scale * (float)((int32_t)q - p.zero_point);
}

vad_status_t vad_quantize_array(const float *src, int8_t *dst,
                                uint16_t n, vad_quant_params_t p)
{
    if ((src == NULL) || (dst == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((n == 0u) || !(p.scale > 0.0f)) {
        return VAD_ERR_PARAM; /* dst'ye dokunulmaz */
    }

    for (uint16_t i = 0u; i < n; i++) {
        dst[i] = vad_quantize_scalar(src[i], p);
    }
    return VAD_OK;
}

vad_status_t vad_dequantize_array(const int8_t *src, float *dst,
                                  uint16_t n, vad_quant_params_t p)
{
    if ((src == NULL) || (dst == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((n == 0u) || !(p.scale > 0.0f)) {
        return VAD_ERR_PARAM;
    }

    for (uint16_t i = 0u; i < n; i++) {
        dst[i] = vad_dequantize_scalar(src[i], p);
    }
    return VAD_OK;
}
