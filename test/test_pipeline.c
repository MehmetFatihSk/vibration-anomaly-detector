/* test_pipeline.c - UCTAN UCA golden test.
 *
 * test_golden.c yalnizca KATMANLARI dogrular (int8 giris -> int8 cikis).
 * Bu test HAM PENCEREDEN hata degerine kadar her adimi kapsar:
 *   oznitelik cikarimi -> oznitelik secimi -> standartlastirma
 *   -> INT8 nicemleme -> 4 katman -> yeniden uretim hatasi
 *
 * Python'daki referans hesapla C'nin sonucu ayni olmak zorunda. Bu test
 * gecince "modelim cihazda da ayni karari veriyor" cumlesi kanitlanmis olur.
 */
#include "unity.h"

#include "vad_pipeline.h"
#include "model_data.h"
#include "golden_pipeline.h"

/* Cagiranin sagladigi tamponlar - modul bellek ayirmaz. */
static float        s_feats[VAD_FEATURE_COUNT];
static float        s_xn[VAD_MODEL_INPUT_DIM];
static int8_t       s_qin[VAD_MODEL_INPUT_DIM];
static int8_t       s_a[VAD_MODEL_MAX_DIM];
static int8_t       s_b[VAD_MODEL_MAX_DIM];
static vad_sample_t s_window[GP_WINDOW_LEN];

static vad_scratch_t scratch;

void setUp(void)
{
    scratch.feats     = s_feats;
    scratch.xn        = s_xn;
    scratch.qin       = s_qin;
    scratch.scratch_a = s_a;
    scratch.scratch_b = s_b;
}

void tearDown(void) {}

static void load_window(unsigned v)
{
    for (unsigned i = 0u; i < GP_WINDOW_LEN; i++) {
        s_window[i].x = gp_window[v][i][0];
        s_window[i].y = gp_window[v][i][1];
        s_window[i].z = gp_window[v][i][2];
    }
}

static void test_uctan_uca_python_ile_esitlesir(void)
{
    for (unsigned v = 0u; v < GP_COUNT; v++) {
        load_window(v);

        float err = -1.0f;
        TEST_ASSERT_EQUAL_INT(VAD_OK,
            vad_pipeline_run(&vad_model_bundle, &scratch, s_window,
                             (uint16_t)GP_WINDOW_LEN, &err));

        /* Mutlak degil goreli tolerans: hatalar 0.006 ile 2.24 arasinda
         * degisiyor, ayni mutlak esik ikisine de uymaz. */
        const float tol = 1e-4f * (gp_meta[v].expected_error + 1.0f);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(tol, gp_meta[v].expected_error, err,
                                         gp_meta[v].name);
    }
}

/* Saglikli pencereler esigin ALTINDA, arizali olanlar USTUNDE kalmali.
 * Bu, sayisal esitligin otesinde "karar dogru mu" sorusunu sorar. */
static void test_saglikli_ve_arizali_esige_gore_dogru_tarafta(void)
{
    for (unsigned v = 0u; v < GP_COUNT; v++) {
        load_window(v);
        float err = 0.0f;
        TEST_ASSERT_EQUAL_INT(VAD_OK,
            vad_pipeline_run(&vad_model_bundle, &scratch, s_window,
                             (uint16_t)GP_WINDOW_LEN, &err));

        const bool healthy = (gp_meta[v].name[0] == 's');  /* "saglikli_..." */
        if (healthy) {
            TEST_ASSERT_TRUE_MESSAGE(err < VAD_MODEL_THRESHOLD, gp_meta[v].name);
        } else {
            TEST_ASSERT_TRUE_MESSAGE(err > VAD_MODEL_THRESHOLD, gp_meta[v].name);
        }
    }
}

/* --- sozlesme ihlalleri --- */

static void test_null_reddeder(void)
{
    float err = 0.0f;
    load_window(0u);

    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,
        vad_pipeline_run(NULL, &scratch, s_window, GP_WINDOW_LEN, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,
        vad_pipeline_run(&vad_model_bundle, NULL, s_window, GP_WINDOW_LEN, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,
        vad_pipeline_run(&vad_model_bundle, &scratch, NULL, GP_WINDOW_LEN, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,
        vad_pipeline_run(&vad_model_bundle, &scratch, s_window, GP_WINDOW_LEN, NULL));

    vad_scratch_t bad = scratch;
    bad.qin = NULL;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,
        vad_pipeline_run(&vad_model_bundle, &bad, s_window, GP_WINDOW_LEN, &err));
}

static void test_sifir_standart_sapma_reddeder(void)
{
    static float bad_sd[VAD_MODEL_INPUT_DIM];
    for (unsigned i = 0u; i < VAD_MODEL_INPUT_DIM; i++) { bad_sd[i] = vad_model_sd[i]; }
    bad_sd[0] = 0.0f;   /* sifira bolme tuzagi */

    vad_model_bundle_t m = vad_model_bundle;
    m.sd = bad_sd;

    float err = 0.0f;
    load_window(0u);
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM,
        vad_pipeline_run(&m, &scratch, s_window, GP_WINDOW_LEN, &err));
}

static void test_sinir_disi_oznitelik_indeksi_reddeder(void)
{
    static int8_t bad_idx[VAD_MODEL_INPUT_DIM];
    for (unsigned i = 0u; i < VAD_MODEL_INPUT_DIM; i++) {
        bad_idx[i] = vad_model_feature_idx[i];
    }
    bad_idx[0] = (int8_t)VAD_FEATURE_COUNT;  /* bir fazla */

    vad_model_bundle_t m = vad_model_bundle;
    m.feature_idx = bad_idx;

    float err = 0.0f;
    load_window(0u);
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM,
        vad_pipeline_run(&m, &scratch, s_window, GP_WINDOW_LEN, &err));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_uctan_uca_python_ile_esitlesir);
    RUN_TEST(test_saglikli_ve_arizali_esige_gore_dogru_tarafta);
    RUN_TEST(test_null_reddeder);
    RUN_TEST(test_sifir_standart_sapma_reddeder);
    RUN_TEST(test_sinir_disi_oznitelik_indeksi_reddeder);
    return UNITY_END();
}
