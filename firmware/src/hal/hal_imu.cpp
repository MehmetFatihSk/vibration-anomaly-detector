/* hal_imu.cpp - MPU6050 I2C surucusu + flash playback kaynagi. */
#include "hal_imu.h"

#include <Arduino.h>
#include <Wire.h>

#ifdef VAD_IMU_SOURCE_PLAYBACK
#include "playback_data.h"
#endif

/* --- MPU6050 register haritasi --- */
#define MPU_ADDR        0x68
#define REG_SMPLRT_DIV  0x19
#define REG_CONFIG      0x1A
#define REG_ACCEL_CFG   0x1C
#define REG_ACCEL_XOUT  0x3B
#define REG_PWR_MGMT_1  0x6B
#define REG_WHO_AM_I    0x75

#define WHO_AM_I_VALUE  0x68
#define ACCEL_FS_16G    0x18  /* AFS_SEL=3 -> +/-16g, 2048 LSB/g */

static bool     s_sensor_ready = false;
static uint32_t s_pb_index     = 0u;

static bool write_reg(uint8_t reg, uint8_t value)
{
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

static bool read_regs(uint8_t reg, uint8_t *dst, size_t n)
{
    Wire.beginTransmission(MPU_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    /* Her iki argumani da acikca uint8_t'ye cevir: aksi halde
     * requestFrom asiri yuklemeleri arasinda belirsizlik olusuyor. */
    if (Wire.requestFrom((uint8_t)MPU_ADDR, (uint8_t)n) != (int)n) {
        return false;
    }
    for (size_t i = 0u; i < n; i++) {
        dst[i] = (uint8_t)Wire.read();
    }
    return true;
}

hal_imu_status_t hal_imu_init(void)
{
    Wire.begin();
    Wire.setClock(400000);   /* MPU6050 fast-mode I2C */

    uint8_t who = 0u;
    if (!read_regs(REG_WHO_AM_I, &who, 1u)) {
        return HAL_IMU_ERR_BUS;
    }
    if (who != WHO_AM_I_VALUE) {
        return HAL_IMU_ERR_NOT_FOUND;
    }

    /* Uykudan uyandir (varsayilan olarak uyku modunda baslar). */
    if (!write_reg(REG_PWR_MGMT_1, 0x00)) { return HAL_IMU_ERR_BUS; }

    /* +/-16g: veri setindeki tepe ivme 8.5 g olculdu; +/-8g kademesi
     * kirpardi. Bu deger olcumden turetilmis bir karardir. */
    if (!write_reg(REG_ACCEL_CFG, ACCEL_FS_16G)) { return HAL_IMU_ERR_BUS; }

    /* DLPF = 3 (~44 Hz bant genisligi degil, 260->44 Hz kademesi):
     * ic ornekleme 1 kHz'e duser ve SMPLRT_DIV=0 ile cikis 1 kHz olur. */
    if (!write_reg(REG_CONFIG, 0x03))     { return HAL_IMU_ERR_BUS; }
    if (!write_reg(REG_SMPLRT_DIV, 0x00)) { return HAL_IMU_ERR_BUS; }

    s_sensor_ready = true;
    return HAL_IMU_OK;
}

bool hal_imu_read(vad_sample_t *out)
{
    if (out == NULL) {
        return false;
    }

#ifdef VAD_IMU_SOURCE_PLAYBACK
    const uint32_t i = s_pb_index;
    out->x = playback_data[i][0];
    out->y = playback_data[i][1];
    out->z = playback_data[i][2];
    s_pb_index = (i + 1u) % (uint32_t)PLAYBACK_SAMPLE_COUNT;
    return true;
#else
    if (!s_sensor_ready) {
        return false;
    }
    uint8_t raw[6];
    if (!read_regs(REG_ACCEL_XOUT, raw, sizeof raw)) {
        return false;
    }
    out->x = (int16_t)((uint16_t)raw[0] << 8 | raw[1]);
    out->y = (int16_t)((uint16_t)raw[2] << 8 | raw[3]);
    out->z = (int16_t)((uint16_t)raw[4] << 8 | raw[5]);
    return true;
#endif
}

bool hal_imu_is_playback(void)
{
#ifdef VAD_IMU_SOURCE_PLAYBACK
    return true;
#else
    return false;
#endif
}

uint32_t hal_imu_playback_index(void) { return s_pb_index; }
