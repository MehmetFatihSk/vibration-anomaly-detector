/* task_logic.c - Gorev mantiginin platformdan bagimsiz kismi. */
#include "task_logic.h"

bool vad_sensor_on_sample(const vad_queue_if_t *q,
                          vad_stats_t          *st,
                          const vad_sample_t   *sample,
                          uint32_t              now_us,
                          bool                  first)
{
    if ((q == NULL) || (st == NULL) || (sample == NULL)) {
        return false;
    }

    /* Jitter: ilk ornekte onceki damga yok, olculemez.
     * Isaretsiz cikarma micros() sarmasini dogru isler. */
    if (!first) {
        const uint32_t d = now_us - st->last_sample_us;
        if (d < st->jitter_min_us) { st->jitter_min_us = d; }
        if (d > st->jitter_max_us) { st->jitter_max_us = d; }
        st->jitter_sum_us += (uint64_t)d;
        st->jitter_n++;
    }
    st->last_sample_us = now_us;
    st->samples++;

    if ((q->send == NULL) || !q->send(q->ctx, sample)) {
        st->dropped++;      /* sessizce kaybolmaz: sayilir ve raporlanir */
        return false;
    }

    if (q->count != NULL) {
        const uint32_t used = q->count(q->ctx);
        if (used > st->queue_peak) { st->queue_peak = used; }
    }
    return true;
}

void vad_cadence_reset(vad_cadence_t *c)
{
    if (c == NULL) { return; }
    c->hop_counter  = 0u;
    c->window_index = 0u;
}

bool vad_cadence_on_sample(vad_cadence_t *c, bool buffer_full, uint32_t hop)
{
    if ((c == NULL) || (hop == 0u)) {
        return false;
    }
    /* Tampon dolmadan pencere uretilmez: eksik pencere yanlis oznitelik
     * verir. Sayac yine de ilerler ki dolduktan hemen sonra tempo
     * bozulmasin. */
    c->hop_counter++;
    if (!buffer_full || (c->hop_counter < hop)) {
        return false;
    }
    c->hop_counter = 0u;
    c->window_index++;
    return true;
}
