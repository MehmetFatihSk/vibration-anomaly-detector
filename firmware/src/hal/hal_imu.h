/* hal_imu.h - Ivmeolcer kaynagi soyutlamasi.
 *
 * IKI KAYNAK, TEK ARAYUZ
 *   I2C      : gercek MPU6050 surucusu (Wokwi'de de calisir)
 *   PLAYBACK : flash'a gomulu GERCEK MAFAULDA kaydi
 *
 * NEDEN PLAYBACK: Wokwi'nin MPU6050 modeli gercekci titresim uretmez.
 * Anomali dedektorunu anlamli sekilde gostermek icin gercek kayit gerekir.
 *
 * I2C SURUCUSU OLU KOD DEGILDIR: kaynak PLAYBACK olsa bile hal_imu_init()
 * gercek sensorle konusur - WHO_AM_I okur, +/-16g kademesini ve 1 kHz
 * ornekleme hizini yapilandirir. Surucunun calistigi boylece kanitlanir.
 */
#ifndef HAL_IMU_H
#define HAL_IMU_H

#include "vad_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HAL_IMU_OK = 0,
    HAL_IMU_ERR_NOT_FOUND,  /* WHO_AM_I beklenen degeri dondurmedi */
    HAL_IMU_ERR_BUS         /* I2C aktarimi basarisiz */
} hal_imu_status_t;

/* I2C veri yolunu baslatir, MPU6050'yi dogrular ve yapilandirir. */
hal_imu_status_t hal_imu_init(void);

/* Bir ornek dondurur. Kaynak derleme zamaninda secilir
 * (VAD_IMU_SOURCE_PLAYBACK tanimliysa flash'tan, degilse I2C'den). */
bool hal_imu_read(vad_sample_t *out);

/* Aktif kaynak playback mi? Raporlama icin. */
bool hal_imu_is_playback(void);

/* Playback modunda kacinci ornekte oldugumuz (senaryo raporlamasi icin). */
uint32_t hal_imu_playback_index(void);

#ifdef __cplusplus
}
#endif
#endif /* HAL_IMU_H */
