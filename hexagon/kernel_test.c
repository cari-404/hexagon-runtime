/*
 * Host-side numeric test for the DSP matvec kernels.
 *
 * Build/run with `make test` (uses a normal host C compiler, no Hexagon SDK).
 */

#include <stdio.h>
#include <string.h>

#include "chat_runtime_hexagon_kernels.h"

static int failures = 0;

static float chat_absf(float v) {
    return v < 0.0f ? -v : v;
}

static void expect_close(const char *what, float got, float want) {
    float d = chat_absf(got - want);
    if (d > 1e-5f) {
        printf("FAIL %-28s got %.7f want %.7f\n", what, (double)got, (double)want);
        ++failures;
    } else {
        printf("ok   %-28s %.7f\n", what, (double)got);
    }
}

static void test_q4_nibble_order(void) {
    /* One row, one block. byte0 = 0x01 -> -7, -8; other bytes 0x88 -> 0. */
    uint8_t qs[16];
    memset(qs, 0x88, sizeof(qs));
    qs[0] = 0x01;
    float scales[1] = {1.0f};
    float x[32] = {0};
    x[0] = 1.0f;  /* low nibble 1 -> (1 - 8) = -7 */
    x[1] = 10.0f; /* high nibble 0 -> (0 - 8) = -8 */
    float out[1] = {0};
    chat_matvec_q4(qs, scales, x, out, 1, 32);
    expect_close("q4 nibble order", out[0], -87.0f);
}

static void test_q4_block_scales(void) {
    /* Two blocks: 32 values of code 10 (=2.0), per-block scales 1 and 2. */
    uint8_t qs[32];
    memset(qs, 0xAA, sizeof(qs));
    float scales[2] = {1.0f, 2.0f};
    float x[64];
    for (int i = 0; i < 64; ++i) x[i] = 1.0f;
    float out[1] = {0};
    chat_matvec_q4(qs, scales, x, out, 1, 64);
    expect_close("q4 block scales", out[0], 192.0f);
}

static void test_q4_rows(void) {
    /* row0 = code 10 everywhere, row1 = code 8 everywhere (=0). */
    uint8_t qs[32];
    memset(qs, 0xAA, 16);
    memset(qs + 16, 0x88, 16);
    float scales[2] = {0.5f, 1.0f};
    float x[32];
    for (int i = 0; i < 32; ++i) x[i] = 1.0f;
    float out[2] = {0, 0};
    chat_matvec_q4(qs, scales, x, out, 2, 32);
    expect_close("q4 row0", out[0], 32.0f);
    expect_close("q4 row1", out[1], 0.0f);
}

static void test_i16_pack(void) {
    /* values 3 and 4; x = {2, 3}; scale 0.5 */
    uint8_t packed[4] = {0x03, 0x00, 0x04, 0x00};
    float scales[1] = {0.5f};
    float x[2] = {2.0f, 3.0f};
    float out[1] = {0};
    chat_matvec_i16(packed, scales, 1, x, out, 1, 2);
    expect_close("i16 basic", out[0], 9.0f);
}

static void test_i16_negative(void) {
    /* values -2 (0xFFFE) and 5; x = {3, 2}; scale 1.0 */
    uint8_t packed[4] = {0xFE, 0xFF, 0x05, 0x00};
    float scales[1] = {1.0f};
    float x[2] = {3.0f, 2.0f};
    float out[1] = {0};
    chat_matvec_i16(packed, scales, 1, x, out, 1, 2);
    expect_close("i16 negative", out[0], 4.0f);
}

static void test_i16_row_scales(void) {
    /* n=2, k=1: values 1 and 2, per-row scales 10 and 100. */
    uint8_t packed[4] = {0x01, 0x00, 0x02, 0x00};
    float scales[2] = {10.0f, 100.0f};
    float x[1] = {1.0f};
    float out[2] = {0, 0};
    chat_matvec_i16(packed, scales, 2, x, out, 2, 1);
    expect_close("i16 row scale 0", out[0], 10.0f);
    expect_close("i16 row scale 1", out[1], 200.0f);
}

int main(void) {
    test_q4_nibble_order();
    test_q4_block_scales();
    test_q4_rows();
    test_i16_pack();
    test_i16_negative();
    test_i16_row_scales();

    if (failures != 0) {
        printf("\n%d FAILURE(S)\n", failures);
        return 1;
    }
    printf("\nall kernel tests passed\n");
    return 0;
}
