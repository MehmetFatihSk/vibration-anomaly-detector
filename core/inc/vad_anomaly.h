/* vad_anomaly.h - Yeniden uretim hatasindan alarm karari.
 *
 * Autoencoder yalnizca saglikli titresimle egitilir ve girdiyi yeniden
 * uretmeyi ogrenir. Arizali sinyalde yeniden uretim basarisiz olur ve
 * hata buyur; anomali bu hatanin esigi asmasi olarak tanimlanir.
 *
 * HATA OLCUSU: ortalama kare hata (MSE), GERCEK (dequantize edilmis)
 * alanda hesaplanir. Nicemlenmis alanda hesaplamak, giris ve cikisin
 * farkli scale'leri olabilir.
 *
 * KARAR KURALI: iki savunma katmani vardir.
 *
 *   1) CIFT ESIK (Schmitt tetigi): alarm threshold_on'un UZERINDE baslar,
 *      ama threshold_off'un ALTINA inene kadar bitmez. Aradaki bant olu
 *      bolgedir; durum korunur. Tek esik kullanilsaydi hata esigin
 *      etrafinda gezindiginde alarm surekli acilip kapanirdi.
 *
 *   2) KAYAN PENCEREDE K/N: son window_n pencerenin en az trigger_k'si
 *      esigi asarsa alarm verilir. Tek bir sivri pencere yetmez.
 *
 *      trigger_k == window_n ozel hali, "ust uste N pencere" kuralidir.
 *      K < N secildiginde kural ariza sinyalindeki kisa bosluklara
 *      dayanikli olur. Olculen fark (devreye alma kalibrasyonu ile,
 *      7 katlamali CV): 3/5 kurali, ust uste 3 kuraliyla ayni yanlis
 *      alarm ve ayni gecikmede eksen kacikligi tespitini %65.3'ten
 *      %67.3'e cikarir.
 *
 * BELLEK: durum cagiranin verdigi struct icinde tutulur; modul bellek
 *         ayirmaz. Iki gorev ayni dedektoru paylasmaz.
 */
#ifndef VAD_ANOMALY_H
#define VAD_ANOMALY_H

#ifdef __cplusplus
extern "C" {
#endif

#include "vad_quant.h"
#include "vad_types.h"

/* Kayan pencere en fazla bu kadar uzun olabilir (gecmis bir bit maskesinde
 * tutulur). */
#define VAD_ANOMALY_MAX_WINDOW 32u

typedef struct {
    float    threshold_on;    /* bunun USTUNDE asim sayilir */
    float    threshold_off;   /* bunun ALTINDA temiz sayilir; <= on */
    uint8_t  window_n;        /* kayan pencere uzunlugu, 1..32 */
    uint8_t  trigger_k;       /* alarm icin gereken asim sayisi, 1..window_n */
    uint16_t consecutive_off; /* alarmin KAPANMASI icin ardisik temiz, >= 1 */
} vad_anomaly_config_t;

typedef struct {
    vad_anomaly_config_t cfg;
    uint32_t             history;   /* son window_n pencerenin asim bitleri */
    uint16_t             off_count;
    bool                 alarm;
} vad_anomaly_detector_t;

/* MSE( dequantize(input), dequantize(recon) ).
 * n == 0, NULL pointer veya scale <= 0 -> hata; *out_error'a dokunulmaz. */
vad_status_t vad_anomaly_error(const int8_t      *input,
                               vad_quant_params_t in_q,
                               const int8_t      *recon,
                               vad_quant_params_t recon_q,
                               uint16_t           n,
                               float             *out_error);

/* Dedektoru kurar. Alarm kapali baslar.
 * threshold_off > threshold_on, window_n araligin disinda, trigger_k 0
 * veya window_n'den buyuk, ya da consecutive_off 0 ise VAD_ERR_PARAM. */
vad_status_t vad_anomaly_init(vad_anomaly_detector_t     *d,
                              const vad_anomaly_config_t *cfg);

/* Bir pencerenin hatasini isler ve guncel alarm durumunu dondurur.
 * alarm_out NULL olabilir (durum vad_anomaly_is_alarm ile de okunur). */
vad_status_t vad_anomaly_update(vad_anomaly_detector_t *d,
                                float                   error,
                                bool                   *alarm_out);

bool vad_anomaly_is_alarm(const vad_anomaly_detector_t *d);

/* Alarmi ve gecmisi sifirlar; esikler korunur. */
void vad_anomaly_reset(vad_anomaly_detector_t *d);

#ifdef __cplusplus
}
#endif

#endif /* VAD_ANOMALY_H */
