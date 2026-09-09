/* vad_ring_buffer.h - Sabit kapasiteli, dinamik bellek kullanmayan halka tampon.
 *
 * Sensor kesintisiz ornek uretir; biz yalnizca en yeni N ornegi tutmak
 * isteriz. Tampon dolunca en eski ornegin uzerine yazar.
 *
 * BELLEK SOZLESMESI
 *   Bu modul bellek AYIRMAZ. Depolama dizisini cagiran taraf verir:
 *
 *       static vad_sample_t storage[VAD_WINDOW_LEN];
 *       vad_ring_buffer_t   rb;
 *       vad_rb_init(&rb, storage, VAD_WINDOW_LEN);
 *
 *   Boylece malloc yasagi bir "kural" degil, API'nin kendi yapisidir:
 *   modulun bellek ayiracak bir yolu yoktur.
 *
 * IS PARCACIGI GUVENLIGI
 *   Bu modul kilit icermez. FreeRTOS altinda tampona tek bir gorev
 *   (Task_Sensor) yazar; pencere aktarimi kuyruk uzerinden yapilir.
 */
#ifndef VAD_RING_BUFFER_H
#define VAD_RING_BUFFER_H

#ifdef __cplusplus
extern "C" {
#endif

#include "vad_types.h"

typedef struct {
    vad_sample_t *storage;  /* cagiran tarafin verdigi dizi (sahiplenilmez) */
    uint16_t      capacity; /* storage'in eleman sayisi */
    uint16_t      head;     /* bir sonraki yazma indeksi */
    uint16_t      count;    /* gecerli eleman sayisi, daima <= capacity */
} vad_ring_buffer_t;

/* Tamponu verilen depolama uzerine kurar ve bosaltir.
 * storage NULL ise VAD_ERR_NULL, capacity 0 ise VAD_ERR_PARAM doner. */
vad_status_t vad_rb_init(vad_ring_buffer_t *rb,
                         vad_sample_t     *storage,
                         uint16_t          capacity);

/* Icerigi mantiksal olarak siler (storage'a dokunmaz). */
void vad_rb_reset(vad_ring_buffer_t *rb);

/* Yeni ornek ekler. Tampon doluysa EN ESKI ornegin uzerine yazar ve yine
 * VAD_OK doner - bu bir hata degil, surekli akista beklenen davranistir.
 * (Alternatif olan "doluysa reddet", en YENI veriyi atardi; kestirimci
 * bakimda en yeni veri en degerlisidir.) */
vad_status_t vad_rb_push(vad_ring_buffer_t *rb, vad_sample_t sample);

uint16_t vad_rb_count(const vad_ring_buffer_t *rb);
uint16_t vad_rb_capacity(const vad_ring_buffer_t *rb);
bool     vad_rb_is_full(const vad_ring_buffer_t *rb);

/* Tek ornek okur. index 0 = EN ESKI ornek, index (count-1) = en yeni.
 * Bu sira, sinyal isleme icin dogal olan kronolojik siradir.
 * index >= count ise VAD_ERR_PARAM doner ve *out'a dokunulmaz. */
vad_status_t vad_rb_peek(const vad_ring_buffer_t *rb,
                         uint16_t                 index,
                         vad_sample_t            *out);

/* En yeni n ornegi dst'ye KRONOLOJIK sirada (eskiden yeniye) kopyalar.
 * Halka sarmasini duzlestirir; oznitelik cikarimi bu sayede kesintisiz
 * bir dizi uzerinde calisir ve modulo aritmetigi bilmek zorunda kalmaz.
 * n > count ise VAD_ERR_UNDERFLOW, n == 0 ise VAD_ERR_PARAM doner;
 * her iki durumda da dst'ye dokunulmaz. */
vad_status_t vad_rb_copy_window(const vad_ring_buffer_t *rb,
                                vad_sample_t            *dst,
                                uint16_t                 n);

#ifdef __cplusplus
}
#endif

#endif /* VAD_RING_BUFFER_H */
