/* test_integration.c - Zincirin TAMAMININ testi.
 *
 * Diger testler modulleri tek tek dogrular. Modullerin DOGRU BAGLANDIGINI
 * dogrulayan tek yer burasidir:
 *
 *   ornek -> ring buffer -> pencere temposu -> oznitelik -> INT8
 *         -> topluluk -> yeniden uretim hatasi -> histerezis -> alarm
 *
 * Veri olarak firmware'in flash'ina gomulen gercek kayit kullanilir
 * (playback_data.h): ilk yarisi saglikli, ikinci yarisi arizali. Yani
 * test, cihazin gercekten gorecegi orneklerle kosar.
 *
 * Bu test olmadan yanlis hop degeri, ters pencere sirasi veya yanlis
 * tampon baglantisi gibi hatalar birim testlerinden gecip fark edilmezdi.
 */
#include "unity.h"

#include "vad_anomaly.h"
#include "vad_commission.h"
#include "vad_pipeline.h"
#include "vad_ring_buffer.h"

#include "model_data.h"
#include "playback_data.h"
#include "task_config.h"
#include "task_logic.h"

/* Firmware'deki ile ayni statik tamponlar. */
static vad_sample_t rb_storage[VAD_WINDOW_LEN];
static vad_sample_t win[VAD_WINDOW_LEN];
static float        feats[VAD_FEATURE_COUNT];
static float        xn[VAD_MODEL_INPUT_DIM];
static int8_t       qin[VAD_MODEL_INPUT_DIM];
static int8_t       buf_a[VAD_MODEL_MAX_DIM];
static int8_t       buf_b[VAD_MODEL_MAX_DIM];

static const vad_scratch_t SCRATCH = { feats, xn, qin, buf_a, buf_b };

static vad_ring_buffer_t      rb;
static vad_anomaly_detector_t det;
static vad_cadence_t          cadence;
static vad_commission_t       comm;

typedef struct {
    unsigned windows;      /* uretilen pencere sayisi */
    unsigned alarm_count;  /* alarm durumunda gecen pencere sayisi */
    int      first_alarm;  /* ilk alarmin pencere numarasi, -1 = hic */
    float    max_err;
} run_t;

void setUp(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_OK,
        vad_rb_init(&rb, rb_storage, (uint16_t)VAD_WINDOW_LEN));

    const vad_anomaly_config_t cfg = {
        VAD_MODEL_THRESHOLD, VAD_MODEL_THRESHOLD * 0.6f,
        ALARM_WINDOW_N, ALARM_TRIGGER_K, ALARM_CLEAR_N
    };
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_init(&det, &cfg));
    vad_cadence_reset(&cadence);
}

void tearDown(void) {}

/* Verilen araligi zincirden gecirir. Firmware gorevinin yaptigi islemin
 * aynisi, ayni sirayla. */
static run_t feed(uint32_t from, uint32_t to)
{
    run_t r = { 0u, 0u, -1, 0.0f };

    for (uint32_t i = from; i < to; i++) {
        const vad_sample_t s = {
            playback_data[i][0], playback_data[i][1], playback_data[i][2]
        };
        TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_push(&rb, s));

        if (!vad_cadence_on_sample(&cadence, vad_rb_is_full(&rb), VAD_HOP)) {
            continue;
        }
        TEST_ASSERT_EQUAL_INT(VAD_OK,
            vad_rb_copy_window(&rb, win, (uint16_t)VAD_WINDOW_LEN));

        float err = 0.0f;
        TEST_ASSERT_EQUAL_INT(VAD_OK,
            vad_ensemble_run(&vad_model_ensemble, &SCRATCH, win,
                             (uint16_t)VAD_WINDOW_LEN, &err));
        if (err > r.max_err) { r.max_err = err; }

        bool alarm = false;
        TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_update(&det, err, &alarm));

        r.windows++;
        if (alarm) {
            r.alarm_count++;
            if (r.first_alarm < 0) { r.first_alarm = (int)r.windows; }
        }
    }
    return r;
}

/* --- saglikli bolum --- */

static void test_saglikli_bolumde_alarm_calmaz(void)
{
    const run_t r = feed(0u, PLAYBACK_FAULT_START);

    TEST_ASSERT_EQUAL_INT_MESSAGE(-1, r.first_alarm,
        "saglikli kayitta alarm calmamali");
    TEST_ASSERT_EQUAL_UINT(0u, r.alarm_count);
}

static void test_saglikli_hatalar_esigin_altinda(void)
{
    const run_t r = feed(0u, PLAYBACK_FAULT_START);

    TEST_ASSERT_TRUE_MESSAGE(r.max_err < VAD_MODEL_THRESHOLD,
        "saglikli bolumun tepe hatasi esigi asmamali");
}

/* --- arizali bolum --- */

static void test_ariza_baslayinca_alarm_calar(void)
{
    (void)feed(0u, PLAYBACK_FAULT_START);
    const run_t r = feed(PLAYBACK_FAULT_START, PLAYBACK_SAMPLE_COUNT);

    TEST_ASSERT_TRUE_MESSAGE(r.first_alarm > 0,
        "arizali kayitta alarm calmali");
}

/* Alarmin gecikmesi sinirli olmali. */
static void test_alarm_gecikmesi_sinirli(void)
{
    (void)feed(0u, PLAYBACK_FAULT_START);
    const run_t r = feed(PLAYBACK_FAULT_START, PLAYBACK_SAMPLE_COUNT);

    TEST_ASSERT_TRUE_MESSAGE(r.first_alarm <= 8,
        "alarm ariza basladiktan sonra en fazla 8 pencerede calmali");
}

static void test_arizali_bolumde_hata_belirgin_yuksek(void)
{
    const run_t h = feed(0u, PLAYBACK_FAULT_START);
    const run_t f = feed(PLAYBACK_FAULT_START, PLAYBACK_SAMPLE_COUNT);

    /* Ayrim net olmali; sinirda bir fark modelin ise yaramadigini gosterir. */
    TEST_ASSERT_TRUE_MESSAGE(f.max_err > h.max_err * 3.0f,
        "arizali tepe hatasi saglikliin en az 3 kati olmali");
}

/* --- temponun dogrulugu --- */

/* Pencere ve adim uzunluklari MODELE GOMULUDUR: oznitelikler 256
 * orneklik pencerelerden hesaplanarak egitildi. Bu sabitler degisirse
 * oznitelik dagilimi kayar ve model gecersizlesir. */
static void test_pencere_sabitleri_modelle_uyumlu(void)
{
    TEST_ASSERT_EQUAL_UINT_MESSAGE(256u, VAD_WINDOW_LEN,
        "model 256 orneklik pencerelerle egitildi; degistirmek icin "
        "once modeli yeniden egitin");
    TEST_ASSERT_EQUAL_UINT_MESSAGE(128u, VAD_HOP,
        "adim uzunlugu 128 varsayilarak olculdu");
}

/* Tampon dolana kadar pencere uretilmez, sonra her 128 ornekte bir
 * pencere gelir. 5000 ornekten (5000-256)/128 + 1 = 38 pencere cikar.
 *
 * Beklenen deger SABIT yazilidir, VAD_HOP'tan turetilmez: turetilseydi
 * yanlis bir hop degeri beklentiyi de degistirir ve test hicbir zaman
 * dusmezdi. */
static void test_pencere_sayisi_beklenen(void)
{
    const run_t r = feed(0u, PLAYBACK_SAMPLE_COUNT);

    TEST_ASSERT_EQUAL_UINT_MESSAGE(38u, r.windows,
        "5000 ornekten 38 pencere cikmali");
    TEST_ASSERT_EQUAL_UINT(r.windows, cadence.window_index);
}

static void test_tampon_dolmadan_pencere_yok(void)
{
    const run_t r = feed(0u, VAD_WINDOW_LEN - 1u);
    TEST_ASSERT_EQUAL_UINT(0u, r.windows);
}

/* ===================== devreye alma ===================== */

/* Verilen araligi yalnizca ESIK OGRENMEK icin isler; izleme yapilmaz. */
static void commission(uint32_t from, uint32_t to)
{
    for (uint32_t i = from; i < to; i++) {
        const vad_sample_t s = {
            playback_data[i][0], playback_data[i][1], playback_data[i][2]
        };
        (void)vad_rb_push(&rb, s);
        if (!vad_cadence_on_sample(&cadence, vad_rb_is_full(&rb), VAD_HOP)) {
            continue;
        }
        if (vad_rb_copy_window(&rb, win, (uint16_t)VAD_WINDOW_LEN) != VAD_OK) {
            continue;
        }
        float err = 0.0f;
        if (vad_ensemble_run(&vad_model_ensemble, &SCRATCH, win,
                             (uint16_t)VAD_WINDOW_LEN, &err) != VAD_OK) {
            continue;
        }
        (void)vad_commission_update(&comm, err);
        if (vad_commission_state(&comm) != VAD_COMMISSION_COLLECTING) {
            return;
        }
    }
}

static void start_commission(void)
{
    const vad_commission_config_t ccfg = {
        COMMISSION_WINDOWS, COMMISSION_MARGIN,
        VAD_MODEL_THRESHOLD * COMMISSION_CEILING_X
    };
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_commission_init(&comm, &ccfg));
}

/* Saglikli makinede devreye alma tamamlanir ve ogrenilen esik fabrika
 * esiginden daha siki olur. */
static void test_saglikli_makinede_devreye_alma_basarili(void)
{
    start_commission();
    commission(0u, PLAYBACK_FAULT_START);

    TEST_ASSERT_EQUAL_INT_MESSAGE(VAD_COMMISSION_DONE,
        vad_commission_state(&comm), "saglikli veriyle devreye alma basarili olmali");

    const float learned = vad_commission_threshold(&comm, VAD_MODEL_THRESHOLD);
    TEST_ASSERT_TRUE_MESSAGE(learned > 0.0f, "ogrenilen esik pozitif olmali");
    TEST_ASSERT_TRUE_MESSAGE(learned < VAD_MODEL_THRESHOLD,
        "ogrenilen esik fabrika esiginden siki olmali");
}

/* Devreye alinmis cihaz, ayni makinede ariza basladiginda alarm vermeli. */
static void test_devreye_alinmis_cihaz_arizayi_yakalar(void)
{
    start_commission();
    commission(0u, PLAYBACK_FAULT_START);
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_DONE, vad_commission_state(&comm));

    const float thr = vad_commission_threshold(&comm, VAD_MODEL_THRESHOLD);
    const vad_anomaly_config_t tuned = {
        thr, thr * 0.6f, ALARM_WINDOW_N, ALARM_TRIGGER_K, ALARM_CLEAR_N
    };
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_init(&det, &tuned));

    const run_t r = feed(PLAYBACK_FAULT_START, PLAYBACK_SAMPLE_COUNT);
    TEST_ASSERT_TRUE_MESSAGE(r.first_alarm > 0,
        "devreye alinmis cihaz arizayi yakalamali");
}

/* Arizali bir makinede devreye alma reddedilir. Aksi durumda esik ariza
 * seviyesine kalibre olur ve ariza tespit edilemez. */
static void test_arizali_makinede_devreye_alma_reddedilir(void)
{
    start_commission();
    commission(PLAYBACK_FAULT_START, PLAYBACK_SAMPLE_COUNT);

    TEST_ASSERT_EQUAL_INT_MESSAGE(VAD_COMMISSION_REJECTED,
        vad_commission_state(&comm),
        "arizali veriyle devreye alma reddedilmeli");

    /* Reddedilince fabrika esigine donulmeli: cihaz calisir kalmali. */
    TEST_ASSERT_EQUAL_FLOAT(VAD_MODEL_THRESHOLD,
        vad_commission_threshold(&comm, VAD_MODEL_THRESHOLD));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_saglikli_bolumde_alarm_calmaz);
    RUN_TEST(test_saglikli_hatalar_esigin_altinda);
    RUN_TEST(test_ariza_baslayinca_alarm_calar);
    RUN_TEST(test_alarm_gecikmesi_sinirli);
    RUN_TEST(test_arizali_bolumde_hata_belirgin_yuksek);
    RUN_TEST(test_pencere_sabitleri_modelle_uyumlu);
    RUN_TEST(test_pencere_sayisi_beklenen);
    RUN_TEST(test_tampon_dolmadan_pencere_yok);
    RUN_TEST(test_saglikli_makinede_devreye_alma_basarili);
    RUN_TEST(test_devreye_alinmis_cihaz_arizayi_yakalar);
    RUN_TEST(test_arizali_makinede_devreye_alma_reddedilir);
    return UNITY_END();
}
