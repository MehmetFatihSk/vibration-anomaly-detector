/* task_logic.h - Gorev mantiginin ISLETIM SISTEMINDEN BAGIMSIZ kismi.
 *
 * NEDEN AYRI: task_sensor.cpp icinde iki sey ic ice geciyordu -
 * FreeRTOS cagrilari (host'ta kosturulamaz) ve saf karar mantigi
 * (jitter takibi, dusen ornek sayimi, kuyruk zirvesi). Ikincisi
 * ayrilinca birim testine girebiliyor.
 *
 * Bu dosya Arduino.h, freertos/ basliklari veya baska bir platform basligi
 * ICERMEZ. Kuyruga erisim vad_queue_if_t arayuzu uzerinden yapilir;
 * gercek gorev FreeRTOS kuyrugunu, test ise sahte bir kuyrugu baglar.
 */
#ifndef TASK_LOGIC_H
#define TASK_LOGIC_H

#include "task_stats.h"
#include "vad_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Kuyruk soyutlamasi. send BEKLEMEDEN denemeli: yuksek oncelikli
 * gorevin bloke olmasi butun zamanlama garantisini bozar. */
typedef struct {
    bool     (*send)(void *ctx, const vad_sample_t *s);  /* false = kuyruk dolu */
    uint16_t (*count)(void *ctx);                        /* bekleyen oge sayisi */
    void      *ctx;
} vad_queue_if_t;

/* Bir ornekleme dongusu.
 *
 *   now_us   : bu ornegin zaman damgasi (mikrosaniye)
 *   first    : ilk cagri mi (jitter icin onceki damga yok)
 *
 * Yaptiklari: ornekler arasi sureyi jitter penceresine isler, ornegi
 * kuyruga koyar, dolu ise dusen sayacini artirir, kuyruk zirvesini
 * gunceller.
 *
 * Donus: ornek kuyruga girdiyse true. */
bool vad_sensor_on_sample(const vad_queue_if_t *q,
                          vad_stats_t          *st,
                          const vad_sample_t   *sample,
                          uint32_t              now_us,
                          bool                  first);

/* Pencere temposu: her HOP ornekte bir pencere tetiklenir.
 * Tampon dolmadan pencere uretilmez. Donus: pencere hazir mi. */
typedef struct {
    uint32_t hop_counter;
    uint32_t window_index;
} vad_cadence_t;

void vad_cadence_reset(vad_cadence_t *c);
bool vad_cadence_on_sample(vad_cadence_t *c, bool buffer_full, uint32_t hop);

#ifdef __cplusplus
}
#endif
#endif /* TASK_LOGIC_H */
