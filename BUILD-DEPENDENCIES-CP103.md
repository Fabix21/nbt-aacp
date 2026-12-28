# CP103 — build inputs from the upstream APAC repository

This note lists the files from the upstream
[`luka-dev/mib2q-carplay-rgi`](https://github.com/luka-dev/mib2q-carplay-rgi)
repository that are compiled or included when building the CP103
`nbt_carplay`. The upstream tree is not part of this repository; paths below
are relative to that repository.

## Include directories

- `apac_decoder/include` — resolves `#include "apac/..."`
- `hook/audio` — resolves the bridge/protocol headers

## Sources compiled from the upstream repository

### Hook glue and protocol (3 translation units)

- `hook/audio/apac_bridge.cpp` — C++ wrapper around the APAC decoder
- `hook/audio/apap_crypto.c` — APAP crypto (ChaCha20-Poly1305 etc.)
- `hook/audio/apap_lifecycle.c` — APAP packet queue / lifecycle

### APAC decoder (23 translation units)

All `*.cpp` files under `apac_decoder/src/`:

```text
bitstream.cpp
bwe.cpp
bwe_lpc.cpp
bwe_tables.cpp
cac.cpp
cac_tables.cpp
config.cpp
decoder.cpp
drc.cpp
element.cpp
filterbank.cpp
huff_tables.cpp
ics_info.cpp
lpc.cpp
lrvq.cpp
lrvq_frame.cpp
lrvq_tables.cpp
scale_factor_data.cpp
sfb_tables.cpp
spectral_data.cpp
tns.cpp
transform.cpp
transform_tables.cpp
```

## Headers required at compile time

### Hook/audio headers (3)

- `hook/audio/apac_bridge.h`
- `hook/audio/apap_crypto.h`
- `hook/audio/apap_lifecycle.h`

### APAC decoder headers (17)

All `*.h` files under `apac_decoder/include/apac/`:

```text
bitstream.h
bwe.h
bwe_lpc.h
cac.h
config.h
decoder.h
drc.h
element.h
filterbank.h
huffman.h
ics_info.h
lpc.h
lrvq.h
sfb_offsets.h
spectrum.h
tns.h
transform.h
```

These are included by `apac_bridge.cpp` and the decoder sources; the decoder
implementation itself lives in the 23 `.cpp` files above.

## The CP103 side

The CP103 integration adds the files under
`src/carplay/` in this repository:

- `cp103.c`, `cp103.h`, `cp103_session.c`, `cp103_clock.h`
- CP103 changes in `cp_airplay.c`, `cp_audio.c`, `nbt_carplay.c`

The repository includes the surrounding `nbt-aacp` source tree (transport,
A2I, display, etc.) under `src/` and the upstream QNX build scripts under `scripts/`. The CP103-specific
`offline/` build and test helpers and emulator scripts are **not included**
on this source-only branch.

The build also needs the base `nbt-aacp` dependencies: FAAD2 (AAC stereo),
Monocypher, lwIP, Mbed TLS, Opus and FFmpeg libraries. Those are separate
from the upstream APAC repository.

## Build entry points

The following CP103 build helpers were used in the separate experimental
source snapshot. **They are not present on this branch**, so these commands
cannot be run from this checkout alone:

- `offline/build.py` — builds the offline replay (`cp103_replay`), and with
  `--embedded --image` the emulator image;
- `offline/build_fc.py` — builds the FC1 `nbt_carplay` with
  `-DCP103_FC_DIAG`.

In that experimental snapshot, they expect the QNX 6.5 toolchain and the upstream APAC checkout. Use
`NBT_APAC_REF` for the APAC checkout if it is not under
`references/mib2q-apac`; `NBT_REPO_ROOT`, `NBT_TOOLCHAIN` and
`NBT_DEPS_CACHE` override the other default locations. `offline/check.py` runs the emulator test suite there. These helpers must be
obtained separately or recreated before reproducing those tests. The existing
upstream build scripts alone have not been verified to enable CP103.

## Link order / symbols

`apac_bridge.cpp` exports the `spa_apac_*` C ABI declared in `apac_bridge.h`;
`cp103.c` calls that API and `apap_crypto` / `apap_lifecycle`. The decoder
sources implement the `apac::` C++ side used by `apac_bridge.cpp`.
`spatial_downmix.c` and `apac_codec_loader.c` from the upstream hook are not
compiled by the CP103 build.
