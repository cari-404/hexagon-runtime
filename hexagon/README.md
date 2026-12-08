# Hexagon backend (Android)

Optional Qualcomm Hexagon backend for `chat_runtime`, used for the Q4 and
INT16 packed matrix-vector products. It can run on the compute DSP (`cdsp`,
where the Hexagon NPU / HTP lives) or the audio DSP (`adsp`). Activations and
the KV cache stay on the CPU, so the token stream matches the CPU path (only
summation order on the DSP differs).

The Rust side loads everything dynamically, so the normal `cargo build` does
**not** need the Hexagon SDK. Only the DSP skeleton below is built with the
SDK.

```
┌────────────────────────────── Android app process ──────────────────────────────┐
│ chat_runtime (Rust)                                                             │
│   Q4Data / Int16PackedData                                                      │
│     └── HexagonQ4Weights / HexagonInt16Weights                                  │
│           ├── rpcmem_alloc()  -> ION buffers shared with the DSP                │
│           └── remote_handle64_invoke()  ──────────────┐                         │
└───────────────────────────────────────────────────────┼─────────────────────────┘
                                                        │ FastRPC (libcdsprpc.so)
┌───────────────────────────────────────────────────────▼─────────────────────────┐
│ Hexagon cDSP / aDSP user PD                                                     │
│   libchat_runtime_hexagon.so                                                    │
│     └── chat_runtime_hexagon_skel_invoke()                                      │
│           ├── method 0: Q4 matvec                                               │
│           └── method 1: INT16 nibble-packed matvec                              │
└─────────────────────────────────────────────────────────────────────────────────┘
```

## 1. Build the DSP skeleton

The skeleton is plain C (no QuRT/HAP runtime dependency). It needs only a C
compiler that can emit a Hexagon shared object and the `remote_arg` ABI header.

### Option A: Zig (Windows / Linux / macOS, no Hexagon SDK) — experimental

Zig bundles clang/LLVM that can emit Hexagon code, and this skeleton compiles
with it (no SDK headers needed because `remote_compat.h` provides the
`remote_arg` ABI):

```bash
cd rust/hexagon
zig cc -target hexagon-linux-musl -mcpu=hexagonv68 -O2 -fPIC -shared \
  -I. -o libchat_runtime_hexagon.so chat_runtime_hexagon_skel.c
```

Use the `-mcpu` that matches the target DSP (`hexagonv68`, `hexagonv69`,
`hexagonv73`, ...).

**Caveat:** on-device test (SM6375/cDSP) showed the Zig-linked ELF was **not
accepted** by the FastRPC DSP loader (`remote_handle64_open` rc=0x80000406),
while the same source shape is intended for the SDK toolchain. The stock
Qualcomm skeletons carry Hexagon-SDK ELF tags/layout (e.g. `HEXAGON_VER`)
that Zig/LLD does not emit. Treat this as a compile sanity check, not a
guaranteed loadable artifact; use the Hexagon SDK for a deployable `.so`.

### Option B: Qualcomm Hexagon SDK

```bash
cd rust/hexagon
make HEXAGON_SDK_ROOT=/opt/hexagon-sdk HEXAGON_TOOL_VER=8.8.06 HEXAGON_ARCH=v68
```

`HEXAGON_TOOL_VER` is the directory name under
`$HEXAGON_SDK_ROOT/tools/HEXAGON_Tools/`. If your SDK layout differs, override
`CC`:

```bash
make CC=/path/to/hexagon-clang HEXAGON_ARCH=v68
```

Pick `HEXAGON_ARCH` from the HTP skels the device already ships, as seen from
Termux or `adb shell`:

```bash
ls /vendor/lib/rfsa/adsp/libSnpeHtp*Skel.so
# libSnpeHtpV68Skel.so -> v68 (Snapdragon 695 / SM6375 / Holi)
# libSnpeHtpV69Skel.so -> v69
```

The cDSP and the aDSP can expose different Hexagon generations; build one
skeleton per domain you intend to use.

Optional DSP-side logging (FARF): uncomment `CFLAGS += -DCHAT_RUNTIME_HEXAGON_DEBUG`
in the `Makefile`. Remove it for production; FARF needs the usual SDK logging
setup.

The matvec kernels live in `chat_runtime_hexagon_kernels.h` and can be checked
on any host compiler (no SDK/device needed):

```bash
make test
```

### Option C: GitHub Actions (no local SDK)

`.github/workflows/hexagon.yml` builds the skeleton in CI and uploads it as an
artifact. It always runs `make test` on a hosted runner; the SDK build runs
only when an SDK source is configured:

1. **Self-hosted runner (recommended)** — on a machine where the Hexagon SDK is
   installed, set a repository variable `HEXAGON_SDK_ROOT` (and optionally
   `HEXAGON_TOOL_VER`) and dispatch the workflow with `runner` set to your
   self-hosted label.
2. **Hosted runner + download** — store a URL to the SDK archive in the
   repository secret `HEXAGON_SDK_URL` (or pass `sdk_url` when dispatching).
   Private links can use the optional `HEXAGON_SDK_TOKEN` Bearer token.
   Supported archives: `.zip`, `.tar`, `.tar.gz`, `.tgz`, `.tar.xz`, `.txz`.

```text
Actions -> "Hexagon DSP skeleton" -> Run workflow
  arch = v68          # SM6375 / Holi; use v69+ for newer HTPs
  runner = ubuntu-22.04  # or your self-hosted label
```

The job fails early with an explicit message when no SDK is available. Once it
succeeds, download `libchat_runtime_hexagon-<arch>.so` from the run's artifacts
and continue with section 2 below.

## 2. Make the skeleton visible to the DSP

The path in the URI is resolved through the DSP library search path
(`ADSP_LIBRARY_PATH`). Any host directory the DSP can read works, including
`/data/local/tmp` and a Termux home directory.

### adb / rooted device

```bash
adb push libchat_runtime_hexagon.so /data/local/tmp/
adb shell chmod 644 /data/local/tmp/libchat_runtime_hexagon.so
```

```bash
adb shell "ADSP_LIBRARY_PATH=/data/local/tmp \
  /data/local/tmp/chat_runtime <model_dir> --device hexagon"
```

On a rooted device you can instead copy the `.so` to `/vendor/lib/rfsa/adsp/`,
which is on the default DSP search path.

### Termux (no root)

Verified on a production Snapdragon 695 (SM6375 / Holi, Android 14): FastRPC
works from an ordinary Termux app process, including unsigned modules on
`cdsp`. Two things are needed.

1. Give the Termux process a loadable copy of the vendor FastRPC library.
   Termux's linker namespace cannot search `/vendor/lib64`, but it can read
   those files:

   ```bash
   pkg install binutils
   mkdir -p $PREFIX/lib
   cp /vendor/lib64/libcdsprpc.so \
      /vendor/lib64/libadsprpc.so \
      /vendor/lib64/vendor.qti.hardware.dsp@1.0.so \
      $PREFIX/lib/
   ```

   The backend searches `$PREFIX/lib` automatically (and preloads
   `vendor.qti.hardware.dsp@1.0.so` so `libcdsprpc.so` resolves).

2. Put the skeleton somewhere and point `ADSP_LIBRARY_PATH` at it:

   ```bash
   mkdir -p ~/hexagon
   cp libchat_runtime_hexagon.so ~/hexagon/
   ADSP_LIBRARY_PATH=$HOME/hexagon \
     ./chat_runtime ~/gemma-3-1b-it-qnm-4bit --device npu --prompt 'Halo'
   ```

   `ADSP_LIBRARY_PATH` is read by the FastRPC library, so it must be exported
   in the environment of `chat_runtime` itself (not a separate shell).

Notes:

- Domain names are case-sensitive and lowercase. `_dom=aDSP` is rejected with
  `remote_handle64_open rc=0xe`; use `cdsp` / `adsp` / `sdsp`.
- Custom DSP modules are unsigned. The backend calls
  `remote_session_control(DSPRPC_CONTROL_UNSIGNED_MODULE, ...)` with the
  matching domain id before `remote_handle64_open()`. This works on the tested
  SM6375; some locked-down devices reject it.
- If opening fails, inspect `logcat | grep -iE 'fastrpc|adsprpc'` and
  `dmesg | grep -i fastrpc`.
- The skeleton target architecture must match the DSP, not the CPU: an
  `aarch64` Android binary still needs a `v68` (or whatever your SoC uses)
  Hexagon `.so`.

## 3. Build and run the Android runtime

```bash
rustup target add aarch64-linux-android
cargo build --release --target aarch64-linux-android
adb push target/aarch64-linux-android/release/chat_runtime /data/local/tmp/
adb shell chmod 755 /data/local/tmp/chat_runtime
```

The NDK linker/compiler is already configured in `rust/.cargo/config.toml`.

```bash
adb shell "ADSP_LIBRARY_PATH=/data/local/tmp /data/local/tmp/chat_runtime \
  /data/local/tmp/gemma-3-1b-it-qnm-4bit --device hexagon --prompt 'Halo'"
```

`--device` aliases: `hexagon`, `htp`, `npu`, `dsp` all select the Hexagon
backend. `--device auto` (default) tries Hexagon first on Android and falls
back to wgpu (Vulkan/GL), then CPU.

## Environment variables

| Variable | Default | Meaning |
| --- | --- | --- |
| `CHAT_RUNTIME_HEXAGON_SKEL` | `libchat_runtime_hexagon.so` | Module name used in the FastRPC URI. |
| `CHAT_RUNTIME_HEXAGON_SYMBOL` | `chat_runtime_hexagon_skel_invoke` | Entry symbol inside the DSP module. |
| `CHAT_RUNTIME_HEXAGON_DOMAIN` | `cdsp`, then `adsp` | FastRPC domain, lowercase (`cdsp`, `adsp`, `sdsp`, `mdsp`, `cdsp1`). |
| `CHAT_RUNTIME_HEXAGON_URI` | – | Full URI override, e.g. `file:///vendor/lib/rfsa/adsp/libchat_runtime_hexagon.so?chat_runtime_hexagon_skel_invoke&_modver=1.0&_dom=cdsp`. |
| `CHAT_RUNTIME_HEXAGON_LIB` | – | Path or soname of `libcdsprpc.so`/`libadsprpc.so` to load (Termux copies). |
| `CHAT_RUNTIME_HEXAGON_LIB_DIR` | `$PREFIX/lib`, exe dir | Extra directory searched for the FastRPC library copy. |
| `CHAT_RUNTIME_HEXAGON_REGISTER_BUF` | `1` | Set `0` to skip `remote_register_buf()` zero-copy registration. |
| `CHAT_RUNTIME_HEXAGON_HEAP` | `25` | rpcmem heap ID (`25` system/ION, `22` contiguous). |
| `CHAT_RUNTIME_HEXAGON_FLAGS` | `1` | rpcmem/ION flags (default `ION_FLAG_CACHED`). |
| `CHAT_RUNTIME_HEXAGON_DEBUG` | – | Print FastRPC/session diagnostics to stderr. |

## Protocol

Buffer-only FastRPC method (no primitives, no handles):

| `pra` index | Direction | Contents |
| --- | --- | --- |
| 0 | in | packed weights (`qs` for Q4, nibble-packed for INT16) |
| 1 | in | `float` scales (Q4: `n*(k/32)`, INT16: `1` or `n`) |
| 2 | in | `float` input vector `x[k]` |
| 3 | out | `float` output vector `out[n]` |

`n`/`k` are derived from the buffer lengths, so there is no separate metadata
argument:

- Q4: `k = len(x)/4`, `n = len(out)/4`, weights `n*(k/2)` bytes,
  scales `n*(k/32)` floats.
- INT16: `k = len(x)/4`, `n = len(out)/4`, weights `n*k*2` bytes.

Method IDs live in `chat_runtime_hexagon_protocol.h` and must stay in sync
with `METHOD_Q4` / `METHOD_I16` in `rust/src/hexagon.rs`.

## Current limitations

- The skeleton is scalar C. It is correct but not HVX-vectorized yet; expect
  it to be slower than the CPU path for small tensors. The intended next step
  is an HVX (or HMX/HexKL) kernel behind the same method IDs.
- Weights are uploaded into ION memory and read directly by the DSP; there is
  one FastRPC round-trip per matvec. Batching/pipelining (async FastRPC) is
  future work.
- The backend needs a compatible `libcdsprpc.so`. On non-Android targets
  `--device hexagon` reports a clear "Android only" error and the existing
  CPU / wgpu / DX11 paths are unaffected.
- If the skeleton or ION is unavailable the model load cannot continue; use
  `--device auto`/`cpu`/`gpu` for a fallback path.
