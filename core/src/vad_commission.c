/* vad_commission.c - Makineye ozel esik ogrenme. */
#include "vad_commission.h"

#include <math.h>

vad_status_t vad_commission_init(vad_commission_t              *c,
                                 const vad_commission_config_t *cfg)
{
    if ((c == NULL) || (cfg == NULL)) {
        return VAD_ERR_NULL;
    }
    if (cfg->window_count == 0u) {
        return VAD_ERR_PARAM;
    }
    /* margin 1'den kucukse esik, saglikli donemde gorulen tepe hatanin
     * altinda kalir. */
    if (!(cfg->margin >= 1.0f) || !isfinite(cfg->margin)) {
        return VAD_ERR_PARAM;
    }
    if (!(cfg->ceiling > 0.0f) || !isfinite(cfg->ceiling)) {
        return VAD_ERR_PARAM;
    }

    c->cfg        = *cfg;
    c->collected  = 0u;
    c->peak_error = 0.0f;
    c->threshold  = 0.0f;
    c->state      = VAD_COMMISSION_COLLECTING;
    return VAD_OK;
}

vad_status_t vad_commission_update(vad_commission_t *c, float error)
{
    if (c == NULL) {
        return VAD_ERR_NULL;
    }
    if (c->state != VAD_COMMISSION_COLLECTING) {
        return VAD_OK; /* ogrenme bitti; sonraki cagrilar etkisiz */
    }

    /* Sonlu olmayan degerden esik turetilemez. */
    if (!isfinite(error)) {
        c->state = VAD_COMMISSION_REJECTED;
        return VAD_OK;
    }

    if (error > c->peak_error) {
        c->peak_error = error;
    }
    c->collected = (uint16_t)(c->collected + 1u);

    if (c->collected < c->cfg.window_count) {
        return VAD_OK;
    }

    /* Tepe hata sifir oldugunda turetilen esik de sifir olur ve her
     * pencere alarm uretir. */
    if (!(c->peak_error > 0.0f)) {
        c->state = VAD_COMMISSION_REJECTED;
        return VAD_OK;
    }

    const float learned = c->peak_error * c->cfg.margin;
    if (learned > c->cfg.ceiling) {
        /* Ogrenilen esik ust siniri asti. */
        c->state = VAD_COMMISSION_REJECTED;
        return VAD_OK;
    }

    c->threshold = learned;
    c->state     = VAD_COMMISSION_DONE;
    return VAD_OK;
}

vad_commission_state_t vad_commission_state(const vad_commission_t *c)
{
    return (c == NULL) ? VAD_COMMISSION_REJECTED : c->state;
}

float vad_commission_threshold(const vad_commission_t *c, float fallback)
{
    if ((c == NULL) || (c->state != VAD_COMMISSION_DONE)) {
        return fallback;
    }
    return c->threshold;
}
