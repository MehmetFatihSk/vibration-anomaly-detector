/* vad_pipeline.c - Pencereden anomali skoruna tek hat. */
#include "vad_pipeline.h"

#include "vad_anomaly.h"
#include "vad_features.h"

vad_status_t vad_pipeline_run(const vad_model_bundle_t *model,
                              const vad_scratch_t      *scratch,
                              const vad_sample_t       *window,
                              uint16_t                  window_len,
                              float                    *err_out)
{
    if ((model == NULL) || (scratch == NULL) ||
        (window == NULL) || (err_out == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((model->layers == NULL) || (model->feature_idx == NULL) ||
        (model->mu == NULL) || (model->sd == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((scratch->feats == NULL) || (scratch->xn == NULL) ||
        (scratch->qin == NULL) || (scratch->scratch_a == NULL) ||
        (scratch->scratch_b == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((model->layer_count == 0u) || (model->input_dim == 0u)) {
        return VAD_ERR_PARAM;
    }

    vad_status_t st = vad_features_extract(window, window_len,
                                           scratch->feats, VAD_FEATURE_COUNT);
    if (st != VAD_OK) {
        return st;
    }

    /* Oznitelik secimi + standartlastirma: egitimde uygulanan donusumun
     * birebir aynisi. mu/sd egitim setinden gelir ve model_data.h icinde
     * gomuludur - cihaz kendi istatistigini hesaplamaz. */
    for (uint16_t i = 0u; i < model->input_dim; i++) {
        const int8_t idx = model->feature_idx[i];
        if ((idx < 0) || ((uint16_t)idx >= VAD_FEATURE_COUNT)) {
            return VAD_ERR_PARAM;
        }
        if (!(model->sd[i] > 0.0f)) {
            return VAD_ERR_PARAM; /* sifira bolme */
        }
        scratch->xn[i] = (scratch->feats[(uint16_t)idx] - model->mu[i])
                         / model->sd[i];
    }

    st = vad_quantize_array(scratch->xn, scratch->qin,
                            model->input_dim, model->in_q);
    if (st != VAD_OK) {
        return st;
    }

    /* Katmanlar iki tampon arasinda ping-pong yapar. */
    const int8_t *src = scratch->qin;
    int8_t       *dst = scratch->scratch_a;
    for (uint8_t l = 0u; l < model->layer_count; l++) {
        st = vad_dense_forward(&model->layers[l], src, dst);
        if (st != VAD_OK) {
            return st;
        }
        src = dst;
        dst = (dst == scratch->scratch_a) ? scratch->scratch_b
                                          : scratch->scratch_a;
    }

    return vad_anomaly_error(scratch->qin, model->in_q,
                             src, model->out_q,
                             model->input_dim, err_out);
}
