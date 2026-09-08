/* vad_ring_buffer.c - Sabit kapasiteli halka tampon implementasyonu.
 *
 * Ic yerlesim: storage[] fiziksel bir dizidir, mantiksal sira ondan
 * bagimsizdir. head bir sonraki YAZMA indeksini gosterir; en eski elemanin
 * indeksi (head + capacity - count) % capacity ile bulunur.
 *
 * Ornek (capacity=4, 6 ornek yazildi, head=2, count=4):
 *
 *   fiziksel:  storage[0]=4  storage[1]=5  storage[2]=2  storage[3]=3
 *                                            ^en eski
 *   mantiksal: 2, 3, 4, 5   (eskiden yeniye)
 */
#include "vad_ring_buffer.h"

/* Halka sarmasi icin yardimci. Bolme (%) yerine kosul kullanilir:
 * ESP32'de tamsayi bolme cok daha pahalidir ve toplam daima
 * 2*capacity'nin altinda kaldigi icin tek kosul yeterlidir. */
static uint16_t wrap(uint16_t value, uint16_t capacity)
{
    return (value >= capacity) ? (uint16_t)(value - capacity) : value;
}

vad_status_t vad_rb_init(vad_ring_buffer_t *rb, vad_sample_t *storage, uint16_t capacity)
{
    if ((rb == NULL) || (storage == NULL)) {
        return VAD_ERR_NULL;
    }
    if (capacity == 0u) {
        return VAD_ERR_PARAM;
    }

    rb->storage  = storage;
    rb->capacity = capacity;
    rb->head     = 0u;
    rb->count    = 0u;
    return VAD_OK;
}

void vad_rb_reset(vad_ring_buffer_t *rb)
{
    if (rb == NULL) {
        return;
    }
    /* storage'a dokunulmaz: icerik mantiksal olarak silinir, fiziksel
     * temizlik gereksiz is yuku olurdu. */
    rb->head  = 0u;
    rb->count = 0u;
}

vad_status_t vad_rb_push(vad_ring_buffer_t *rb, vad_sample_t sample)
{
    if (rb == NULL) {
        return VAD_ERR_NULL;
    }
    if ((rb->storage == NULL) || (rb->capacity == 0u)) {
        return VAD_ERR_PARAM; /* init edilmemis tampon */
    }

    rb->storage[rb->head] = sample;
    rb->head = wrap((uint16_t)(rb->head + 1u), rb->capacity);

    /* Dolduktan sonra count sabit kalir: yeni ornek en eskinin yerine gecer. */
    if (rb->count < rb->capacity) {
        rb->count = (uint16_t)(rb->count + 1u);
    }
    return VAD_OK;
}

uint16_t vad_rb_count(const vad_ring_buffer_t *rb)
{
    return (rb == NULL) ? 0u : rb->count;
}

uint16_t vad_rb_capacity(const vad_ring_buffer_t *rb)
{
    return (rb == NULL) ? 0u : rb->capacity;
}

bool vad_rb_is_full(const vad_ring_buffer_t *rb)
{
    if ((rb == NULL) || (rb->capacity == 0u)) {
        return false;
    }
    return rb->count == rb->capacity;
}

/* En eski elemanin fiziksel indeksi. Cagrilmadan once capacity > 0 ve
 * count <= capacity oldugu garanti edilmis olmalidir. */
static uint16_t oldest_index(const vad_ring_buffer_t *rb)
{
    return wrap((uint16_t)(rb->head + rb->capacity - rb->count), rb->capacity);
}

vad_status_t vad_rb_peek(const vad_ring_buffer_t *rb, uint16_t index, vad_sample_t *out)
{
    if ((rb == NULL) || (out == NULL)) {
        return VAD_ERR_NULL;
    }
    if (index >= rb->count) {
        return VAD_ERR_PARAM; /* *out'a dokunulmaz */
    }

    const uint16_t pos = wrap((uint16_t)(oldest_index(rb) + index), rb->capacity);
    *out = rb->storage[pos];
    return VAD_OK;
}

vad_status_t vad_rb_copy_window(const vad_ring_buffer_t *rb, vad_sample_t *dst, uint16_t n)
{
    if ((rb == NULL) || (dst == NULL)) {
        return VAD_ERR_NULL;
    }
    if (n == 0u) {
        return VAD_ERR_PARAM;
    }
    if (n > rb->count) {
        return VAD_ERR_UNDERFLOW; /* dst'ye dokunulmaz */
    }

    /* En yeni n ornek, head'den geriye dogru n adim. */
    uint16_t pos = wrap((uint16_t)(rb->head + rb->capacity - n), rb->capacity);
    for (uint16_t i = 0u; i < n; i++) {
        dst[i] = rb->storage[pos];
        pos = wrap((uint16_t)(pos + 1u), rb->capacity);
    }
    return VAD_OK;
}
