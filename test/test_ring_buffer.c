/* test_ring_buffer.c - vad_ring_buffer API sozlesmesinin birim testleri.
 * Bu testler implementasyondan ONCE yazildi; Asama 0'da hepsinin
 * basarisiz olmasi beklenir (KIRMIZI). */
#include "unity.h"
#include "vad_ring_buffer.h"

#define CAP 4u

static vad_sample_t     storage[CAP];
static vad_ring_buffer_t rb;

/* Okunabilirlik icin: i degerinden deterministik bir ornek uretir. */
static vad_sample_t mk(int v)
{
    vad_sample_t s;
    s.x = (int16_t)v;
    s.y = (int16_t)(v + 100);
    s.z = (int16_t)(v + 200);
    return s;
}

static void assert_sample_equal(vad_sample_t expected, vad_sample_t actual)
{
    TEST_ASSERT_EQUAL_INT16(expected.x, actual.x);
    TEST_ASSERT_EQUAL_INT16(expected.y, actual.y);
    TEST_ASSERT_EQUAL_INT16(expected.z, actual.z);
}

void setUp(void)
{
    (void)vad_rb_init(&rb, storage, CAP);
}

void tearDown(void) {}

/* --- init --- */

static void test_init_bos_durum_kurar(void)
{
    TEST_ASSERT_EQUAL_UINT16(0u,  vad_rb_count(&rb));
    TEST_ASSERT_EQUAL_UINT16(CAP, vad_rb_capacity(&rb));
    TEST_ASSERT_FALSE(vad_rb_is_full(&rb));
}

static void test_init_null_storage_reddeder(void)
{
    vad_ring_buffer_t local;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_NULL, vad_rb_init(&local, NULL, CAP));
}

static void test_init_sifir_kapasite_reddeder(void)
{
    vad_ring_buffer_t local;
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_rb_init(&local, storage, 0u));
}

/* --- push / count --- */

static void test_push_sayaci_artirir(void)
{
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_push(&rb, mk(1)));
    TEST_ASSERT_EQUAL_UINT16(1u, vad_rb_count(&rb));

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_push(&rb, mk(2)));
    TEST_ASSERT_EQUAL_UINT16(2u, vad_rb_count(&rb));
}

static void test_sayac_kapasitede_doyar(void)
{
    for (int i = 0; i < 10; i++) {
        TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_push(&rb, mk(i)));
    }
    TEST_ASSERT_EQUAL_UINT16(CAP, vad_rb_count(&rb));
    TEST_ASSERT_TRUE(vad_rb_is_full(&rb));
}

/* --- peek: index 0 == en eski --- */

static void test_peek_en_eskiden_baslar(void)
{
    vad_sample_t out;
    vad_rb_push(&rb, mk(10));
    vad_rb_push(&rb, mk(20));

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_peek(&rb, 0u, &out));
    assert_sample_equal(mk(10), out);

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_peek(&rb, 1u, &out));
    assert_sample_equal(mk(20), out);
}

static void test_peek_sinir_disi_index_reddeder(void)
{
    vad_sample_t out;
    vad_rb_push(&rb, mk(1));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_PARAM, vad_rb_peek(&rb, 1u, &out));
}

static void test_dolunca_en_eskinin_uzerine_yazar(void)
{
    vad_sample_t out;
    for (int i = 0; i < 6; i++) { /* CAP=4, yani 0 ve 1 dusmeli */
        vad_rb_push(&rb, mk(i));
    }
    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_peek(&rb, 0u, &out));
    assert_sample_equal(mk(2), out); /* en eski artik 2 */

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_peek(&rb, 3u, &out));
    assert_sample_equal(mk(5), out); /* en yeni 5 */
}

/* --- copy_window: halkayi duzlestirme --- */

static void test_copy_window_en_yeni_n_ornegi_sirayla_verir(void)
{
    vad_sample_t win[CAP];
    for (int i = 0; i < 6; i++) { vad_rb_push(&rb, mk(i)); }

    TEST_ASSERT_EQUAL_INT(VAD_OK, vad_rb_copy_window(&rb, win, 3u));
    assert_sample_equal(mk(3), win[0]);
    assert_sample_equal(mk(4), win[1]);
    assert_sample_equal(mk(5), win[2]);
}

static void test_copy_window_yetersiz_veride_underflow(void)
{
    vad_sample_t win[CAP];
    vad_rb_push(&rb, mk(1));
    TEST_ASSERT_EQUAL_INT(VAD_ERR_UNDERFLOW, vad_rb_copy_window(&rb, win, 2u));
}

/* --- reset --- */

static void test_reset_icerigi_temizler(void)
{
    vad_rb_push(&rb, mk(1));
    vad_rb_push(&rb, mk(2));
    vad_rb_reset(&rb);

    TEST_ASSERT_EQUAL_UINT16(0u, vad_rb_count(&rb));
    TEST_ASSERT_FALSE(vad_rb_is_full(&rb));
    TEST_ASSERT_EQUAL_UINT16(CAP, vad_rb_capacity(&rb)); /* kapasite korunur */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_bos_durum_kurar);
    RUN_TEST(test_init_null_storage_reddeder);
    RUN_TEST(test_init_sifir_kapasite_reddeder);
    RUN_TEST(test_push_sayaci_artirir);
    RUN_TEST(test_sayac_kapasitede_doyar);
    RUN_TEST(test_peek_en_eskiden_baslar);
    RUN_TEST(test_peek_sinir_disi_index_reddeder);
    RUN_TEST(test_dolunca_en_eskinin_uzerine_yazar);
    RUN_TEST(test_copy_window_en_yeni_n_ornegi_sirayla_verir);
    RUN_TEST(test_copy_window_yetersiz_veride_underflow);
    RUN_TEST(test_reset_icerigi_temizler);
    return UNITY_END();
}
