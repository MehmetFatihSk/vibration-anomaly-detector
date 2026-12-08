/* vad_anomaly.c - Yeniden uretim hatasi ve histerezisli alarm karari. */
#include "vad_anomaly.h"

vad_status_t vad_anomaly_error(const int8_t      *input,
                               vad_quant_params_t in_q,
                               const int8_t      *recon,
                               vad_quant_params_t recon_q,
                               uint16_t           n,
                               float             *out_error)
{
    if ((input == NULL) || (recon == NULL) || (out_error == NULL)) {
        return VAD_ERR_NULL;
    }
    if (n == 0u) {
        return VAD_ERR_PARAM;
    }
    if (!(in_q.scale > 0.0f) || !(recon_q.scale > 0.0f)) {
        return VAD_ERR_PARAM; /* *out_error'a dokunulmaz */
    }

    /* Karsilastirma GERCEK alanda yapilir: giris ve cikis tensorlerinin
     * scale/zero_point'leri farkli oldugu icin ham int8 farki anlamsizdir. */
    float sum_sq = 0.0f;
    for (uint16_t i = 0u; i < n; i++) {
        const float a = vad_dequantize_scalar(input[i], in_q);
        const float b = vad_dequantize_scalar(recon[i], recon_q);
        const float d = a - b;
        sum_sq += d * d;
    }

    *out_error = sum_sq / (float)n;
    return VAD_OK;
}

/* Maskedeki 1 bitlerinin sayisi. window_n <= 32 oldugu icin dongu yeterli. */
static uint32_t count_bits(uint32_t v)
{
    uint32_t n = 0u;
    while (v != 0u) {
        v &= (v - 1u);
        n++;
    }
    return n;
}

vad_status_t vad_anomaly_init(vad_anomaly_detector_t     *d,
                              const vad_anomaly_config_t *cfg)
{
    if ((d == NULL) || (cfg == NULL)) {
        return VAD_ERR_NULL;
    }
    /* off > on durumunda histerezis ters doner ve alarm kapanmaz. */
    if (cfg->threshold_off > cfg->threshold_on) {
        return VAD_ERR_PARAM;
    }
    if ((cfg->window_n == 0u) || (cfg->window_n > VAD_ANOMALY_MAX_WINDOW)) {
        return VAD_ERR_PARAM;
    }
    if ((cfg->trigger_k == 0u) || (cfg->trigger_k > cfg->window_n)) {
        return VAD_ERR_PARAM;
    }
    if (cfg->consecutive_off == 0u) {
        return VAD_ERR_PARAM;
    }

    d->cfg       = *cfg;
    d->alarm     = false;
    d->history   = 0u;
    d->off_count = 0u;
    return VAD_OK;
}

vad_status_t vad_anomaly_update(vad_anomaly_detector_t *d,
                                float                   error,
                                bool                   *alarm_out)
{
    if (d == NULL) {
        return VAD_ERR_NULL;
    }

    const bool over  = (error > d->cfg.threshold_on);
    const bool clean = (error < d->cfg.threshold_off);

    /* Gecmis bir bit maskesinde tutulur: en dusuk bit en yeni pencere.
     * Maske window_n bit genisligindedir, eskisi kendiliginden duser. */
    d->history = (d->history << 1) | (over ? 1u : 0u);
    if (d->cfg.window_n < 32u) {
        d->history &= (uint32_t)((1u << d->cfg.window_n) - 1u);
    }

    if (count_bits(d->history) >= (uint32_t)d->cfg.trigger_k) {
        d->alarm = true;
    }

    /* Kapanma ardisik temiz pencere ister: olu banttaki bir pencere
     * sayaci sifirlar, boylece alarm esigin eteginde kapanmaz. */
    if (clean) {
        if (d->off_count < UINT16_MAX) {
            d->off_count = (uint16_t)(d->off_count + 1u);
        }
        if (d->off_count >= d->cfg.consecutive_off) {
            d->alarm = false;
        }
    } else {
        d->off_count = 0u;
    }

    if (alarm_out != NULL) {
        *alarm_out = d->alarm;
    }
    return VAD_OK;
}

bool vad_anomaly_is_alarm(const vad_anomaly_detector_t *d)
{
    return (d != NULL) && d->alarm;
}

void vad_anomaly_reset(vad_anomaly_detector_t *d)
{
    if (d == NULL) {
        return;
    }
    d->alarm     = false;
    d->history   = 0u;
    d->off_count = 0u;
}
