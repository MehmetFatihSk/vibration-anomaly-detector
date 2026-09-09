/* test_task_logic.c - Gorev mantiginin host'ta birim testleri.
 *
 * FreeRTOS gorevleri hedefte kosmadan dogrulanamaz. Ama mantiklarinin
 * buyuk kismi isletim sisteminden bagimsiz: jitter takibi, dusen ornek
 * sayimi, kuyruk zirvesi, pencere temposu. Bunlari kuyruk yerine SAHTE
 * bir kuyruk baglayarak burada test ediyoruz.
 *
 * Bu, "kod hic kosmadi" boslugunun kapatilabilir kismidir. Kapanmayan
 * kismi (gercek zamanlama, yigin kullanimi) docs/ icinde acikca yazilidir.
 */
#include "unity.h"
#include "task_logic.h"

/* --- sahte kuyruk --- */
typedef struct {
    vad_sample_t items[8];
    uint16_t     count;
    uint16_t     capacity;
} fake_queue_t;

static bool fq_send(void *ctx, const vad_sample_t *s)
{
    fake_queue_t *q = (fake_queue_t *)ctx;
    if (q->count >= q->capacity) {
        return false;                 /* dolu */
    }
    q->items[q->count++] = *s;
    return true;
}

static uint16_t fq_count(void *ctx) { return ((fake_queue_t *)ctx)->count; }

static fake_queue_t   fq;
static vad_queue_if_t qif;
static vad_stats_t    st;

static const vad_sample_t S = { 10, 20, 30 };

void setUp(void)
{
    fq.count = 0u; fq.capacity = 4u;
    qif.send = fq_send; qif.count = fq_count; qif.ctx = &fq;

    st = (vad_stats_t){0};
    vad_stats_reset_window(&st);
}

void tearDown(void) {}

/* --- kuyruga gonderme --- */

static void test_normal_gonderim(void)
{
    TEST_ASSERT_TRUE(vad_sensor_on_sample(&qif, &st, &S, 1000u, true));
    TEST_ASSERT_EQUAL_UINT16(1u, fq.count);
    TEST_ASSERT_EQUAL_UINT64(1u, st.samples);
    TEST_ASSERT_EQUAL_UINT32(0u, st.dropped);
}

static void test_kuyruk_dolunca_dusurur_ve_sayar(void)
{
    for (unsigned i = 0u; i < 4u; i++) {
        TEST_ASSERT_TRUE(vad_sensor_on_sample(&qif, &st, &S, 1000u + i, i == 0u));
    }
    /* besinci: kuyruk dolu */
    TEST_ASSERT_FALSE(vad_sensor_on_sample(&qif, &st, &S, 5000u, false));

    TEST_ASSERT_EQUAL_UINT32(1u, st.dropped);
    TEST_ASSERT_EQUAL_UINT64(5u, st.samples);   /* okundu ama gonderilemedi */
    TEST_ASSERT_EQUAL_UINT16(4u, fq.count);
}

static void test_kuyruk_zirvesi_izlenir(void)
{
    for (unsigned i = 0u; i < 3u; i++) {
        (void)vad_sensor_on_sample(&qif, &st, &S, 1000u + i, i == 0u);
    }
    TEST_ASSERT_EQUAL_UINT32(3u, st.queue_peak);

    fq.count = 0u;  /* tuketici bosaltti */
    (void)vad_sensor_on_sample(&qif, &st, &S, 4000u, false);
    TEST_ASSERT_EQUAL_UINT32(3u, st.queue_peak);  /* zirve dusmez */
}

/* --- jitter --- */

static void test_ilk_ornek_jitter_kaydetmez(void)
{
    (void)vad_sensor_on_sample(&qif, &st, &S, 1000u, true);
    TEST_ASSERT_EQUAL_UINT32(0u, st.jitter_n);
}

static void test_jitter_min_max_ortalama(void)
{
    (void)vad_sensor_on_sample(&qif, &st, &S, 1000u, true);
    (void)vad_sensor_on_sample(&qif, &st, &S, 2000u, false);  /* 1000 us */
    (void)vad_sensor_on_sample(&qif, &st, &S, 2900u, false);  /*  900 us */
    fq.count = 0u;
    (void)vad_sensor_on_sample(&qif, &st, &S, 4100u, false);  /* 1200 us */

    TEST_ASSERT_EQUAL_UINT32(3u,    st.jitter_n);
    TEST_ASSERT_EQUAL_UINT32(900u,  st.jitter_min_us);
    TEST_ASSERT_EQUAL_UINT32(1200u, st.jitter_max_us);
    TEST_ASSERT_EQUAL_UINT64(3100u, st.jitter_sum_us);
}

/* micros() 32-bit'te ~71.6 dakikada sarar. Isaretsiz cikarma bunu
 * dogru islemeli, yoksa sarma aninda devasa bir jitter raporlanir. */
static void test_zaman_sarmasi_dogru_islenir(void)
{
    (void)vad_sensor_on_sample(&qif, &st, &S, UINT32_MAX - 400u, true);
    (void)vad_sensor_on_sample(&qif, &st, &S, 600u, false);  /* sardi: 1001 us */

    TEST_ASSERT_EQUAL_UINT32(1u,    st.jitter_n);
    TEST_ASSERT_EQUAL_UINT32(1001u, st.jitter_max_us);
}

static void test_pencere_sifirlama(void)
{
    (void)vad_sensor_on_sample(&qif, &st, &S, 1000u, true);
    (void)vad_sensor_on_sample(&qif, &st, &S, 2000u, false);
    TEST_ASSERT_EQUAL_UINT32(1u, st.jitter_n);

    vad_stats_reset_window(&st);
    TEST_ASSERT_EQUAL_UINT32(0u,          st.jitter_n);
    TEST_ASSERT_EQUAL_UINT64(0u,          st.jitter_sum_us);
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX,  st.jitter_min_us);
    /* omur boyu sayaclar KORUNUR */
    TEST_ASSERT_EQUAL_UINT64(2u, st.samples);
}

static void test_null_guvenli(void)
{
    TEST_ASSERT_FALSE(vad_sensor_on_sample(NULL, &st, &S, 0u, true));
    TEST_ASSERT_FALSE(vad_sensor_on_sample(&qif, NULL, &S, 0u, true));
    TEST_ASSERT_FALSE(vad_sensor_on_sample(&qif, &st, NULL, 0u, true));
}

/* --- pencere temposu --- */

static void test_tampon_dolmadan_pencere_uretilmez(void)
{
    vad_cadence_t c;
    vad_cadence_reset(&c);
    for (unsigned i = 0u; i < 500u; i++) {
        TEST_ASSERT_FALSE(vad_cadence_on_sample(&c, false, 128u));
    }
    TEST_ASSERT_EQUAL_UINT32(0u, c.window_index);
}

static void test_her_hop_ornekte_bir_pencere(void)
{
    vad_cadence_t c;
    vad_cadence_reset(&c);

    unsigned windows = 0u;
    for (unsigned i = 0u; i < 128u * 4u; i++) {
        if (vad_cadence_on_sample(&c, true, 128u)) { windows++; }
    }
    TEST_ASSERT_EQUAL_UINT(4u, windows);
    TEST_ASSERT_EQUAL_UINT32(4u, c.window_index);
}

static void test_gecersiz_hop_reddedilir(void)
{
    vad_cadence_t c;
    vad_cadence_reset(&c);
    TEST_ASSERT_FALSE(vad_cadence_on_sample(&c, true, 0u));
    TEST_ASSERT_FALSE(vad_cadence_on_sample(NULL, true, 128u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_normal_gonderim);
    RUN_TEST(test_kuyruk_dolunca_dusurur_ve_sayar);
    RUN_TEST(test_kuyruk_zirvesi_izlenir);
    RUN_TEST(test_ilk_ornek_jitter_kaydetmez);
    RUN_TEST(test_jitter_min_max_ortalama);
    RUN_TEST(test_zaman_sarmasi_dogru_islenir);
    RUN_TEST(test_pencere_sifirlama);
    RUN_TEST(test_null_guvenli);
    RUN_TEST(test_tampon_dolmadan_pencere_uretilmez);
    RUN_TEST(test_her_hop_ornekte_bir_pencere);
    RUN_TEST(test_gecersiz_hop_reddedilir);
    return UNITY_END();
}
