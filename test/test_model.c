/* test_model.c - INT8 dense katman cekirdeginin birim testleri.
 * Tum beklenen degerler elle hesaplanmistir (yorumlarda adim adim). */
#include "unity.h"
#include "vad_model.h"

static const vad_quant_params_t Q_UNIT = { 1.0f, 0 };

/* in_dim=2, out_dim=1, tum olcekler 1, tum zero_point 0.
 * w = [2, 3], bias = [1] */
static const int8_t  W_SIMPLE[2]  = { 2, 3 };
static const int32_t B_SIMPLE[1]  = { 1 };

static vad_dense_layer_t layer;
static int8_t            out[4];

void setUp(void)
{
    layer.weights = W_SIMPLE;
    layer.bias    = B_SIMPLE;
    layer.in_dim  = 2u;
    layer.out_dim = 1u;
    layer.in_q    = Q_UNIT;
    layer.w_q     = Q_UNIT;
    layer.out_q   = Q_UNIT;
    layer.relu    = false;

    for (unsigned i = 0u; i < 4u; i++) { out[i] = 99; }
}

void tearDown(void) {}

/* acc = 1 + (4*2) + (5*3) = 24 ; M = 1 ; out = 24 */
static void test_temel_carp_topla(void)
{
    const int8_t in[2] = { 4, 5 };
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(24, out[0]);
}

/* zero_point'ler cikarildiktan sonra ayni gercek degerler kalmali:
 * in_zp=-10 -> in=[-6,-5] gercekte [4,5]
 * w_zp=5    -> w =[7,8]   gercekte [2,3]
 * acc = 1 + 4*2 + 5*3 = 24 */
static void test_zero_point_dogru_cikariliyor(void)
{
    static const int8_t w_shifted[2] = { 7, 8 };
    const int8_t in[2] = { -6, -5 };

    layer.weights = w_shifted;
    layer.in_q.zero_point = -10;
    layer.w_q.zero_point  = 5;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(24, out[0]);
}

/* M = (0.5 * 0.5) / 0.5 = 0.5 ; out = round(24 * 0.5) = 12 */
static void test_yeniden_olcekleme(void)
{
    const int8_t in[2] = { 4, 5 };
    layer.in_q.scale  = 0.5f;
    layer.w_q.scale   = 0.5f;
    layer.out_q.scale = 0.5f;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(12, out[0]);
}

/* Cikis zero_point'i sonuca eklenmeli: 24 + 10 = 34 */
static void test_cikis_zero_point_eklenir(void)
{
    const int8_t in[2] = { 4, 5 };
    layer.out_q.zero_point = 10;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(34, out[0]);
}

/* acc = 1 + 100*2 + 100*3 = 501 -> int8 tasar -> 127 */
static void test_doygunluk(void)
{
    const int8_t in[2] = { 100, 100 };
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(127, out[0]);
}

/* --- ReLU: alt sinir 0 DEGIL out_zp'dir --- */

/* w=[-2,-3], bias=0 ; in=[4,5] -> acc = -8 - 15 = -23 */
static const int8_t  W_NEG[2] = { -2, -3 };
static const int32_t B_ZERO[1] = { 0 };

static void test_relu_kapaliyken_negatif_gecer(void)
{
    const int8_t in[2] = { 4, 5 };
    layer.weights = W_NEG;
    layer.bias    = B_ZERO;
    layer.relu    = false;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(-23, out[0]);
}

static void test_relu_acikken_zero_pointe_kirpar(void)
{
    const int8_t in[2] = { 4, 5 };
    layer.weights = W_NEG;
    layer.bias    = B_ZERO;
    layer.relu    = true;
    layer.out_q.zero_point = 10; /* nicemlenmis alanda "0.0" burasi */

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(10, out[0]); /* 0 degil, out_zp */
}

static void test_relu_pozitif_degeri_bozmaz(void)
{
    const int8_t in[2] = { 4, 5 };
    layer.relu = true;
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8(24, out[0]);
}

/* --- cok cikisli: satir bazli agirlik yerlesimi dogrulanir ---
 * in_dim=2, out_dim=3
 * w = [ [1,0], [0,1], [1,1] ] -> duz dizi: 1,0, 0,1, 1,1
 * bias = [0, 0, 0] ; in = [7, 9]
 * out = [7, 9, 16] */
static void test_satir_bazli_agirlik_yerlesimi(void)
{
    static const int8_t  w[6] = { 1, 0,  0, 1,  1, 1 };
    static const int32_t b[3] = { 0, 0, 0 };
    const int8_t in[2] = { 7, 9 };

    layer.weights = w;
    layer.bias    = b;
    layer.out_dim = 3u;

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dense_forward(&layer, in, out));
    TEST_ASSERT_EQUAL_INT8( 7, out[0]);
    TEST_ASSERT_EQUAL_INT8( 9, out[1]);
    TEST_ASSERT_EQUAL_INT8(16, out[2]);
}

/* --- sozlesme ihlalleri --- */

static void test_null_reddeder(void)
{
    const int8_t in[2] = { 4, 5 };
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_dense_forward(NULL, in, out));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_dense_forward(&layer, NULL, out));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_dense_forward(&layer, in, NULL));

    layer.weights = NULL;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_dense_forward(&layer, in, out));
}

static void test_gecersiz_parametre_reddeder(void)
{
    const int8_t in[2] = { 4, 5 };

    layer.in_dim = 0u;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_dense_forward(&layer, in, out));

    layer.in_dim = 2u;
    layer.out_q.scale = 0.0f;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_dense_forward(&layer, in, out));

    TEST_ASSERT_EQUAL_INT8(99, out[0]); /* hata halinde output'a dokunulmaz */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_temel_carp_topla);
    RUN_TEST(test_zero_point_dogru_cikariliyor);
    RUN_TEST(test_yeniden_olcekleme);
    RUN_TEST(test_cikis_zero_point_eklenir);
    RUN_TEST(test_doygunluk);
    RUN_TEST(test_relu_kapaliyken_negatif_gecer);
    RUN_TEST(test_relu_acikken_zero_pointe_kirpar);
    RUN_TEST(test_relu_pozitif_degeri_bozmaz);
    RUN_TEST(test_satir_bazli_agirlik_yerlesimi);
    RUN_TEST(test_null_reddeder);
    RUN_TEST(test_gecersiz_parametre_reddeder);
    return UNITY_END();
}
