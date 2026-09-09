/* vad_anomaly.h - Yeniden uretim hatasindan alarm karari.
 *
 * Autoencoder yalnizca saglikli titresimle egitilir ve girdiyi yeniden
 * uretmeyi ogrenir. Arizali sinyalde yeniden uretim basarisiz olur ve
 * hata buyur; anomali bu hatanin esigi asmasi olarak tanimlanir.
 *
 * HATA OLCUSU: ortalama kare hata (MSE), GERCEK (dequantize edilmis)
 * alanda hesaplanir. Nicemlenmis alanda hesaplamak, giris ve cikisin
 * farkli scale'leri olabilecegi icin yanlis olurdu.
 *
 * NEDEN HISTEREZIS: Tek bir esikle karsilastirmak, hata esigin
 * etrafinda gezindiginde alarmi saniyede defalarca actirip kapatir
 * ("chattering"). Iki ayri savunma katmani var:
 *
 *   1) CIFT ESIK (Schmitt tetigi): alarm threshold_on'un UZERINDE baslar,
 *      ama threshold_off'un ALTINA inene kadar bitmez. Aradaki bant
 *      olu bolgedir; durum korunur.
 *
 *   2) ARDISIK PENCERE SAYIMI: tek bir sivri pencere alarmi tetiklemez;
 *      kosul ust uste consecutive_on kez saglanmalidir. Olu bantta
 *      sayaclar sifirlanir, boylece "gurultu -> band -> gurultu"
 *      dizisi birikip yanlis alarm uretemez.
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

typedef struct {
    float    threshold_on;    /* bunun USTUNDE alarm kosulu saglanir */
    float    threshold_off;   /* bunun ALTINDA temiz kosulu saglanir; <= on */
    uint16_t consecutive_on;  /* alarmin ACILMASI icin ardisik pencere, >= 1 */
    uint16_t consecutive_off; /* alarmin KAPANMASI icin ardisik pencere, >= 1 */
} vad_anomaly_config_t;

typedef struct {
    vad_anomaly_config_t cfg;
    bool                 alarm;
    uint16_t             on_count;
    uint16_t             off_count;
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
 * threshold_off > threshold_on veya sayaclardan biri 0 ise VAD_ERR_PARAM. */
vad_status_t vad_anomaly_init(vad_anomaly_detector_t     *d,
                              const vad_anomaly_config_t *cfg);

/* Bir pencerenin hatasini isler ve guncel alarm durumunu dondurur.
 * alarm_out NULL olabilir (durum vad_anomaly_is_alarm ile de okunur). */
vad_status_t vad_anomaly_update(vad_anomaly_detector_t *d,
                                float                   error,
                                bool                   *alarm_out);

bool vad_anomaly_is_alarm(const vad_anomaly_detector_t *d);

/* Alarmi ve sayaclari sifirlar; esikler korunur. */
void vad_anomaly_reset(vad_anomaly_detector_t *d);

#ifdef __cplusplus
}
#endif

#endif /* VAD_ANOMALY_H */
