/* vad_commission.h - Makineye ozel esik ogrenme (devreye alma).
 *
 * Tum makineler icin tek bir gomulu esik kullanildiginda yanlis alarm
 * orani yukselir: yeniden uretim hatasi makinenin devrine bagli olarak
 * degisir (olculen korelasyon +0.48).
 *
 * Esik, kurulumdan sonra makine saglikli varsayilan bir sure izlenerek
 * belirlenir:
 *
 *     esik = (devreye alma suresince gorulen tepe hata) x margin
 *
 * GUVENLIK SINIRI
 *   Devreye alma arizali bir makinede yapilirsa esik ariza seviyesine
 *   kalibre olur ve ariza tespit edilemez. Bunu onlemek icin fabrika
 *   esigi ust sinir olarak verilir; hesaplanan esik bu siniri asarsa
 *   devreye alma reddedilir ve cagirana bildirilir.
 *
 * BELLEK: durum cagiranin verdigi struct icinde tutulur, bellek
 *         ayrilmaz.
 */
#ifndef VAD_COMMISSION_H
#define VAD_COMMISSION_H

#include "vad_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    VAD_COMMISSION_COLLECTING = 0, /* ogrenme suruyor */
    VAD_COMMISSION_DONE,           /* esik hazir */
    VAD_COMMISSION_REJECTED        /* makine saglikli gorunmuyor */
} vad_commission_state_t;

typedef struct {
    uint16_t window_count; /* kac pencere boyunca ogrenilecek, >= 1 */
    float    margin;       /* tepe hatasinin kaci esik olacak, >= 1.0 */
    float    ceiling;      /* fabrika ust siniri; asilirsa reddedilir, > 0 */
} vad_commission_config_t;

typedef struct {
    vad_commission_config_t cfg;
    uint16_t                collected;
    float                   peak_error;
    float                   threshold;
    vad_commission_state_t  state;
} vad_commission_t;

/* Gecersiz yapilandirmada VAD_ERR_PARAM doner ve c'ye dokunulmaz. */
vad_status_t vad_commission_init(vad_commission_t              *c,
                                 const vad_commission_config_t *cfg);

/* Bir pencerenin hatasini ogrenmeye katar. Ogrenme bittikten sonraki
 * cagrilar durumu degistirmez. Sonlu olmayan hata reddedilmeye yol acar. */
vad_status_t vad_commission_update(vad_commission_t *c, float error);

vad_commission_state_t vad_commission_state(const vad_commission_t *c);

/* Ogrenme tamamlandiysa ogrenilen esik, diger durumlarda fallback
 * dondurulur. */
float vad_commission_threshold(const vad_commission_t *c, float fallback);

#ifdef __cplusplus
}
#endif
#endif /* VAD_COMMISSION_H */
