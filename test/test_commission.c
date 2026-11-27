/* test_commission.c - Devreye alma (makineye ozel esik ogrenme) testleri.
 *
 * Test edilen davranislar:
 *   1. Esigin makinenin kendi tepe hatasindan turetilmesi
 *   2. Arizali bir makinede devreye almanin reddedilmesi
 */
#include "unity.h"
#include "vad_commission.h"

#include <math.h>

#define CEILING 10.0f

static vad_commission_t c;

static vad_commission_config_t cfg(uint16_t n, float margin, float ceiling)
{
    vad_commission_config_t k = { n, margin, ceiling };
    return k;
}

void setUp(void)
{
    const vad_commission_config_t k = cfg(4u, 1.5f, CEILING);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_commission_init(&c, &k));
}

void tearDown(void) {}

/* --- yapilandirma dogrulamasi --- */

static void test_init_gecersiz_yapilandirmayi_reddeder(void)
{
    vad_commission_t local;

    const vad_commission_config_t sifir_pencere = cfg(0u, 1.5f, CEILING);
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_commission_init(&local, &sifir_pencere));

    /* margin 1'den kucuk: esik, gorulen tepenin altinda kalir */
    const vad_commission_config_t kucuk_margin = cfg(4u, 0.9f, CEILING);
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_commission_init(&local, &kucuk_margin));

    const vad_commission_config_t sifir_tavan = cfg(4u, 1.5f, 0.0f);
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_commission_init(&local, &sifir_tavan));

    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_commission_init(NULL, &sifir_tavan));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_commission_init(&local, NULL));
}

/* --- normal ogrenme --- */

static void test_ogrenme_bitene_kadar_toplamaya_devam_eder(void)
{
    for (unsigned i = 0u; i < 3u; i++) {
        TEST_ASSERT_EQUAL_INT(VAD_OK, vad_commission_update(&c, 1.0f));
        TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_COLLECTING, vad_commission_state(&c));
    }
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_commission_update(&c, 1.0f)); /* 4. */
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_DONE, vad_commission_state(&c));
}

/* esik = gorulen TEPE hata x margin; ortalama degil */
static void test_esik_tepe_hatadan_turetilir(void)
{
    vad_commission_update(&c, 0.5f);
    vad_commission_update(&c, 2.0f);   /* tepe */
    vad_commission_update(&c, 0.1f);
    vad_commission_update(&c, 0.3f);

    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_DONE, vad_commission_state(&c));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, vad_commission_threshold(&c, 99.0f));
}

/* Ogrenme tamamlandiktan sonra gelen pencereler esigi degistirmez. */
static void test_ogrenme_bittikten_sonra_degismez(void)
{
    for (unsigned i = 0u; i < 4u; i++) { vad_commission_update(&c, 1.0f); }
    const float before = vad_commission_threshold(&c, 0.0f);

    vad_commission_update(&c, 100.0f);
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_DONE, vad_commission_state(&c));
    TEST_ASSERT_EQUAL_FLOAT(before, vad_commission_threshold(&c, 0.0f));
}

/* --- reddetme durumlari --- */

/* Arizali makinede devreye alma: esik tavani asar ve reddedilir. */
static void test_arizali_makinede_devreye_alma_reddedilir(void)
{
    for (unsigned i = 0u; i < 4u; i++) {
        vad_commission_update(&c, 8.0f);   /* 8.0 x 1.5 = 12.0 > 10.0 tavan */
    }
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(&c));
}

static void test_sifir_hata_reddedilir(void)
{
    for (unsigned i = 0u; i < 4u; i++) { vad_commission_update(&c, 0.0f); }
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(&c));
}

static void test_sonsuz_veya_nan_reddedilir(void)
{
    vad_commission_update(&c, 1.0f);
    vad_commission_update(&c, NAN);
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(&c));

    vad_commission_t d;
    const vad_commission_config_t k = cfg(4u, 1.5f, CEILING);
    vad_commission_init(&d, &k);
    vad_commission_update(&d, INFINITY);
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(&d));
}

/* --- yedek esik --- */

/* Ogrenme tamamlanmadan ve reddedildiginde fabrika esigi dondurulur. */
static void test_ogrenme_bitmeden_fabrika_esigi_dondurulur(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.54f, vad_commission_threshold(&c, 0.54f));

    vad_commission_update(&c, 1.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.54f, vad_commission_threshold(&c, 0.54f));
}

static void test_reddedilince_fabrika_esigi_dondurulur(void)
{
    for (unsigned i = 0u; i < 4u; i++) { vad_commission_update(&c, 8.0f); }
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(&c));
    TEST_ASSERT_EQUAL_FLOAT(0.54f, vad_commission_threshold(&c, 0.54f));
}

static void test_null_guvenli(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_commission_update(NULL, 1.0f));
    TEST_ASSERT_EQUAL_INT(VAD_COMMISSION_REJECTED, vad_commission_state(NULL));
    TEST_ASSERT_EQUAL_FLOAT(0.54f, vad_commission_threshold(NULL, 0.54f));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_gecersiz_yapilandirmayi_reddeder);
    RUN_TEST(test_ogrenme_bitene_kadar_toplamaya_devam_eder);
    RUN_TEST(test_esik_tepe_hatadan_turetilir);
    RUN_TEST(test_ogrenme_bittikten_sonra_degismez);
    RUN_TEST(test_arizali_makinede_devreye_alma_reddedilir);
    RUN_TEST(test_sifir_hata_reddedilir);
    RUN_TEST(test_sonsuz_veya_nan_reddedilir);
    RUN_TEST(test_ogrenme_bitmeden_fabrika_esigi_dondurulur);
    RUN_TEST(test_reddedilince_fabrika_esigi_dondurulur);
    RUN_TEST(test_null_guvenli);
    return UNITY_END();
}
