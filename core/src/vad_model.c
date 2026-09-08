/* vad_model.c - INT8 dense katman cekirdegi.
 *
 * Ic dongu tamamen tamsayidir; noron basina tek bir float carpim
 * (yeniden olcekleme) yapilir. Yuvarlama vad_round_saturate_int8'e
 * devredilir - kural tek yerde tanimlidir.
 */
#include "vad_model.h"

vad_status_t vad_dense_forward(const vad_dense_layer_t *layer,
                               const int8_t            *input,
                               int8_t                  *output)
{
    if ((layer == NULL) || (input == NULL) || (output == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((layer->weights == NULL) || (layer->bias == NULL)) {
        return VAD_ERR_NULL;
    }
    if ((layer->in_dim == 0u) || (layer->out_dim == 0u)) {
        return VAD_ERR_PARAM;
    }
    if (!(layer->in_q.scale  > 0.0f) ||
        !(layer->w_q.scale   > 0.0f) ||
        !(layer->out_q.scale > 0.0f)) {
        return VAD_ERR_PARAM; /* output'a dokunulmaz */
    }

    /* M, katman basina tek kez hesaplanir. */
    const float M = (layer->in_q.scale * layer->w_q.scale) / layer->out_q.scale;

    /* ReLU'nun alt siniri nicemlenmis alandaki "sifir"dir: out_zp. */
    const int8_t relu_floor = vad_round_saturate_int8((float)layer->out_q.zero_point);

    for (uint16_t j = 0u; j < layer->out_dim; j++) {
        /* bias zaten in_scale*w_scale olceginde ve zero_point'i 0'dir,
         * bu yuzden dogrudan birikim baslangici olarak kullanilir. */
        int32_t       acc = layer->bias[j];
        const int8_t *row = &layer->weights[(uint32_t)j * (uint32_t)layer->in_dim];

        for (uint16_t i = 0u; i < layer->in_dim; i++) {
            const int32_t iv = (int32_t)input[i] - layer->in_q.zero_point;
            const int32_t wv = (int32_t)row[i]   - layer->w_q.zero_point;
            acc += iv * wv;
        }

        int8_t q = vad_round_saturate_int8(((float)acc * M) +
                                           (float)layer->out_q.zero_point);
        if (layer->relu && (q < relu_floor)) {
            q = relu_floor;
        }
        output[j] = q;
    }

    return VAD_OK;
}
