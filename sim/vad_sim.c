/* vad_sim.c - Uctan uca simulator (macOS host).
 *
 * 1 kHz int16 iz dosyasini okur ve TAM OLARAK cihazda kosacak zinciri
 * calistirir:
 *
 *   ornek -> ring buffer -> oznitelik -> standartlastir -> INT8
 *         -> model -> yeniden uretim hatasi -> histerezis -> ALARM
 *
 * Sensor yerine dosya okumak disinda firmware'den farki yoktur: cikarim
 * hatti core/vad_pipeline.c icindedir ve ESP32 gorevi de AYNI fonksiyonu
 * cagirir. Ayni kaynak, ayni model_data.h, dinamik bellek yok.
 *
 * Kullanim:  ./build/vad_sim [-nN] [-cM] iz1.csv [iz2.csv ...]
 *            -nK : alarm icin son 5 pencerede gereken asim sayisi (varsayilan 3)
 *            -cM : ilk M pencereyle devreye alma (makineye ozel esik)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vad_anomaly.h"
#include "vad_commission.h"
#include "vad_pipeline.h"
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

/* Ara tamponlar hatta DISARIDAN verilir; vad_pipeline bellek ayirmaz. */
static const vad_scratch_t SCRATCH = { feats, xn, qin, buf_a, buf_b };

/* Devreye alma tavani, fabrika esiginin kati olarak verilir. */
#define COMMISSION_CEILING_FACTOR 2.0f

static int run_trace(const char *path, uint8_t window_n, uint8_t trigger_k,
                     uint16_t commission_windows)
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
        window_n, trigger_k,
        3u                            /* alarmin kapanmasi icin ardisik temiz */
    };
    vad_anomaly_detector_t det;
    if (vad_anomaly_init(&det, &cfg) != VAD_OK) {
        fclose(f);
        return 1;
    }

    vad_commission_t comm;
    bool             commissioning = (commission_windows > 0u);
    if (commissioning) {
        const vad_commission_config_t ccfg = {
            commission_windows, 1.5f,
            VAD_MODEL_THRESHOLD * COMMISSION_CEILING_FACTOR
        };
        if (vad_commission_init(&comm, &ccfg) != VAD_OK) {
            fclose(f);
            return 1;
        }
    }

    float    cfg_on   = cfg.threshold_on;
    bool     rejected = false;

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
        if (vad_ensemble_run(&vad_model_ensemble, &SCRATCH, window,
                             (uint16_t)WINDOW_LEN, &err) != VAD_OK) { continue; }

        n_win++;
        err_sum += err;
        if (err > err_max) { err_max = err; }
        if (err > cfg_on) { n_over++; }

        /* Devreye alma suresince izleme yapilmaz, yalnizca esik
         * ogrenilir. */
        if (commissioning) {
            (void)vad_commission_update(&comm, err);
            if (vad_commission_state(&comm) != VAD_COMMISSION_COLLECTING) {
                commissioning = false;
                const float learned =
                    vad_commission_threshold(&comm, cfg.threshold_on);
                const vad_anomaly_config_t tuned = {
                    learned, learned * 0.6f, window_n, trigger_k, 3u
                };
                (void)vad_anomaly_init(&det, &tuned);
                cfg_on = learned;
                rejected = (vad_commission_state(&comm) == VAD_COMMISSION_REJECTED);
            }
            if (tl < sizeof(timeline) - 1u) { timeline[tl++] = 'c'; }
            continue;
        }

        bool alarm = false;
        (void)vad_anomaly_update(&det, err, &alarm);
        if (alarm && !fired) { fired = true; first_alarm = n_win; }

        if (tl < sizeof(timeline) - 1u) {
            timeline[tl++] = alarm ? 'A' : (err > cfg_on ? '!' : '.');
        }
    }
    timeline[tl] = '\0';
    fclose(f);

    const char *base = strrchr(path, '/');
    printf("\n%s\n", (base != NULL) ? base + 1 : path);
    printf("  pencere %u | hata ort %.4f  maks %.4f | esik %.4f | esik ustu %u\n",
           n_win, (n_win ? err_sum / (float)n_win : 0.0f), (double)err_max,
           (double)cfg_on, n_over);
    if (commission_windows > 0u) {
        printf("  devreye alma: %s\n",
               rejected ? "REDDEDILDI (makine saglikli gorunmuyor) "
                          "-> fabrika esigi kullaniliyor"
                        : "tamam, esik makineye gore ogrenildi");
    }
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
    uint8_t  need = 3u;   /* son 5 pencerede 3 asim */
    uint16_t comm = 0u;
    int      i    = 1;

    while ((i < argc) && (argv[i][0] == '-')) {
        if (strncmp(argv[i], "-n", 2) == 0) {
            need = (uint8_t)atoi(argv[i] + 2);
            if ((need == 0u) || (need > 5u)) { need = 3u; }
        } else if (strncmp(argv[i], "-c", 2) == 0) {
            comm = (uint16_t)atoi(argv[i] + 2);
        } else {
            break;
        }
        i++;
    }
    if (i >= argc) {
        fprintf(stderr, "kullanim: %s [-nK] [-cM] iz.csv [iz.csv ...]\n", argv[0]);
        return 2;
    }

    printf("model: %s | fabrika esigi %.4f | alarm kurali %u/5 pencere\n",
           "5 modelli topluluk, 8-8-4-8-8 INT8 (1520 bayt)",
           (double)VAD_MODEL_THRESHOLD, need);
    if (comm > 0u) {
        printf("devreye alma: ilk %u pencere (makineye ozel esik ogrenilir)\n", comm);
    }
    printf("%.*s\n", 70, "----------------------------------------------------------------------");

    int rc = 0;
    for (; i < argc; i++) {
        rc |= run_trace(argv[i], 5u, need, comm);
    }
    return rc;
}
