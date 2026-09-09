/* main.cpp - Uygulama girisi: iki FreeRTOS gorevi ve aralarindaki kuyruk.
 *
 * Zincirin tek bir loop() icinde kosmasi, cikarim suresince sensorun
 * okunamamasina yol acar. Gorev ayrimi bunu ortadan kaldirir:
 *
 *   Task_Sensor  (oncelik 5, cekirdek 0)  1 kHz'de okur -> kuyruk
 *   Task_Inference (oncelik 2, cekirdek 1) kuyruktan alir -> model -> LED
 *
 * Cikarim ne kadar surerse sursun, yuksek oncelikli sensor gorevi onu
 * keser ve ornekleme temposu bozulmaz.
 *
 * STATIK TAHSIS: gorevler xTaskCreateStaticPinnedToCore, kuyruk
 * xQueueCreateStatic ile kurulur. Yigin ve kuyruk tamponlari asagida
 * derleme zamaninda ayrilir; FreeRTOS'un heap'i hic kullanilmaz.
 */
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include "vad_types.h"
#include "model_data.h"

#include "hal_imu.h"
#include "hal_led.h"
#include "task_config.h"
#include "task_stats.h"

void task_sensor(void *arg);
void task_inference(void *arg);

/* --- gorevler arasi paylasilanlar --- */
vad_stats_t   g_stats       = {};
QueueHandle_t g_sample_queue = nullptr;
TaskHandle_t  g_sensor_task  = nullptr;
TaskHandle_t  g_infer_task   = nullptr;

/* --- statik FreeRTOS nesneleri --- */
static StaticQueue_t s_queue_ctrl;
static uint8_t       s_queue_storage[SAMPLE_QUEUE_DEPTH * sizeof(vad_sample_t)];

static StaticTask_t  s_sensor_tcb;
static StackType_t   s_sensor_stack[TASK_SENSOR_STACK_BYTES];
static StaticTask_t  s_infer_tcb;
static StackType_t   s_infer_stack[TASK_INFER_STACK_BYTES];

void setup(void)
{
    Serial.begin(115200);
    delay(300);

    Serial.println();
    Serial.println("=== Titresim Anomali Dedektoru (FreeRTOS) ===");
    Serial.printf("model  : 8-8-4-8-8 INT8, 220 parametre, %u bayt, esik %.4f\n",
                  304u, (double)VAD_MODEL_THRESHOLD);

    hal_led_init();

    const hal_imu_status_t st = hal_imu_init();
    Serial.printf("MPU6050: %s\n",
                  st == HAL_IMU_OK            ? "bulundu, +/-16g @1kHz yapilandirildi"
                : st == HAL_IMU_ERR_NOT_FOUND ? "WHO_AM_I uyusmadi"
                                              : "I2C hatasi");
    Serial.printf("kaynak : %s\n",
                  hal_imu_is_playback() ? "flash playback (gercek MAFAULDA kaydi)"
                                        : "canli I2C");

    vad_stats_reset_window(&g_stats);

    g_sample_queue = xQueueCreateStatic(SAMPLE_QUEUE_DEPTH,
                                        sizeof(vad_sample_t),
                                        s_queue_storage,
                                        &s_queue_ctrl);
    if (g_sample_queue == nullptr) {
        Serial.println("HATA: kuyruk olusturulamadi");
        return;
    }

    g_infer_task = xTaskCreateStaticPinnedToCore(
        task_inference, "infer", TASK_INFER_STACK_BYTES, nullptr,
        TASK_INFER_PRIORITY, s_infer_stack, &s_infer_tcb, TASK_INFER_CORE);

    g_sensor_task = xTaskCreateStaticPinnedToCore(
        task_sensor, "sensor", TASK_SENSOR_STACK_BYTES, nullptr,
        TASK_SENSOR_PRIORITY, s_sensor_stack, &s_sensor_tcb, TASK_SENSOR_CORE);

    if (g_infer_task == nullptr || g_sensor_task == nullptr) {
        Serial.println("HATA: gorev olusturulamadi");
        return;
    }

    Serial.printf("gorevler: sensor(onc %d, cekirdek %d) | "
                  "cikarim(onc %d, cekirdek %d) | kuyruk %d ornek\n",
                  TASK_SENSOR_PRIORITY, TASK_SENSOR_CORE,
                  TASK_INFER_PRIORITY, TASK_INFER_CORE, SAMPLE_QUEUE_DEPTH);
    Serial.println("--------------------------------------------------");
}

void loop(void)
{
    /* Is gorevlerde. Arduino'nun loop gorevi burada uyur. */
    vTaskDelay(portMAX_DELAY);
}
