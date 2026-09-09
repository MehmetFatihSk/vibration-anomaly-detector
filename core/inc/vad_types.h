/* vad_types.h - Projenin tamaminda paylasilan temel tipler.
 *
 * KURAL: core/ altindaki hicbir dosya donanima veya isletim sistemine
 * bagimli olamaz. Burada yalnizca standart C basliklari kullanilir.
 */
#ifndef VAD_TYPES_H
#define VAD_TYPES_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Tek bir ivmeolcer ornegi: 3 eksen, ham 16-bit isaretli deger.
 * MPU6050'nin cikis formatiyla birebir ayni; boylece surucu katmani ile
 * sinyal isleme katmani arasinda donusum gerekmez. */
typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} vad_sample_t;

/* Tum core/ fonksiyonlarinin ortak donus tipi.
 * Hicbir fonksiyon hata durumunda assert atmaz veya programi sonlandirmaz;
 * cagiran taraf karar verir. */
typedef enum {
    VAD_OK = 0,
    VAD_ERR_NULL,      /* zorunlu bir pointer NULL geldi */
    VAD_ERR_PARAM,     /* gecersiz argüman (kapasite 0, index sinir disi, ...) */
    VAD_ERR_UNDERFLOW  /* istenen kadar veri henuz birikmemis */
} vad_status_t;

#ifdef __cplusplus
}
#endif

#endif /* VAD_TYPES_H */
