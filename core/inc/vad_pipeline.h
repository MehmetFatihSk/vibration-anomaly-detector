/* vad_pipeline.h - Pencereden anomali skoruna kadar TEK hat.
 *
 * Cikarim zinciri TEK yerde tanimlidir. Host simulatoru (sim/vad_sim.c)
 * ve ESP32 gorevi (firmware/src/tasks/task_inference.cpp) ayni fonksiyonu
 * cagirir; kopyalanmis hat kabul edilmez.
 *
 * ZINCIR
 *   pencere -> oznitelik -> oznitelik secimi -> standartlastirma
 *           -> INT8 nicemleme -> katmanlar -> yeniden uretim hatasi
 *
 * BELLEK: modul bellek AYIRMAZ. Hem model verisi hem ara tamponlar
 * cagiran tarafindan verilir. Bu sayede ayni fonksiyon macOS testinde,
 * vad_sim'de ve ESP32 gorevinde degistirilmeden calisir.
 */
#ifndef VAD_PIPELINE_H
#define VAD_PIPELINE_H

#include "vad_features.h"   /* VAD_FEATURE_COUNT: scratch->feats boyutu */
#include "vad_model.h"
#include "vad_quant.h"
#include "vad_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Egitilmis modelin tamami. Ornegi model_data.h icinde uretilir. */
typedef struct {
    const vad_dense_layer_t *layers;
    uint8_t                  layer_count;

    /* Modelin kullandigi oznitelik indeksleri (vad_features cikisinda).
     * Egitimde x ekseni dislandigi icin bu dizi 12 ozniteligin
     * yalnizca bir altkumesini secer. */
    const int8_t            *feature_idx;
    const float             *mu;   /* input_dim elemanli */
    const float             *sd;   /* input_dim elemanli, hepsi > 0 */
    uint16_t                 input_dim;

    vad_quant_params_t       in_q;
    vad_quant_params_t       out_q;
} vad_model_bundle_t;

/* Cagiranin sagladigi ara tamponlar. Hicbiri NULL olamaz.
 *   feats     : VAD_FEATURE_COUNT elemanli
 *   xn, qin   : input_dim elemanli
 *   scratch_a/b: en genis katman cikisi kadar (ping-pong) */
typedef struct {
    float  *feats;
    float  *xn;
    int8_t *qin;
    int8_t *scratch_a;
    int8_t *scratch_b;
} vad_scratch_t;

/* --- TOPLULUK ---
 *
 * Sinirli egitim verisiyle tek model rastgele baslangica duyarlidir:
 * capraz dogrulamada tespit orani tohuma gore +/-6 puan degisir. Ayni
 * veriyle farkli tohumlarla egitilmis uyelerin hatalari ortalandiginda
 * sapma 0.2 puana iner ve tespit orani yukselir.
 *
 * Cihazdaki maliyet: uye basina ~304 bayt flash ve bir cikarim daha.
 * RAM DEGISMEZ - uyeler sirayla kosar, ayni ara tamponlari paylasir. */
typedef struct {
    const vad_model_bundle_t *members;
    uint8_t                   count;
} vad_ensemble_t;

/* Pencereyi topluluktan gecirir; hata, uyelerin hatalarinin ortalamasidir.
 * Oznitelik cikarimi BIR KEZ yapilir (en pahali adim odur). */
vad_status_t vad_ensemble_run(const vad_ensemble_t *ensemble,
                              const vad_scratch_t  *scratch,
                              const vad_sample_t   *window,
                              uint16_t              window_len,
                              float                *err_out);

#ifdef __cplusplus
}
#endif
#endif /* VAD_PIPELINE_H */
