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

/* --- KARAR KURALI ---
 *
 * Alarm, son ALARM_WINDOW_N pencerenin en az ALARM_TRIGGER_K'si esigi
 * astiginda verilir. K == N ozel hali "ust uste N pencere" kuralidir.
 *
 * 3/5 secildi: capraz dogrulamada "ust uste 3" ile ayni yanlis alarm ve
 * ayni gecikmeyi verirken eksen kacikligi tespitini %65.3'ten %67.3'e
 * cikariyor. Ariza sinyalindeki kisa bosluklar sayaci sifirlamiyor.
 *
 * 1 pencere = VAD_HOP ornek = 128 ms. */
#define ALARM_WINDOW_N          5u
#define ALARM_TRIGGER_K         3u
#define ALARM_CLEAR_N           3u

/* --- DEVREYE ALMA ---
 *
 * Cihaz acilista makineyi saglikli varsayarak izler ve esigi o makinenin
 * kendi hata dagilimindan turetir. Tek bir gomulu esik butun makineler
 * icin kullanildiginda yanlis alarm orani yukselir; hata ile donus hizi
 * arasindaki korelasyon +0.48 olarak olculmustur.
 *
 * Capraz dogrulamada olculen degisim: yanlis alarm %7.5'ten %2.0'a,
 * balanssizlik tespiti %85.6'dan %98.0'a.
 *
 * Pencere sayisi demo icin secilmistir (~1.7 saniye) ve oynatma
 * verisinin saglikli yarisina sigar. Saha kullaniminda dakikalar
 * mertebesinde olmalidir. */
#define COMMISSION_WINDOWS      12u
#define COMMISSION_MARGIN       1.5f

/* Ogrenilen esik fabrika esiginin bu katini asarsa devreye alma
 * reddedilir ve fabrika esigi kullanilir. */
#define COMMISSION_CEILING_X    2.0f

#endif /* TASK_CONFIG_H */
