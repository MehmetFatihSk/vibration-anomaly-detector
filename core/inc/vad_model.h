/* vad_model.h - INT8 nicemlenmis tam bagli (dense) katman cekirdegi.
 *
 * NEDEN ELDE YAZILDI: TFLite Micro yerine bu cekirdek kullaniliyor.
 * Kazanci: tensor arena / allocator yok, dolayisiyla "dinamik bellek yok"
 * kurali yapisal olarak garanti; ve cikarim kodunun kendisi de Unity ile
 * birim testine tabi tutulabiliyor.
 *
 * ARITMETIK: "tamsayi birikim + tek float yeniden olcekleme"
 *
 *   acc(int32) = bias[j] + SUM_i (in[i] - in_zp) * (w[j][i] - w_zp)
 *   out[j]     = clamp( round(acc * M) + out_zp )
 *   M          = (in_scale * w_scale) / out_scale
 *
 *   Agir ic dongu (carp-topla) TAMAMEN tamsayidir - hizli ve tam dogru.
 *   Noron basina yalnizca TEK float carpim yapilir. TFLite'in tamsayi
 *   M0/shift numarasi gereksiz karmasiklik olurdu: ESP32'de FPU var.
 *
 * TASMA: in_dim <= 4096 ve |terim| <= 255*255 iken toplam int32'ye rahat
 *        sigar (4096 * 65025 ~= 2.7e8). Bu model icin in_dim <= 12.
 *
 * RELU: nicemlenmis alanda "sifir", out_zp degeridir. Bu yuzden ReLU
 *       alt siniri 0 degil out_zp'dir - sik yapilan bir hata.
 *
 * BELLEK: agirliklar ve bias cagiran tarafindan verilir (flash'ta const).
 *         Modul bellek ayirmaz, durum tutmaz.
 */
#ifndef VAD_MODEL_H
#define VAD_MODEL_H

#ifdef __cplusplus
extern "C" {
#endif

#include "vad_quant.h"
#include "vad_types.h"

typedef struct {
    const int8_t  *weights;  /* [out_dim * in_dim], satir bazli: w[j*in_dim + i] */
    const int32_t *bias;     /* [out_dim]; olcegi in_scale*w_scale, zero_point 0 */
    uint16_t       in_dim;
    uint16_t       out_dim;

    vad_quant_params_t in_q;   /* girisin nicemleme parametreleri */
    vad_quant_params_t w_q;    /* agirliklarin */
    vad_quant_params_t out_q;  /* cikisin */

    bool relu;                 /* true ise cikis out_zp'nin altina inemez */
} vad_dense_layer_t;

/* Tek katmanin ileri gecisi.
 *
 *   input  : in_dim  elemanli int8 dizi
 *   output : out_dim elemanli int8 dizi (cagiran ayirir; input ile
 *            ayni tampon OLMAMALIDIR)
 *
 * VAD_ERR_NULL  : layer/weights/bias/input/output NULL
 * VAD_ERR_PARAM : boyutlardan biri 0 veya olceklerden biri <= 0
 * Hata halinde output'a dokunulmaz. */
vad_status_t vad_dense_forward(const vad_dense_layer_t *layer,
                               const int8_t            *input,
                               int8_t                  *output);

#ifdef __cplusplus
}
#endif

#endif /* VAD_MODEL_H */
