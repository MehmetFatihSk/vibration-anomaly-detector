/* vad_sim.c - Uctan uca simulator (macOS host).
 *
 * 1 kHz int16 iz dosyasini okur ve TAM OLARAK cihazda kosacak zinciri
 * calistirir:
 *
 *   ornek -> ring buffer -> oznitelik -> standartlastir -> INT8
 *         -> model -> yeniden uretim hatasi -> histerezis -> ALARM
 *
 * Sensor yerine dosya okumak disinda firmware'den farki yoktur:
 * ayni core/ kaynaklari, ayni model_data.h, dinamik bellek yok.
 *
 * Kullanim:  ./build/vad_sim [-nN] iz1.csv [iz2.csv ...]
 *            -nN : alarm icin gereken ardisik pencere sayisi (varsayilan 2)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vad_anomaly.h"
#include "vad_features.h"
#include "vad_model.h"
#include "vad_quant.h"
#include "vad_ring_buffer.h"

#include "model_data.h"

#define WINDOW_LEN 256u
#define HOP        128u

/* --- TUM BELLEK STATIK: cihazdaki kisitin aynisi --- */
static vad_sample_t rb_storage[WINDOW_LEN];
static vad_sample_t window[WINDOW_LEN];
static float        feats[VAD_FEATURE_COUNT];
static float        xn[VAD_MODEL_INPUT_DIM];
static int8_t       qin[VAD_MODEL_INPUT_DIM];
static int8_t       buf_a[VAD_MODEL_MAX_DIM];
static int8_t       buf_b[VAD_MODEL_MAX_DIM];

static const vad_quant_params_t IN_Q  = { VAD_MODEL_IN_SCALE,  VAD_MODEL_IN_ZP  };
static const vad_quant_params_t OUT_Q = { VAD_MODEL_OUT_SCALE, VAD_MODEL_OUT_ZP };

/* Bir pencerenin yeniden uretim hatasini hesaplar. */
static vad_status_t infer(float *err_out)
{
    vad_status_t st = vad_features_extract(window, (uint16_t)WINDOW_LEN,
                                           feats, VAD_FEATURE_COUNT);
    if (st != VAD_OK) { return st; }

    /* Modelin kullandigi oznitelikleri sec ve egitimdeki gibi standartlastir. */
    for (uint16_t i = 0u; i < VAD_MODEL_INPUT_DIM; i++) {
        const size_t src = (size_t)vad_model_feature_idx[i];
        xn[i] = (feats[src] - vad_model_mu[i]) / vad_model_sd[i];
    }

    st = vad_quantize_array(xn, qin, VAD_MODEL_INPUT_DIM, IN_Q);
    if (st != VAD_OK) { return st; }

    const int8_t *src = qin;
    int8_t       *dst = buf_a;
    for (unsigned l = 0u; l < VAD_MODEL_LAYERS; l++) {
        st = vad_dense_forward(&vad_model_layers[l], src, dst);
        if (st != VAD_OK) { return st; }
        src = dst;
        dst = (dst == buf_a) ? buf_b : buf_a;
    }

    return vad_anomaly_error(qin, IN_Q, src, OUT_Q, VAD_MODEL_INPUT_DIM, err_out);
}

static int run_trace(const char *path, uint16_t consecutive_on)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        fprintf(stderr, "acilamadi: %s\n", path);
        return 1;
    }

    vad_ring_buffer_t rb;
    if (vad_rb_init(&rb, rb_storage, (uint16_t)WINDOW_LEN) != VAD_OK) {
        fclose(f);
        return 1;
    }

    const vad_anomaly_config_t cfg = {
        VAD_MODEL_THRESHOLD,          /* threshold_on  */
        VAD_MODEL_THRESHOLD * 0.6f,   /* threshold_off */
        consecutive_on,
        3u                            /* alarmin kapanmasi icin ardisik temiz */
    };
    vad_anomaly_detector_t det;
    if (vad_anomaly_init(&det, &cfg) != VAD_OK) {
        fclose(f);
        return 1;
    }

    char     line[128];
    unsigned since_last = 0u, n_win = 0u, n_over = 0u, first_alarm = 0u;
    float    err_sum = 0.0f, err_max = 0.0f;
    bool     fired = false;
    char     timeline[128];
    unsigned tl = 0u;

    while (fgets(line, sizeof line, f) != NULL) {
        long x, y, z;
        if (sscanf(line, "%ld,%ld,%ld", &x, &y, &z) != 3) { continue; }

        const vad_sample_t s = { (int16_t)x, (int16_t)y, (int16_t)z };
        (void)vad_rb_push(&rb, s);
        since_last++;

        if (!vad_rb_is_full(&rb) || since_last < HOP) { continue; }
        since_last = 0u;

        if (vad_rb_copy_window(&rb, window, (uint16_t)WINDOW_LEN) != VAD_OK) { continue; }

        float err = 0.0f;
        if (infer(&err) != VAD_OK) { continue; }

        n_win++;
        err_sum += err;
        if (err > err_max) { err_max = err; }
        if (err > cfg.threshold_on) { n_over++; }

        bool alarm = false;
        (void)vad_anomaly_update(&det, err, &alarm);
        if (alarm && !fired) { fired = true; first_alarm = n_win; }

        if (tl < sizeof(timeline) - 1u) {
            timeline[tl++] = alarm ? 'A' : (err > cfg.threshold_on ? '!' : '.');
        }
    }
    timeline[tl] = '\0';
    fclose(f);

    const char *base = strrchr(path, '/');
    printf("\n%s\n", (base != NULL) ? base + 1 : path);
    printf("  pencere %u | hata ort %.4f  maks %.4f | esik %.4f | esik ustu %u\n",
           n_win, (n_win ? err_sum / (float)n_win : 0.0f), (double)err_max,
           (double)cfg.threshold_on, n_over);
    printf("  zaman cizgisi: %s\n", timeline);
    if (fired) {
        printf("  KARAR: >>> ALARM <<<  (pencere %u'de tetiklendi)\n", first_alarm);
    } else {
        printf("  KARAR: sessiz\n");
    }
    return 0;
}

int main(int argc, char **argv)
{
    uint16_t need = 2u;
    int      i    = 1;

    if (argc > 1 && strncmp(argv[1], "-n", 2) == 0) {
        need = (uint16_t)atoi(argv[1] + 2);
        if (need == 0u) { need = 1u; }
        i = 2;
    }
    if (i >= argc) {
        fprintf(stderr, "kullanim: %s [-nN] iz.csv [iz.csv ...]\n", argv[0]);
        return 2;
    }

    printf("model: %s | esik %.4f | alarm icin %u ardisik pencere\n",
           "8-8-4-8-8 INT8 (220 parametre, 304 bayt)",
           (double)VAD_MODEL_THRESHOLD, need);
    printf("%.*s\n", 70, "----------------------------------------------------------------------");

    int rc = 0;
    for (; i < argc; i++) {
        rc |= run_trace(argv[i], need);
    }
    return rc;
}
