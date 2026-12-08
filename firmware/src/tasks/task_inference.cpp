/* task_inference.cpp - DUSUK oncelikli isleme gorevi.
 *
 * Kuyruktan ornekleri alir, ring buffer'a yazar ve her VAD_HOP ornekte
 * tum zinciri kosar. Gorev uzun surse bile Task_Sensor daha yuksek
 * oncelikli oldugu icin onu keser ve ornekleme temposu korunur.
 *
 * Tum tamponlar statiktir; bu gorev icinde dinamik tahsis yoktur.
 */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "vad_anomaly.h"
#include "vad_commission.h"
#include "vad_pipeline.h"
#include "vad_ring_buffer.h"

#include "model_data.h"

#include "hal_led.h"
#include "task_config.h"
#include "task_logic.h"
#include "task_stats.h"

extern QueueHandle_t g_sample_queue;
extern TaskHandle_t  g_sensor_task;
extern TaskHandle_t  g_infer_task;

static vad_sample_t           rb_storage[VAD_WINDOW_LEN];
static vad_sample_t           win[VAD_WINDOW_LEN];
static float                  feats[VAD_FEATURE_COUNT];
static float                  xn[VAD_MODEL_INPUT_DIM];
static int8_t                 qin[VAD_MODEL_INPUT_DIM];
static int8_t                 buf_a[VAD_MODEL_MAX_DIM];
static int8_t                 buf_b[VAD_MODEL_MAX_DIM];
static vad_ring_buffer_t      rb;
static vad_anomaly_detector_t det;
static vad_commission_t       comm;

/* Cikarim hatti core/vad_pipeline.c icindedir; host simulatoru da ayni
 * fonksiyonu cagirir. */
static const vad_scratch_t SCRATCH = { feats, xn, qin, buf_a, buf_b };

static void report(uint32_t window_index)
{
    const uint32_t n   = g_stats.jitter_n;
    const uint32_t avg = (n > 0u) ? (uint32_t)(g_stats.jitter_sum_us / n) : 0u;
    const uint32_t mn  = (n > 0u) ? g_stats.jitter_min_us : 0u;

    Serial.printf("  [saglik] jitter min/ort/maks %lu/%lu/%lu us | "
                  "kuyruk tepe %lu/%d | dusen %lu\n",
                  (unsigned long)mn, (unsigned long)avg,
                  (unsigned long)g_stats.jitter_max_us,
                  (unsigned long)g_stats.queue_peak, SAMPLE_QUEUE_DEPTH,
                  (unsigned long)g_stats.dropped);

    /* uxTaskGetStackHighWaterMark: gorevin OMRU BOYUNCA kullanilmadan kalan
     * en dusuk yigin miktari. Kucuk bir sayi = tasmaya yakin. */
    Serial.printf("  [yigin] sensor %u/%d B kaldi | cikarim %u/%d B kaldi | "
                  "pencere %lu\n",
                  (unsigned)uxTaskGetStackHighWaterMark(g_sensor_task),
                  TASK_SENSOR_STACK_BYTES,
                  (unsigned)uxTaskGetStackHighWaterMark(g_infer_task),
                  TASK_INFER_STACK_BYTES,
                  (unsigned long)window_index);

    /* Pencereyi sifirla: hem tasmayi imkansiz kilar hem de bir sonraki
     * rapor "son 10 pencerenin jitter'i"ni gosterir. */
    vad_stats_reset_window(&g_stats);
}

void task_inference(void *arg)
{
    (void)arg;

    (void)vad_rb_init(&rb, rb_storage, (uint16_t)VAD_WINDOW_LEN);

    const vad_anomaly_config_t cfg = {
        VAD_MODEL_THRESHOLD, VAD_MODEL_THRESHOLD * 0.6f,
        ALARM_WINDOW_N, ALARM_TRIGGER_K, ALARM_CLEAR_N
    };
    (void)vad_anomaly_init(&det, &cfg);

    const vad_commission_config_t ccfg = {
        COMMISSION_WINDOWS, COMMISSION_MARGIN,
        VAD_MODEL_THRESHOLD * COMMISSION_CEILING_X
    };
    bool commissioning = (vad_commission_init(&comm, &ccfg) == VAD_OK);
    if (commissioning) {
        Serial.printf("devreye alma: %u pencere boyunca makine saglikli "
                      "varsayilarak esik ogreniliyor\n", COMMISSION_WINDOWS);
    }

    /* Pencere temposu task_logic'te; host'ta test edilmis mantigin
     * aynisini kullaniyoruz. */
    vad_cadence_t cadence;
    vad_cadence_reset(&cadence);
    bool last_alarm = false;

    for (;;) {
        vad_sample_t s;
        if (xQueueReceive(g_sample_queue, &s, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        (void)vad_rb_push(&rb, s);

        if (!vad_cadence_on_sample(&cadence, vad_rb_is_full(&rb), VAD_HOP)) {
            continue;
        }

        if (vad_rb_copy_window(&rb, win, (uint16_t)VAD_WINDOW_LEN) != VAD_OK) {
            continue;
        }

        const uint32_t t0 = micros();
        float err = 0.0f;
        const vad_status_t st = vad_ensemble_run(&vad_model_ensemble, &SCRATCH,
                                                 win, (uint16_t)VAD_WINDOW_LEN,
                                                 &err);
        const uint32_t dt = micros() - t0;
        if (st != VAD_OK) { continue; }

        /* Devreye alma suresince izleme yapilmaz; yalnizca esik ogrenilir. */
        if (commissioning) {
            (void)vad_commission_update(&comm, err);
            if (vad_commission_state(&comm) != VAD_COMMISSION_COLLECTING) {
                commissioning = false;
                const bool ok =
                    (vad_commission_state(&comm) == VAD_COMMISSION_DONE);
                const float thr =
                    vad_commission_threshold(&comm, VAD_MODEL_THRESHOLD);
                const vad_anomaly_config_t tuned = {
                    thr, thr * 0.6f,
                    ALARM_WINDOW_N, ALARM_TRIGGER_K, ALARM_CLEAR_N
                };
                (void)vad_anomaly_init(&det, &tuned);

                Serial.printf("devreye alma: %s | esik %.4f\n",
                              ok ? "tamam, esik makineye gore ogrenildi"
                                 : "REDDEDILDI (makine saglikli gorunmuyor), "
                                   "fabrika esigi kullaniliyor",
                              (double)thr);
            }
            continue;
        }

        bool alarm = false;
        (void)vad_anomaly_update(&det, err, &alarm);
        hal_led_set(alarm);

        Serial.printf("pencere %3lu | hata %7.4f | cikarim %4lu us | %s\n",
                      (unsigned long)cadence.window_index, (double)err,
                      (unsigned long)dt, alarm ? "ALARM" : "-");

        if (alarm != last_alarm) {
            Serial.println(alarm ? ">>> ALARM ACILDI  (LED yaniyor)"
                                 : "<<< alarm kapandi (LED sondu)");
            last_alarm = alarm;
        }
        if ((cadence.window_index % REPORT_EVERY_WINDOWS) == 0u) {
            report(cadence.window_index);
        }
    }
}
