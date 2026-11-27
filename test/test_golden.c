/* test_golden.c - Python ile C arasinda bit duzeyinde esitlik testi.
 *
 * Python'da egitilip nicemlenen model ile C'de kosan cikarim,
 * ayni girdi icin BIREBIR AYNI int8 degerleri uretmek zorundadir.
 * Tek bir bayt tutmazsa asagidakilerden biri ayrismistir:
 *   - yuvarlama kurali (half-away-from-zero vs banker yuvarlamasi)
 *   - zero_point'in ne zaman eklendigi
 *   - ReLU'nun alt siniri (0 mi, out_zp mi)
 *   - agirlik yerlesimi ([out][in] mi [in][out] mu)
 *
 * Bu test, "modelim cihazda da ayni sonucu veriyor" iddiasinin kanitidir.
 */
#include <stdio.h>
#include <string.h>

#include "unity.h"

#include "vad_model.h"
#include "model_data.h"
#include "golden_vectors.h"

static int8_t buf_a[VAD_MODEL_MAX_DIM];
static int8_t buf_b[VAD_MODEL_MAX_DIM];

void setUp(void) {}
void tearDown(void) {}

/* Katmanlari sirayla kosar; ara sonuclar iki statik tampon arasinda
 * gidip gelir (ping-pong). Dinamik bellek yok. */
static vad_status_t run_model(const int8_t *in, int8_t *out)
{
    const int8_t *src = in;
    int8_t       *dst = buf_a;

    for (unsigned i = 0u; i < VAD_MODEL_LAYERS; i++) {
        const vad_status_t st = vad_dense_forward(&vad_m0_layers[i], src, dst);
        if (st != VAD_OK) {
            return st;
        }
        src = dst;
        dst = (dst == buf_a) ? buf_b : buf_a;
    }
    memcpy(out, src, vad_m0_layers[VAD_MODEL_LAYERS - 1u].out_dim);
    return VAD_OK;
}

static void test_golden_vektorler_birebir_esitlesir(void)
{
    int8_t out[GOLDEN_OUT_DIM];

    for (unsigned v = 0u; v < GOLDEN_COUNT; v++) {
        TEST_ASSERT_EQUAL_INT(VAD_OK, run_model(golden_input[v], out));

        for (unsigned i = 0u; i < GOLDEN_OUT_DIM; i++) {
            char msg[72];
            (void)snprintf(msg, sizeof msg,
                           "golden vektor %u, cikis elemani %u", v, i);
            TEST_ASSERT_EQUAL_INT8_MESSAGE(golden_output[v][i], out[i], msg);
        }
    }
}

/* Katman zinciri tutarli mi: her katmanin cikisi bir sonrakinin girisi. */
static void test_katman_boyutlari_zincirleniyor(void)
{
    TEST_ASSERT_EQUAL_UINT16(VAD_MODEL_INPUT_DIM, vad_m0_layers[0].in_dim);

    for (unsigned i = 1u; i < VAD_MODEL_LAYERS; i++) {
        TEST_ASSERT_EQUAL_UINT16(vad_m0_layers[i - 1u].out_dim,
                                 vad_m0_layers[i].in_dim);
    }
    /* Autoencoder: cikis boyutu girise esit olmali. */
    TEST_ASSERT_EQUAL_UINT16(VAD_MODEL_INPUT_DIM,
                             vad_m0_layers[VAD_MODEL_LAYERS - 1u].out_dim);
}

static void test_ara_tamponlar_yeterli(void)
{
    for (unsigned i = 0u; i < VAD_MODEL_LAYERS; i++) {
        TEST_ASSERT_TRUE(vad_m0_layers[i].out_dim <= VAD_MODEL_MAX_DIM);
    }
}

/* Normalizasyon parametreleri: sd'ye bolunecek, sifir olamaz. */
static void test_normalizasyon_parametreleri_gecerli(void)
{
    for (unsigned i = 0u; i < VAD_MODEL_FEATURE_COUNT; i++) {
        TEST_ASSERT_TRUE_MESSAGE(vad_m0_sd[i] > 0.0f, "sd sifir veya negatif");
        TEST_ASSERT_TRUE(vad_model_feature_idx[i] >= 0);
        TEST_ASSERT_TRUE(vad_model_feature_idx[i] < 12);
        (void)vad_m0_mu[i];
    }
    TEST_ASSERT_EQUAL_UINT(VAD_MODEL_INPUT_DIM, VAD_MODEL_FEATURE_COUNT);
}

static void test_nicemleme_olcekleri_pozitif(void)
{
    TEST_ASSERT_TRUE(VAD_MODEL_THRESHOLD > 0.0f);

    for (unsigned i = 0u; i < VAD_MODEL_LAYERS; i++) {
        TEST_ASSERT_TRUE(vad_m0_layers[i].in_q.scale  > 0.0f);
        TEST_ASSERT_TRUE(vad_m0_layers[i].w_q.scale   > 0.0f);
        TEST_ASSERT_TRUE(vad_m0_layers[i].out_q.scale > 0.0f);
    }
}

/* Topluluk tanimi uyelerle tutarli olmali. */
static void test_topluluk_tutarli(void)
{
    TEST_ASSERT_EQUAL_PTR(vad_model_members, vad_model_ensemble.members);
    TEST_ASSERT_EQUAL_UINT8(VAD_MODEL_MEMBERS, vad_model_ensemble.count);
    TEST_ASSERT_TRUE(VAD_MODEL_MEMBERS >= 1);

    for (unsigned m = 0u; m < VAD_MODEL_MEMBERS; m++) {
        const vad_model_bundle_t *b = &vad_model_members[m];
        TEST_ASSERT_EQUAL_UINT8(VAD_MODEL_LAYERS, b->layer_count);
        TEST_ASSERT_EQUAL_UINT16(VAD_MODEL_INPUT_DIM, b->input_dim);
        /* Tum uyeler ayni oznitelik altkumesini kullanir. */
        TEST_ASSERT_EQUAL_PTR(vad_model_feature_idx, b->feature_idx);
        TEST_ASSERT_NOT_NULL(b->layers);
        TEST_ASSERT_NOT_NULL(b->mu);
        TEST_ASSERT_NOT_NULL(b->sd);
        TEST_ASSERT_TRUE(b->in_q.scale  > 0.0f);
        TEST_ASSERT_TRUE(b->out_q.scale > 0.0f);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_topluluk_tutarli);
    RUN_TEST(test_golden_vektorler_birebir_esitlesir);
    RUN_TEST(test_katman_boyutlari_zincirleniyor);
    RUN_TEST(test_ara_tamponlar_yeterli);
    RUN_TEST(test_normalizasyon_parametreleri_gecerli);
    RUN_TEST(test_nicemleme_olcekleri_pozitif);
    return UNITY_END();
}
