/*
 * Minimal FastRPC remote_arg definitions for building the skeleton without
 * the full Qualcomm Hexagon SDK headers.
 *
 * Matches the public ABI used by libcdsprpc.so / FastRPC on 32-bit Hexagon:
 *   typedef struct { void *pv; size_t nLen; } remote_buf;
 *   typedef union  { remote_buf buf; remote_handle h; remote_handle64 h64; } remote_arg;
 *
 * Prefer the real `remote.h` from the Hexagon SDK when available.
 */
#ifndef CHAT_RUNTIME_REMOTE_COMPAT_H
#define CHAT_RUNTIME_REMOTE_COMPAT_H

#include <stddef.h>
#include <stdint.h>

typedef uint32_t remote_handle;
typedef uint64_t remote_handle64;

typedef struct {
    void *pv;
    size_t nLen;
} remote_buf;

typedef union {
    remote_buf buf;
    remote_handle h;
    remote_handle64 h64;
} remote_arg;

#endif /* CHAT_RUNTIME_REMOTE_COMPAT_H */
