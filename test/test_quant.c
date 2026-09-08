/* test_quant.c - INT8 affine nicemleme sozlesmesinin birim testleri.
 * Beklenen degerler elle hesaplanmistir. */
#include "unity.h"
#include "vad_quant.h"

#include <math.h>

#define EPS 1e-6f

/* scale=1, zero_point=0 -> q, x'in dogrudan yuvarlanmisidir */
static const vad_quant_params_t UNIT = { 1.0f, 0 };

void setUp(void) {}
void tearDown(void) {}

/* --- yuvarlama: "half away from zero" (banker yuvarlamasi DEGIL) --- */

static void test_yuvarlama_yarim_sifirdan_uzaga(void)
{
    TEST_ASSERT_EQUAL_INT8( 1, vad_quantize_scalar( 0.5f, UNIT));
    TEST_ASSERT_EQUAL_INT8(-1, vad_quantize_scalar(-0.5f, UNIT));
    /* NumPy'nin np.round'u burada 2 verirdi; biz 3 istiyoruz. */
    TEST_ASSERT_EQUAL_INT8( 3, vad_quantize_scalar( 2.5f, UNIT));
    TEST_ASSERT_EQUAL_INT8(-3, vad_quantize_scalar(-2.5f, UNIT));
    TEST_ASSERT_EQUAL_INT8( 2, vad_quantize_scalar( 1.5f, UNIT));
}

static void test_yuvarlama_normal_durumlar(void)
{
    TEST_ASSERT_EQUAL_INT8( 1, vad_quantize_scalar( 1.4f, UNIT));
    TEST_ASSERT_EQUAL_INT8( 2, vad_quantize_scalar( 1.6f, UNIT));
    TEST_ASSERT_EQUAL_INT8( 0, vad_quantize_scalar( 0.0f, UNIT));
    TEST_ASSERT_EQUAL_INT8( 0, vad_quantize_scalar( 0.4f, UNIT));
}

/* --- doygunluk: int8 sinirlarinin disina tasmaz --- */

static void test_doygunluk(void)
{
    TEST_ASSERT_EQUAL_INT8( 127, vad_quantize_scalar( 1000.0f, UNIT));
    TEST_ASSERT_EQUAL_INT8(-128, vad_quantize_scalar(-1000.0f, UNIT));
    TEST_ASSERT_EQUAL_INT8( 127, vad_quantize_scalar( 127.4f,  UNIT));
    TEST_ASSERT_EQUAL_INT8(-128, vad_quantize_scalar(-128.4f,  UNIT));
}

/* --- scale ve zero_point birlikte ---
 * scale=0.5, zp=-10:  x=1.0 -> 1.0/0.5=2 -> 2+(-10) = -8 */
static void test_scale_ve_zero_point(void)
{
    const vad_quant_params_t p = { 0.5f, -10 };
    TEST_ASSERT_EQUAL_INT8( -8, vad_quantize_scalar(1.0f,  p));
    TEST_ASSERT_EQUAL_INT8(-10, vad_quantize_scalar(0.0f,  p));
    TEST_ASSERT_EQUAL_INT8(-12, vad_quantize_scalar(-1.0f, p));
}

/* --- dequantize: x = scale * (q - zero_point) --- */

static void test_dequantize(void)
{
    const vad_quant_params_t p = { 0.5f, -10 };
    TEST_ASSERT_FLOAT_WITHIN(EPS,  1.0f, vad_dequantize_scalar( -8, p));
    TEST_ASSERT_FLOAT_WITHIN(EPS,  0.0f, vad_dequantize_scalar(-10, p));
    TEST_ASSERT_FLOAT_WITHIN(EPS, -1.0f, vad_dequantize_scalar(-12, p));
}

/* --- gidis-donus hatasi scale/2'yi asmamali --- */

static void test_gidis_donus_hatasi_sinirli(void)
{
    const vad_quant_params_t p = { 0.25f, 0 };
    const float inputs[] = { 0.0f, 0.1f, -0.1f, 3.3f, -3.3f, 7.9f };

    for (unsigned i = 0u; i < (sizeof(inputs) / sizeof(inputs[0])); i++) {
        const int8_t q  = vad_quantize_scalar(inputs[i], p);
        const float  rt = vad_dequantize_scalar(q, p);
        TEST_ASSERT_FLOAT_WITHIN(p.scale * 0.5f + EPS, inputs[i], rt);
    }
}

/* --- ozel float degerleri: tanimsiz davranis uretmemeli --- */

static void test_nan_zero_point_dondurur(void)
{
    const vad_quant_params_t p = { 0.5f, -10 };
    TEST_ASSERT_EQUAL_INT8(-10, vad_quantize_scalar(NAN, p));
}

static void test_sonsuz_doygunluga_gider(void)
{
    TEST_ASSERT_EQUAL_INT8( 127, vad_quantize_scalar( INFINITY, UNIT));
    TEST_ASSERT_EQUAL_INT8(-128, vad_quantize_scalar(-INFINITY, UNIT));
}

static void test_gecersiz_scale_zero_point_dondurur(void)
{
    const vad_quant_params_t bad = { 0.0f, 5 };
    TEST_ASSERT_EQUAL_INT8(5, vad_quantize_scalar(3.0f, bad));
}

/* --- dizi surumleri --- */

static void test_dizi_nicemleme(void)
{
    const float  src[3] = { 0.5f, -0.5f, 2.5f };
    int8_t       dst[3] = { 0, 0, 0 };

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_quantize_array(src, dst, 3u, UNIT));
    TEST_ASSERT_EQUAL_INT8( 1, dst[0]);
    TEST_ASSERT_EQUAL_INT8(-1, dst[1]);
    TEST_ASSERT_EQUAL_INT8( 3, dst[2]);
}

static void test_dizi_geri_donusum(void)
{
    const int8_t src[2] = { -8, -12 };
    float        dst[2] = { 0.0f, 0.0f };
    const vad_quant_params_t p = { 0.5f, -10 };

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_dequantize_array(src, dst, 2u, p));
    TEST_ASSERT_FLOAT_WITHIN(EPS,  1.0f, dst[0]);
    TEST_ASSERT_FLOAT_WITHIN(EPS, -1.0f, dst[1]);
}

static void test_dizi_sozlesme_ihlalleri(void)
{
    const float  src[2] = { 1.0f, 2.0f };
    int8_t       dst[2] = { 9, 9 };
    const vad_quant_params_t bad = { -1.0f, 0 };

    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,  vad_quantize_array(NULL, dst, 2u, UNIT));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL,  vad_quantize_array(src, NULL, 2u, UNIT));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_quantize_array(src, dst, 0u, UNIT));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_quantize_array(src, dst, 2u, bad));

    TEST_ASSERT_EQUAL_INT8(9, dst[0]); /* hata halinde dst'ye dokunulmaz */
    TEST_ASSERT_EQUAL_INT8(9, dst[1]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_yuvarlama_yarim_sifirdan_uzaga);
    RUN_TEST(test_yuvarlama_normal_durumlar);
    RUN_TEST(test_doygunluk);
    RUN_TEST(test_scale_ve_zero_point);
    RUN_TEST(test_dequantize);
    RUN_TEST(test_gidis_donus_hatasi_sinirli);
    RUN_TEST(test_nan_zero_point_dondurur);
    RUN_TEST(test_sonsuz_doygunluga_gider);
    RUN_TEST(test_gecersiz_scale_zero_point_dondurur);
    RUN_TEST(test_dizi_nicemleme);
    RUN_TEST(test_dizi_geri_donusum);
    RUN_TEST(test_dizi_sozlesme_ihlalleri);
    return UNITY_END();
}
