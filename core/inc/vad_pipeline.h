/* vad_pipeline.h - Pencereden anomali skoruna kadar TEK hat.
 *
 * NEDEN VAR: bu zincir daha once iki yerde ayri ayri yazilmisti
 * (sim/vad_sim.c ve firmware/src/tasks/task_inference.cpp) ve kopyalar
 * birbirinden ayrismaya baslamisti. Projenin iddiasi "ayni kod host'ta
 * ve cihazda kosuyor"; bu iddia hattin da tek olmasini gerektirir.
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

/* Bir pencereyi bastan sona isler ve yeniden uretim hatasini dondurur.
 * Hata durumunda *err_out'a dokunulmaz. */
vad_status_t vad_pipeline_run(const vad_model_bundle_t *model,
                              const vad_scratch_t      *scratch,
                              const vad_sample_t       *window,
                              uint16_t                  window_len,
                              float                    *err_out);

#ifdef __cplusplus
}
#endif
#endif /* VAD_PIPELINE_H */
