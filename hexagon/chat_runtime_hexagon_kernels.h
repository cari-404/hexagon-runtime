/*
 * DSP-side matvec kernels for the chat_runtime Hexagon skeleton.
 *
 * Kept in a standalone header so the exact same code can be unit-tested on a
 * host compiler (`make test`) without FastRPC headers or a DSP.
 */

#ifndef CHAT_RUNTIME_HEXAGON_KERNELS_H
#define CHAT_RUNTIME_HEXAGON_KERNELS_H

#include <stddef.h>
#include <stdint.h>

/* Packed INT16: byte0 = n0 | (n1 << 4), byte1 = n2 | (n3 << 4). */
static inline int16_t chat_unpack_i16(uint8_t b0, uint8_t b1) {
    uint16_t lo = (uint16_t)((b0 & 0x0Fu) | ((uint16_t)((b0 >> 4) & 0x0Fu) << 4));
    uint16_t hi = (uint16_t)((b1 & 0x0Fu) | ((uint16_t)((b1 >> 4) & 0x0Fu) << 4));
    return (int16_t)(uint16_t)(lo | (uint16_t)(hi << 8));
}

/* out[n] = Q4 block-scaled dot products. Mirrors the CPU/GPU kernel order. */
static inline void chat_matvec_q4(const uint8_t *qs, const float *scales,
                                  const float *x, float *out, int n, int k) {
    const int bpr = k / 32;
    for (int r = 0; r < n; ++r) {
        const uint8_t *row = qs + (size_t)r * (size_t)(k / 2);
        const float *srow = scales + (size_t)r * (size_t)bpr;
        float acc = 0.0f;
        for (int b = 0; b < bpr; ++b) {
            const uint8_t *blk = row + (size_t)b * 16u;
            const float *xb = x + (size_t)b * 32u;
            float part = 0.0f;
            for (int j = 0; j < 16; ++j) {
                uint8_t byte = blk[j];
                float lo = (float)(byte & 0x0Fu) - 8.0f;
                float hi = (float)(byte >> 4) - 8.0f;
                part += lo * xb[2 * j];
                part += hi * xb[2 * j + 1];
            }
            acc += part * srow[b];
        }
        out[r] = acc;
    }
}

/* out[n] = per-row (or per-tensor) INT16 nibble-packed dot products. */
static inline void chat_matvec_i16(const uint8_t *packed, const float *scales,
                                   int scales_len, const float *x, float *out,
                                   int n, int k) {
    for (int r = 0; r < n; ++r) {
        const uint8_t *row = packed + (size_t)r * (size_t)k * 2u;
        float acc = 0.0f;
        for (int i = 0; i < k; ++i) {
            int16_t v = chat_unpack_i16(row[2 * i], row[2 * i + 1]);
            acc += (float)v * x[i];
        }
        float s = (scales_len == 1) ? scales[0] : scales[r];
        out[r] = acc * s;
    }
}

#endif /* CHAT_RUNTIME_HEXAGON_KERNELS_H */
