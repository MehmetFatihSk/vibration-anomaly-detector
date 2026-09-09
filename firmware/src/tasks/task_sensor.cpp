/* task_sensor.cpp - YUKSEK oncelikli ornekleme gorevi.
 *
 * Tek isi: 1 kHz'de sensoru okuyup kuyruga koymak. Baska hicbir sey
 * yapmaz - RTOS'ta yuksek oncelikli gorevin uzun is yapmasi, dusuk
 * oncelikli gorevi ac birakir.
 *
 * ZAMANLAMA: vTaskDelayUntil kullanilir, vTaskDelay DEGIL. Fark kritik:
 *   vTaskDelay(1)      -> "isini bitirdikten SONRA 1 ms bekle" => is
 *                         suresi periyoda eklenir, kayma birikir
 *   vTaskDelayUntil(1) -> "bir onceki uyanistan 1 ms sonra uyan" => is
 *                         suresi ne olursa olsun periyot sabit kalir
 */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "hal_imu.h"
#include "task_config.h"
#include "task_stats.h"

extern QueueHandle_t g_sample_queue;

void task_sensor(void *arg)
{
    (void)arg;

    TickType_t   last_wake = xTaskGetTickCount();
    uint32_t     last_us   = micros();
    bool         first     = true;

    for (;;) {
        vTaskDelayUntil(&last_wake, (TickType_t)SAMPLE_PERIOD_TICKS);

        const uint32_t now_us = micros();
        if (!first) {
            const uint32_t d = now_us - last_us;
            if (d < g_stats.jitter_min_us) { g_stats.jitter_min_us = d; }
            if (d > g_stats.jitter_max_us) { g_stats.jitter_max_us = d; }
            g_stats.jitter_sum_us += d;
            g_stats.jitter_n++;
        }
        first   = false;
        last_us = now_us;

        vad_sample_t s;
        if (!hal_imu_read(&s)) {
            continue;
        }
        g_stats.samples++;

        /* Beklemeden gonder: yuksek oncelikli gorev ASLA bloke olmamali.
         * Kuyruk doluysa ornek dusurulur ve sayilir - sessizce kaybolmaz. */
        if (xQueueSend(g_sample_queue, &s, 0) != pdTRUE) {
            g_stats.dropped++;
        } else {
            const uint32_t used = (uint32_t)uxQueueMessagesWaiting(g_sample_queue);
            if (used > g_stats.queue_peak) { g_stats.queue_peak = used; }
        }
    }
}
