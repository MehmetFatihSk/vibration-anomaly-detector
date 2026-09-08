/* test_anomaly.c - Yeniden uretim hatasi ve histerezisli alarm karari. */
#include "unity.h"
#include "vad_anomaly.h"

#define EPS 1e-5f

static const vad_quant_params_t Q_UNIT = { 1.0f, 0 };

static vad_anomaly_detector_t det;

/* on=10, off=4, alarm 2 pencerede acilir, 2 pencerede kapanir */
static const vad_anomaly_config_t CFG = { 10.0f, 4.0f, 2u, 2u };

void setUp(void)
{
    (void)vad_anomaly_init(&det, &CFG);
}

void tearDown(void) {}

/* ================= MSE ================= */

/* in=[1,2,3], recon=[1,4,3], scale 1 -> farklar 0,-2,0 -> (0+4+0)/3 */
static void test_mse_temel(void)
{
    const int8_t in[3]    = { 1, 2, 3 };
    const int8_t recon[3] = { 1, 4, 3 };
    float err = -1.0f;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_error(in, Q_UNIT, recon, Q_UNIT, 3u, &err));
    TEST_ASSERT_FLOAT_WITHIN(EPS, 4.0f / 3.0f, err);
}

static void test_mse_ayni_vektorde_sifir(void)
{
    const int8_t v[3] = { -5, 0, 7 };
    float err = -1.0f;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_error(v, Q_UNIT, v, Q_UNIT, 3u, &err));
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.0f, err);
}

/* Olcek dikkate alinmali: scale 0.5 -> gercek in=[1,2], recon=[2,2]
 * farklar -1,0 -> (1+0)/2 = 0.5 */
static void test_mse_olcegi_dikkate_alir(void)
{
    const vad_quant_params_t p = { 0.5f, 0 };
    const int8_t in[2]    = { 2, 4 };
    const int8_t recon[2] = { 4, 4 };
    float err = -1.0f;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_error(in, p, recon, p, 2u, &err));
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.5f, err);
}

static void test_mse_sozlesme_ihlalleri(void)
{
    const int8_t v[2] = { 1, 2 };
    float err = -1.0f;
    const vad_quant_params_t bad = { 0.0f, 0 };

    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,  vad_anomaly_error(NULL, Q_UNIT, v, Q_UNIT, 2u, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,  vad_anomaly_error(v, Q_UNIT, NULL, Q_UNIT, 2u, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,  vad_anomaly_error(v, Q_UNIT, v, Q_UNIT, 2u, NULL));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_anomaly_error(v, Q_UNIT, v, Q_UNIT, 0u, &err));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_anomaly_error(v, bad, v, Q_UNIT, 2u, &err));

    TEST_ASSERT_FLOAT_WITHIN(EPS, -1.0f, err); /* hata halinde dokunulmaz */
}

/* ================= init dogrulamasi ================= */

static void test_init_alarmsiz_baslar(void)
{
    TEST_ASSERT_FALSE(vad_anomaly_is_alarm(&det));
}

static void test_init_ters_esikleri_reddeder(void)
{
    const vad_anomaly_config_t bad = { 4.0f, 10.0f, 1u, 1u }; /* off > on */
    vad_anomaly_detector_t local;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_anomaly_init(&local, &bad));
}

static void test_init_sifir_sayac_reddeder(void)
{
    const vad_anomaly_config_t bad = { 10.0f, 4.0f, 0u, 1u };
    vad_anomaly_detector_t local;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_anomaly_init(&local, &bad));
}

/* ================= ardisik pencere sayimi ================= */

static void test_tek_sivri_alarm_uretmez(void)
{
    bool alarm = true;
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_update(&det, 50.0f, &alarm));
    TEST_ASSERT_FALSE(alarm); /* consecutive_on = 2 */
}

static void test_iki_ardisik_sivri_alarm_acar(void)
{
    bool alarm = false;
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_update(&det, 50.0f, &alarm));
    TEST_ASSERT_TRUE(alarm);
}

/* Olu bant sayaci sifirlamali: yuksek -> bant -> yuksek alarm ACMAMALI */
static void test_olu_bant_sayaci_sifirlar(void)
{
    bool alarm = true;
    (void)vad_anomaly_update(&det, 50.0f, NULL); /* on_count = 1 */
    (void)vad_anomaly_update(&det,  7.0f, NULL); /* bant: sifirla */
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_anomaly_update(&det, 50.0f, &alarm));
    TEST_ASSERT_FALSE(alarm); /* on_count yeniden 1 */
}

/* ================= histerezis ================= */

static void test_alarm_bantta_kapanmaz(void)
{
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    TEST_ASSERT_TRUE(vad_anomaly_is_alarm(&det));

    /* 7.0: off (4) ile on (10) arasinda -> durum korunur */
    bool alarm = false;
    (void)vad_anomaly_update(&det, 7.0f, &alarm);
    TEST_ASSERT_TRUE(alarm);
    (void)vad_anomaly_update(&det, 7.0f, &alarm);
    TEST_ASSERT_TRUE(alarm);
}

static void test_alarm_esik_altinda_kapanir(void)
{
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    TEST_ASSERT_TRUE(vad_anomaly_is_alarm(&det));

    bool alarm = true;
    (void)vad_anomaly_update(&det, 1.0f, &alarm);
    TEST_ASSERT_TRUE(alarm); /* consecutive_off = 2, henuz bir tane */
    (void)vad_anomaly_update(&det, 1.0f, &alarm);
    TEST_ASSERT_FALSE(alarm);
}

static void test_reset_alarmi_temizler(void)
{
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    (void)vad_anomaly_update(&det, 50.0f, NULL);
    TEST_ASSERT_TRUE(vad_anomaly_is_alarm(&det));

    vad_anomaly_reset(&det);
    TEST_ASSERT_FALSE(vad_anomaly_is_alarm(&det));

    /* esikler korunmali: yine iki pencere gerekmeli */
    bool alarm = true;
    (void)vad_anomaly_update(&det, 50.0f, &alarm);
    TEST_ASSERT_FALSE(alarm);
}

static void test_update_null_reddeder(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_anomaly_update(NULL, 1.0f, NULL));
    TEST_ASSERT_FALSE(vad_anomaly_is_alarm(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_mse_temel);
    RUN_TEST(test_mse_ayni_vektorde_sifir);
    RUN_TEST(test_mse_olcegi_dikkate_alir);
    RUN_TEST(test_mse_sozlesme_ihlalleri);
    RUN_TEST(test_init_alarmsiz_baslar);
    RUN_TEST(test_init_ters_esikleri_reddeder);
    RUN_TEST(test_init_sifir_sayac_reddeder);
    RUN_TEST(test_tek_sivri_alarm_uretmez);
    RUN_TEST(test_iki_ardisik_sivri_alarm_acar);
    RUN_TEST(test_olu_bant_sayaci_sifirlar);
    RUN_TEST(test_alarm_bantta_kapanmaz);
    RUN_TEST(test_alarm_esik_altinda_kapanir);
    RUN_TEST(test_reset_alarmi_temizler);
    RUN_TEST(test_update_null_reddeder);
    return UNITY_END();
}
