/* vad_ring_buffer.c - ASAMA 0: bilincli olarak BOS iskelet.
 *
 * Testler once yazilir ve KIRMIZI oldugu gorulur; implementasyon
 * Asama 1'de bu dosyaya gelecek. Buradaki govdeler yalnizca baglantinin
 * (link) kurulmasi ve test kosucusunun calisabilmesi icindir.
 */
#include "vad_ring_buffer.h"

vad_status_t vad_rb_init(vad_ring_buffer_t *rb, vad_sample_t *storage, uint16_t capacity)
{
    (void)rb; (void)storage; (void)capacity;
    return VAD_OK; /* TODO(Asama 1) */
}

void vad_rb_reset(vad_ring_buffer_t *rb)
{
    (void)rb; /* TODO(Asama 1) */
}

vad_status_t vad_rb_push(vad_ring_buffer_t *rb, vad_sample_t sample)
{
    (void)rb; (void)sample;
    return VAD_OK; /* TODO(Asama 1) */
}

uint16_t vad_rb_count(const vad_ring_buffer_t *rb)
{
    (void)rb;
    return 0u; /* TODO(Asama 1) */
}

uint16_t vad_rb_capacity(const vad_ring_buffer_t *rb)
{
    (void)rb;
    return 0u; /* TODO(Asama 1) */
}

bool vad_rb_is_full(const vad_ring_buffer_t *rb)
{
    (void)rb;
    return false; /* TODO(Asama 1) */
}

vad_status_t vad_rb_peek(const vad_ring_buffer_t *rb, uint16_t index, vad_sample_t *out)
{
    (void)rb; (void)index; (void)out;
    return VAD_OK; /* TODO(Asama 1) */
}

vad_status_t vad_rb_copy_window(const vad_ring_buffer_t *rb, vad_sample_t *dst, uint16_t n)
{
    (void)rb; (void)dst; (void)n;
    return VAD_OK; /* TODO(Asama 1) */
}
