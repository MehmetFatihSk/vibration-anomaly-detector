/* test_features.c - vad_features sozlesmesinin birim testleri.
 * Beklenen degerler elle hesaplanmistir; implementasyondan turetilmemistir. */
#include "unity.h"
#include "vad_features.h"

#define N 4u
#define EPS 0.0005f

static vad_sample_t win[N];
static float        out[VAD_FEATURE_COUNT];

static void set_axis_x(int16_t a, int16_t b, int16_t c, int16_t d)
{
    win[0].x = a; win[1].x = b; win[2].x = c; win[3].x = d;
}

void setUp(void)
{
    for (uint16_t i = 0u; i < N; i++) {
        win[i].x = 0; win[i].y = 0; win[i].z = 0;
    }
    for (uint16_t i = 0u; i < VAD_FEATURE_COUNT; i++) {
        out[i] = -1.0f; /* dokunulmadigini anlamak icin nobetci deger */
    }
}

void tearDown(void) {}

/* --- sozlesme ihlalleri --- */

static void test_null_window_reddeder(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_features_extract(NULL, N, out, VAD_FEATURE_COUNT));
}

static void test_null_out_reddeder(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_features_extract(win, N, NULL, VAD_FEATURE_COUNT));
}

static void test_kisa_pencere_reddeder(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_features_extract(win, 1u, out, VAD_FEATURE_COUNT));
}

static void test_kucuk_cikti_dizisi_reddeder(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_features_extract(win, N, out, VAD_FEATURE_COUNT - 1u));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, out[0]); /* hata halinde out'a dokunulmaz */
}

/* --- sabit sinyal: enerji var, degisim yok --- */

static void test_sabit_sinyal(void)
{
    set_axis_x(50, 50, 50, 50);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));

    TEST_ASSERT_FLOAT_WITHIN(EPS, 50.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,  0.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_P2P)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,  0.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_CREST)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,  0.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_ZCR)]);
}

/* --- kare dalga: +100,-100,+100,-100 ---
 * ortalama 0 | rms 100 | p2p 200 | crest (200/2)/100 = 1.0 | zcr 3/3 = 1.0 */
static void test_kare_dalga(void)
{
    set_axis_x(100, -100, 100, -100);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));

    TEST_ASSERT_FLOAT_WITHIN(EPS, 100.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 200.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_P2P)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,   1.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_CREST)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,   1.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_ZCR)]);
}

/* --- rampa: -2,-1,1,2 ---
 * ortalama 0 | rms sqrt(2.5)=1.581139 | p2p 4 | crest 2/1.581139=1.264911
 * zcr: yalnizca (-1 -> 1) gecisi var => 1/3 = 0.333333 */
static void test_rampa(void)
{
    set_axis_x(-2, -1, 1, 2);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));

    TEST_ASSERT_FLOAT_WITHIN(EPS, 1.581139f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 4.000000f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_P2P)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 1.264911f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_CREST)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.333333f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_ZCR)]);
}

/* --- zcr sifir seviyesini degil ORTALAMAYI referans alir ---
 * 1000,1002,1000,1002: hicbiri sifiri kesmez ama ortalama 1001
 * etrafinda her adimda taraf degistirir => zcr = 1.0 */
static void test_zcr_ortalama_etrafinda_hesaplanir(void)
{
    set_axis_x(1000, 1002, 1000, 1002);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));
    TEST_ASSERT_FLOAT_WITHIN(EPS, 1.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_ZCR)]);
}

/* --- rms 0 iken crest sifira bolunmemeli --- */

static void test_sifir_sinyalde_crest_sifir(void)
{
    set_axis_x(0, 0, 0, 0);
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_CREST)]);
}

/* --- eksenler birbirine karismaz --- */

static void test_eksenler_bagimsiz_hesaplanir(void)
{
    win[0].x = 100; win[1].x = -100; win[2].x = 100; win[3].x = -100; /* rms 100 */
    win[0].y = 50;  win[1].y = 50;   win[2].y = 50;  win[3].y = 50;   /* rms 50  */
    win[0].z = 10;  win[1].z = -10;  win[2].z = 10;  win[3].z = -10;  /* rms 10  */

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_features_extract(win, N, out, VAD_FEATURE_COUNT));

    TEST_ASSERT_FLOAT_WITHIN(EPS, 100.0f, out[VAD_FEATURE_INDEX(0u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,  50.0f, out[VAD_FEATURE_INDEX(1u, VAD_FEAT_RMS)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS,  10.0f, out[VAD_FEATURE_INDEX(2u, VAD_FEAT_RMS)]);

    /* y sabit oldugu icin p2p ve zcr sifir kalmali */
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.0f, out[VAD_FEATURE_INDEX(1u, VAD_FEAT_P2P)]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, 0.0f, out[VAD_FEATURE_INDEX(1u, VAD_FEAT_ZCR)]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_null_window_reddeder);
    RUN_TEST(test_null_out_reddeder);
    RUN_TEST(test_kisa_pencere_reddeder);
    RUN_TEST(test_kucuk_cikti_dizisi_reddeder);
    RUN_TEST(test_sabit_sinyal);
    RUN_TEST(test_kare_dalga);
    RUN_TEST(test_rampa);
    RUN_TEST(test_zcr_ortalama_etrafinda_hesaplanir);
    RUN_TEST(test_sifir_sinyalde_crest_sifir);
    RUN_TEST(test_eksenler_bagimsiz_hesaplanir);
    return UNITY_END();
}
