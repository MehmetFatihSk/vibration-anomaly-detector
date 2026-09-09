/* vad_features.h - Ham pencereden model girdisi uretimi.
 *
 * Model ham dalga formunu GORMEZ. 256 orneklik bir pencere burada
 * 12 sayiya indirgenir; autoencoder yalnizca bu 12 sayiyi gorur.
 * Boylece model ~400 parametrede kalir ve ESP32'ye statik olarak sigar.
 *
 * EKSEN BASINA 4 OZNITELIK (secim gerekcesi):
 *   rms   - genel titresim enerjisi. Balanssizlik arttikca buyur.
 *   p2p   - tepe-tepe genligi. Darbe siddetine duyarli.
 *   crest - p2p'nin yarisinin rms'e orani. Sinyalin "sivriligi":
 *           dengeli bir sinusoidde ~1.41'de kalir, darbeli
 *           (rulman kusuru) sinyallerde yukselir. Genlikten
 *           bagimsizdir, bu yuzden rms'in tekrari degildir.
 *   zcr   - ORTALAMA etrafindaki sifir gecis orani [0, 1].
 *           Baskin frekansin ucuz vekili. FFT gerektirmez.
 *
 * NOT: zcr sifir seviyesi degil ORTALAMA etrafinda hesaplanir; ivmeolcerde
 * yer cekimi kaynakli sabit bir ofset vardir ve mutlak sifir anlamsizdir.
 *
 * BELLEK: Bu modul bellek ayirmaz ve durum tutmaz (saf fonksiyon).
 *         Frekans alani ozniteligi bilincli olarak YOKTUR - once bu
 *         zaman alani kumesiyle baseline olculecek, FFT ancak
 *         gerekliligi olculdukten sonra eklenecek.
 */
#ifndef VAD_FEATURES_H
#define VAD_FEATURES_H

#ifdef __cplusplus
extern "C" {
#endif

#include "vad_types.h"

#define VAD_AXIS_COUNT        3u
#define VAD_FEATURES_PER_AXIS 4u
#define VAD_FEATURE_COUNT     (VAD_AXIS_COUNT * VAD_FEATURES_PER_AXIS) /* 12 */

/* out[] icindeki sira (sabittir; Python egitim hatti ayni sirayi kullanir):
 *
 *   [0] x.rms  [1] x.p2p  [2] x.crest  [3] x.zcr
 *   [4] y.rms  [5] y.p2p  [6] y.crest  [7] y.zcr
 *   [8] z.rms  [9] z.p2p  [10] z.crest [11] z.zcr
 */
typedef enum {
    VAD_FEAT_RMS   = 0,
    VAD_FEAT_P2P   = 1,
    VAD_FEAT_CREST = 2,
    VAD_FEAT_ZCR   = 3
} vad_feature_kind_t;

/* axis: 0=x, 1=y, 2=z */
#define VAD_FEATURE_INDEX(axis, kind) \
    (((axis) * VAD_FEATURES_PER_AXIS) + (kind))

/* Pencereden oznitelik vektorunu cikarir.
 *
 *   window   : kronolojik sirali ornekler (vad_rb_copy_window ciktisi)
 *   n        : pencere uzunlugu, en az 2 olmalidir
 *   out      : en az VAD_FEATURE_COUNT elemanli dizi (cagiran ayirir)
 *   out_len  : out'un eleman sayisi; VAD_FEATURE_COUNT'tan kucukse hata
 *
 * Donus: VAD_OK | VAD_ERR_NULL | VAD_ERR_PARAM
 * Hata durumunda out'a dokunulmaz. */
vad_status_t vad_features_extract(const vad_sample_t *window,
                                  uint16_t            n,
                                  float              *out,
                                  uint16_t            out_len);

#ifdef __cplusplus
}
#endif

#endif /* VAD_FEATURES_H */
