/* task_stats.h - Gorevler arasi paylasilan olcum sayaclari.
 *
 * TASMA: jitter toplami her ornekte ~1000 artiyordu; 32-bit'te
 *   4 295 000 000 / 1 000 000 = ~4295 saniye = ~72 dakika
 * sonra tasip ortalamayi bozuyordu. Kestirimci bakim cihazi gunlerce
 * calisir, yani bu gercek bir kusurdu. Iki katmanli cozum:
 *   1) toplam 64-bit
 *   2) her saglik raporundan sonra jitter penceresi sifirlanir
 * Ikincisi ayrica DAHA ANLAMLI bir olcut veriyor: "son N pencerenin
 * jitter'i", cihazin acilisindan beri gecen omur ortalamasi degil.
 *
 * KILIT YOK: bu degerler yalnizca RAPORLAMA icindir, karar akisinda
 * kullanilmaz. Kotu durumda bir raporda bir tur eski deger gorunur;
 * bunun maliyeti yoktur. Karar mantiginda boyle bir gevsekligi kabul
 * etmezdik.
 */
#ifndef TASK_STATS_H
#define TASK_STATS_H

#include <stdint.h>

typedef struct {
    volatile uint64_t samples;        /* toplam okunan ornek (omur boyu) */
    volatile uint32_t dropped;        /* kuyruk dolu oldugu icin atilan */

    /* Jitter penceresi - her raporda sifirlanir. */
    volatile uint32_t jitter_min_us;
    volatile uint32_t jitter_max_us;
    volatile uint64_t jitter_sum_us;
    volatile uint32_t jitter_n;
    volatile uint32_t last_sample_us; /* bir onceki ornegin zaman damgasi */

    volatile uint32_t queue_peak;     /* kuyrukta gorulen en yuksek doluluk */
} vad_stats_t;

extern vad_stats_t g_stats;

/* Jitter penceresini sifirlar (rapor sonrasi cagrilir). */
static inline void vad_stats_reset_window(vad_stats_t *s)
{
    s->jitter_min_us = UINT32_MAX;
    s->jitter_max_us = 0u;
    s->jitter_sum_us = 0u;
    s->jitter_n      = 0u;
}

#endif /* TASK_STATS_H */
