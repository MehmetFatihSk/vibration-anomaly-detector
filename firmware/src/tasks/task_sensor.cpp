/* task_sensor.cpp - YUKSEK oncelikli ornekleme gorevi.
 *
 * Bu dosya artik yalnizca ISLETIM SISTEMI KABUGU: zamanlama, sensor
 * okumasi ve FreeRTOS kuyrugunun task_logic arayuzune baglanmasi.
 * Karar mantiginin tamami task_logic.c icindedir ve host'ta
 * test/test_task_logic.c ile birim testine tabidir.
 *
 * ZAMANLAMA: vTaskDelayUntil kullanilir, vTaskDelay DEGIL.
 *   vTaskDelay(1)      -> "isini bitirdikten SONRA 1 ms bekle" => is
 *                         suresi periyoda eklenir, kayma birikir
 *   vTaskDelayUntil(1) -> "bir onceki uyanistan 1 ms sonra uyan" =>
 *                         is suresi ne olursa olsun periyot sabit kalir
 */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "hal_imu.h"
#include "task_config.h"
#include "task_logic.h"
#include "task_stats.h"

extern QueueHandle_t g_sample_queue;

/* FreeRTOS kuyrugunu task_logic'in soyut arayuzune baglar. */
static bool rtos_queue_send(void *ctx, const vad_sample_t *s)
{
    /* Bekleme suresi SIFIR: yuksek oncelikli gorev asla bloke olmamali. */
    return xQueueSend((QueueHandle_t)ctx, s, 0) == pdTRUE;
}

static uint16_t rtos_queue_count(void *ctx)
{
    return (uint16_t)uxQueueMessagesWaiting((QueueHandle_t)ctx);
}

void task_sensor(void *arg)
{
    (void)arg;

    const vad_queue_if_t qif = {
        rtos_queue_send, rtos_queue_count, (void *)g_sample_queue
    };

    TickType_t last_wake = xTaskGetTickCount();
    bool       first     = true;

    for (;;) {
        vTaskDelayUntil(&last_wake, (TickType_t)SAMPLE_PERIOD_TICKS);

        vad_sample_t s;
        if (!hal_imu_read(&s)) {
            continue;
        }

        (void)vad_sensor_on_sample(&qif, &g_stats, &s, micros(), first);
        first = false;
    }
}
