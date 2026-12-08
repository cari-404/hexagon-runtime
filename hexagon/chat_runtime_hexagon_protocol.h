/*
 * Shared protocol between the Rust host runtime and the Hexagon DSP skeleton.
 *
 * Keep these IDs in sync with `rust/src/hexagon.rs` (METHOD_Q4 / METHOD_I16).
 *
 * Every method is buffer-only (no primitive in/out, no handles):
 *
 *   pra[0] = weights      (input)
 *   pra[1] = scales       (input)
 *   pra[2] = x            (input, f32[k])
 *   pra[3] = out          (output, f32[n])
 *
 * Q4:
 *   weights = packed qs, n*(k/2) bytes, 16 bytes per group of 32 values
 *             (low nibble first, value = (nibble - 8) * scale)
 *   scales  = f32[n*(k/32)]
 *
 * INT16:
 *   weights = packed nibbles, n*k*2 bytes (2 bytes per i16, low->high nibbles)
 *   scales  = f32[1] (per tensor) or f32[n] (per row)
 */

#ifndef CHAT_RUNTIME_HEXAGON_PROTOCOL_H
#define CHAT_RUNTIME_HEXAGON_PROTOCOL_H

#define CHAT_RUNTIME_METHOD_Q4   0u
#define CHAT_RUNTIME_METHOD_I16  1u

#define CHAT_RUNTIME_SKEL_SYMBOL "chat_runtime_hexagon_skel_invoke"
#define CHAT_RUNTIME_MODULE_NAME "libchat_runtime_hexagon.so"

#endif /* CHAT_RUNTIME_HEXAGON_PROTOCOL_H */
