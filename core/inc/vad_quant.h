/* vad_quant.h - Affine (per-tensor) INT8 nicemleme.
 *
 * NEDEN: 12 float'luk oznitelik vektoru ve modelin agirliklari int8 olarak
 * saklanir. Bellek 4 kat kucuur ve carpimlar tamsayi alaninda yapilir.
 *
 * SEMA (per-tensor): tum tensor icin TEK scale ve TEK zero_point.
 *
 *     q = clamp( round(x / scale) + zero_point , -128, 127 )
 *     x = scale * (q - zero_point)
 *
 * YUVARLAMA KURALI - PROJENIN EN KIRILGAN NOKTASI
 *   "half away from zero" kullanilir:  0.5 -> 1,  -0.5 -> -1,  2.5 -> 3
 *   NumPy'nin varsayilan np.round'u BANKER YUVARLAMASI yapar (2.5 -> 2).
 *   Python export hatti bu yuzden np.round KULLANMAYACAK; esdegeri:
 *
 *       np.sign(x) * np.floor(np.abs(x) + 0.5)
 *
 *   Bu kural bozulursa Asama 4'teki bit-exact testi duser. Test dusmesi
 *   iyi haberdir: sessiz bir dogruluk kaybindansa gurultulu bir hata.
 *
 * OZEL DEGERLER
 *   NaN        -> zero_point (yani 0.0'a karsilik gelen deger)
 *   +/-sonsuz  -> 127 / -128 (dogal doygunluk)
 *   scale <= 0 -> gecersiz parametre
 *
 * BELLEK: durum tutulmaz, bellek ayrilmaz.
 */
#ifndef VAD_QUANT_H
#define VAD_QUANT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "vad_types.h"

typedef struct {
    float   scale;      /* daima > 0 */
    int32_t zero_point; /* [-128, 127] */
} vad_quant_params_t;

/* "half away from zero" yuvarlama + [-128, 127] doygunlugu.
 *
 * Yuvarlama kuralinin TEK tanimi burasidir. Hem nicemleme hem de dense
 * katmanin yeniden olceklemesi bu fonksiyonu cagirir; boylece iki yerde
 * ayrisma ihtimali ortadan kalkar.
 *
 * Kirpma tamsayiya donusumden ONCE yapilir: aralik disi bir float'i
 * tamsayiya cevirmek C'de tanimsiz davranistir. NaN -> 0. */
int8_t vad_round_saturate_int8(float v);

/* Skaler donusumler: parametre DEGER olarak gecer (8 bayt), boylece
 * NULL kontrolu gerekmez ve fonksiyonlar dogrudan deger dondurur. */
int8_t vad_quantize_scalar(float x, vad_quant_params_t p);
float  vad_dequantize_scalar(int8_t q, vad_quant_params_t p);

/* Dizi donusumleri. src ve dst ayni uzunlukta (n) olmalidir.
 * NULL pointer -> VAD_ERR_NULL, n == 0 veya scale <= 0 -> VAD_ERR_PARAM.
 * Hata halinde dst'ye dokunulmaz. */
vad_status_t vad_quantize_array(const float *src, int8_t *dst,
                                uint16_t n, vad_quant_params_t p);

vad_status_t vad_dequantize_array(const int8_t *src, float *dst,
                                  uint16_t n, vad_quant_params_t p);

#ifdef __cplusplus
}
#endif

#endif /* VAD_QUANT_H */
