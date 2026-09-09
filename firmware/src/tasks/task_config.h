/* task_config.h - FreeRTOS gorev yapilandirmasi.
 *
 * TASARIM ILKESI: yuksek oncelikli gorev mumkun oldugunca KISA is yapar.
 * Task_Sensor yalnizca okur ve kuyruga koyar (~mikrosaniyeler); ring
 * buffer, oznitelik cikarimi ve model, dusuk oncelikli Task_Inference'ta.
 *
 * KUYRUKTA NE TASINIR: tek ornek (6 bayt), tam pencere (1536 bayt) degil.
 *   64 x 6   =   384 bayt
 *    2 x 1536 =  3072 bayt   <- 8 kat pahali, ayrica sensor gorevini
 *                               agirlastirirdi
 *
 * YIGIN BOYUTLARI: burada TAHMIN degil OLCUM vardir. Once bol verilip
 * uxTaskGetStackHighWaterMark ile gercek tepe kullanim olculmus, sonra
 * makul pay birakilarak daraltilmistir. Guncel olculer docs/MEMORY_BUDGET.md
 * icinde raporlanir.
 *
 * CEKIRDEK SABITLEME: ESP32 cift cekirdeklidir. Gorevler ayri cekirdeklere
 * sabitlenince birbirlerini kesmelerine gerek kalmaz - gercekten paralel
 * kosarlar.
 */
#ifndef TASK_CONFIG_H
#define TASK_CONFIG_H

/* Oncelikler: buyuk sayi = yuksek oncelik. */
#define TASK_SENSOR_PRIORITY    5
#define TASK_INFER_PRIORITY     2

/* Yigin boyutlari BAYT cinsindendir (ESP-IDF kurali; StackType_t = uint8_t).
 * Baslangic degerleri comert; olcum sonrasi daraltilacak. */
#define TASK_SENSOR_STACK_BYTES 2560
#define TASK_INFER_STACK_BYTES  4608

/* Cekirdek sabitleme (ESP32'de 0 ve 1). */
#define TASK_SENSOR_CORE        0
#define TASK_INFER_CORE         1

/* Kuyruk: 64 ornek = 64 ms'lik tampon. Cikarim bir sure gecikse bile
 * ornek kaybi olmaz; dolarsa bu OLCULEBILIR bir saglik gostergesidir. */
#define SAMPLE_QUEUE_DEPTH      64

/* Ornekleme periyodu (FreeRTOS tick'i ESP32'de 1000 Hz -> 1 tick = 1 ms). */
#define SAMPLE_PERIOD_TICKS     1

/* Pencere ve adim - core/ tarafiyla ayni olmak zorunda. */
#define VAD_WINDOW_LEN          256u
#define VAD_HOP                 128u

/* Kac pencerede bir saglik raporu (jitter, yigin, kuyruk) basilsin. */
#define REPORT_EVERY_WINDOWS    10u

#endif /* TASK_CONFIG_H */
