/*
 * chat_runtime_hexagon_skel.c
 *
 * Hand-written FastRPC skeleton for the `chat_runtime` Rust runtime.
 *
 * Build it with the Qualcomm Hexagon SDK (see Makefile / README.md), push the
 * resulting libchat_runtime_hexagon.so to the device and let the Rust binary
 * open it through FastRPC:
 *
 *   file:///libchat_runtime_hexagon.so?chat_runtime_hexagon_skel_invoke
 *          &_modver=1.0&_dom=cdsp
 *
 * The skeleton is intentionally dependency-free (no QAIC-generated IDL, no
 * libm, no malloc). All buffers are supplied by the host and live in ION
 * memory shared through FastRPC.
 *
 * Protocol: see chat_runtime_hexagon_protocol.h.
 */

#include <stddef.h>
#include <stdint.h>

#if defined(__has_include)
#  if __has_include("remote.h")
#    include "remote.h"
#  else
#    include "remote_compat.h"
#  endif
#else
#  include "remote.h"
#endif
#include "chat_runtime_hexagon_protocol.h"
#include "chat_runtime_hexagon_kernels.h"

#ifdef CHAT_RUNTIME_HEXAGON_DEBUG
#include "HAP_farf.h"
#define DBG(...) FARF(ALWAYS, __VA_ARGS__)
#else
#define DBG(...) ((void)0)
#endif

#define CHAT_SKEL_EXPORT __attribute__((visibility("default")))

static int chat_check_buffers(remote_arg *pra, int n_in) {
    if (pra == NULL) {
        return -1;
    }
    for (int i = 0; i < n_in; ++i) {
        if (pra[i].buf.pv == NULL || pra[i].buf.nLen == 0) {
            return -2;
        }
    }
    return 0;
}

CHAT_SKEL_EXPORT int chat_runtime_hexagon_skel_invoke(uint32_t sc, remote_arg *pra) {
    const uint32_t method = (sc >> 24) & 0x1Fu;
    const uint32_t n_in = (sc >> 16) & 0xFFu;
    const uint32_t n_out = (sc >> 8) & 0xFFu;

    if (n_out != 1u || n_in != 3u) {
        DBG("chat_runtime: unexpected scalars sc=0x%x (in=%u out=%u)",
            (unsigned)sc, (unsigned)n_in, (unsigned)n_out);
        return -3;
    }

    int rc = chat_check_buffers(pra, 4);
    if (rc != 0) {
        return rc;
    }

    const size_t x_bytes = pra[2].buf.nLen;
    const size_t out_bytes = pra[3].buf.nLen;
    if ((x_bytes % sizeof(float)) != 0 || (out_bytes % sizeof(float)) != 0) {
        return -4;
    }
    const int k = (int)(x_bytes / sizeof(float));
    const int n = (int)(out_bytes / sizeof(float));
    if (n <= 0 || k <= 0) {
        return -5;
    }

    const float *x = (const float *)pra[2].buf.pv;
    float *out = (float *)pra[3].buf.pv;

    switch (method) {
    case CHAT_RUNTIME_METHOD_Q4: {
        const int bpr = k / 32;
        if (bpr <= 0) {
            return -6;
        }
        const size_t need_qs = (size_t)n * (size_t)(k / 2);
        const size_t need_scales = (size_t)n * (size_t)bpr * sizeof(float);
        if (pra[0].buf.nLen < need_qs || pra[1].buf.nLen < need_scales) {
            DBG("chat_runtime q4: buffer too small qs=%zu/%zu scales=%zu/%zu",
                (size_t)pra[0].buf.nLen, need_qs,
                (size_t)pra[1].buf.nLen, need_scales);
            return -7;
        }
        chat_matvec_q4((const uint8_t *)pra[0].buf.pv,
                       (const float *)pra[1].buf.pv, x, out, n, k);
        return 0;
    }
    case CHAT_RUNTIME_METHOD_I16: {
        const size_t need_packed = (size_t)n * (size_t)k * 2u;
        const int scales_len = (int)(pra[1].buf.nLen / sizeof(float));
        if (scales_len != 1 && scales_len != n) {
            return -8;
        }
        if (pra[0].buf.nLen < need_packed) {
            DBG("chat_runtime i16: buffer too small packed=%zu/%zu",
                (size_t)pra[0].buf.nLen, need_packed);
            return -9;
        }
        chat_matvec_i16((const uint8_t *)pra[0].buf.pv,
                        (const float *)pra[1].buf.pv, scales_len, x, out, n, k);
        return 0;
    }
    default:
        DBG("chat_runtime: unknown method %u", (unsigned)method);
        return -10;
    }
}
