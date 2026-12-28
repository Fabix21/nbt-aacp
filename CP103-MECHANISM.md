# CP103 — how CarPlay 5.1 over APAC works (contributor guide)

Current revision: **0131**. This source-only branch combines the 0131 CP103
sources with the upstream `main` baseline; the exact resulting tree has not
yet been built or tested. Earlier 0131 test results refer to the separate
experimental source snapshot. See [CP103 progress and status](CP103-PROGRESS.md).

This document explains the CP103 mechanism end to
end: AirPlay type-103 negotiation, APAP reception, APAC/AAC decoding, the
clock, the PCM queue, A2I and diagnostics. It is intended as a self-contained
guide for continuing development.

> **Start here**
> - Goal: discrete 5.1 from CarPlay (Apple Music Spatial Audio) on a BMW F32
>   NBT with a 6-channel HK/MOST amplifier, without changing amplifier firmware.
> - CP103 is the **buffered type-103 stream** (APAC 5.1 or AAC stereo), running
>   alongside the normal realtime CarPlay stream. It is not USB PCM 5.1.
> - On the F32 we advertise **`[65, 23]`** (`65` = APAC 5.1, `23` = AAC stereo)
>   and `DCXEnabled=true`. **We do not offer 66 (5.1.2)** — on six channels it
>   made Apple Music label every track as Dolby Atmos. See section 8.
> - All CP103 code is compiled only with `-DCP103_FC_DIAG` or
>   `-DCP103_OFFLINE`; a plain `nbt-aacp` compilation does not include it.
> - The APAC decoder and protocol glue live in the upstream
>   `luka-dev/mib2q-carplay-rgi` repository; `BUILD-DEPENDENCIES-CP103.md`
>   lists the files needed to build.

---

## 1. Code layout and dependencies

The repository is the `nbt-aacp` CarPlay tree with the CP103 integration:

- `src/` — the full `nbt-aacp` CarPlay source plus the CP103 changes,
- `offline/` — CP103 replay/emulator tests and build helpers are **not included** on this branch,
- `scripts/` — existing upstream QNX and support scripts; CP103-specific emulator helpers are not included.

The CP103-specific files are under `src/carplay/`:

```
src/carplay/cp103.c
src/carplay/cp103.h
src/carplay/cp103_session.c
src/carplay/cp103_clock.h
src/carplay/cp_airplay.c
src/carplay/cp_audio.c
src/carplay/nbt_carplay.c
```

`cp_airplay.c`, `cp_audio.c` and `nbt_carplay.c` are the existing `nbt-aacp`
files with the CP103 changes; the other four are new. The rest of the
surrounding CarPlay stack (transport, iAP2, A2I, display, etc.) is the
included `nbt-aacp` source.

The APAC decoder, `apac_bridge`, `apap_crypto` and `apap_lifecycle` come from
the upstream [`luka-dev/mib2q-carplay-rgi`](https://github.com/luka-dev/mib2q-carplay-rgi)
repository and are not part of this repository. The exact source/header
files and include directories are listed in `BUILD-DEPENDENCIES-CP103.md`.

Because CP103 is guarded by `CP103_FC_DIAG`/`CP103_OFFLINE`, a plain
`nbt-aacp` compilation does not compile or enable it.

---

## 2. High-level picture

Two audio paths run in parallel:

```
iPhone
  │
  ├── RTSP/TCP (control) ──► cp_airplay.c
  │       /info, SETUP, SETRATE, FLUSHBUFFERED, GETANCHOR...
  │                              │
  │                              ├─ cp103_negotiate / cp103_info
  │                              ├─ cp103_listen / cp103_start_receiver
  │                              └─ cp103_command → cp103_control
  │
  └── TCP APAP (type 103 data) ──► cp103_session.c → cp103.c
                                      framer → auth → APAP queue
                                      → APAC/AAC decoder
                                      → FIR 48 → 44.1 kHz
                                      → PCM queue (8 slots)
                                              │
A2I (cp_audio.c) ◄── cp103_render_output ◄────┘
  fill_multi() ← airplay_buffered_output()
  input_multich_0, 8 channels, 44.1 kHz
```

- **Realtime** (types 100/102): ordinary stereo CarPlay; used while CP103 has
  no PCM ready. `fill_multi()` in `cp_audio.c` uses `rs_fill()`/`mix_main`.
- **Buffered** (type 103): the phone sends APAP over TCP; CP103 decodes and
  renders 5.1 (or AAC stereo) into its own output. After the first PCM,
  `airplay_buffered_output()` takes over `fill_multi()`.
- **A2I**: `input_multich_0` is a shared input. CP103 writes to it through
  `cp_audio.c` (8 channels, S16, 44.1 kHz); for source 0123, A2I uses cookie
  `0x0ABABABA`, flags `0xb0c00800`, and Start after two writes.
  `main_factory()` is true for sources 0123/0122/00FC/0027; CP103 is enabled
  for `aux_source == 0x123` (and `0xfc` in the code), and in practice we use
  **Playback method = USB (0123)**.
- `cp_audio.c` opens `input_multich_0` on demand and marks
  `/fs/ram3/nbt-aa-out-open`; `nbt_knob` watches that flag before requesting
  source 0123. The source must not be held by another client: only the first
  opener is heard.

---

## 3. Type-103 negotiation

Code: `cp103_session.c` (`cp103_negotiate`, `cp103_info`, `cp103_listen`),
`cp_airplay.c` (`setup_session`, `setup_streams`, `handle`).

1. The phone sends a control `SETUP` with a `features` list (including
   `mainBuffered`). `setup_session()` calls `cp103_negotiate()`, which
   **echoes only a proposed token** `mainBuffered` in `enabledFeatures`.
   Without that the iPhone does not open the buffered path.
2. `GET /info` calls `cp103_info()`. Only when `mainBuffered` was negotiated
   is the following entry appended to `audioFormats`:

   ```text
   { type: 103, audioType: "media",
     audioOutputFormats: 0x400000,       // legacy AAC-family mask
     audioOutputFormatsExtended: [65, 23] }
   ```

   together with `mainBufferedInfo = { DCXEnabled: true }`. A missing key
   with negotiated `mainBuffered` (or a key without the feature) makes iOS
   fail the session with `-16720`. `cp103_info()` returns 0 without
   negotiation.
3. The phone sends a media `SETUP` for stream 103. `cp103_listen()` validates
   with `cp103_setup()` and opens a **TCP listener**. The reply contains
   `dataPort`, `audioBufferSize = CP103_BYTES = 21 168 000`,
   `arrivalToRenderLatencyMs = 0`, `streamID`.
4. `cp103_setup()` requires:

   ```text
   type == 103, audioType == "media", isMedia == 1,
   shk == 32-byte Data, packetFormatAPAP == true, spf == 1024,
   audioFormatIndex == 65 with mask 0   (APAC 5.1)
   audioFormatIndex == 66 with mask 0   (APAC 5.1.2 — not offered)
   audioFormatIndex == 23 with mask 0x800000 (AAC-LC stereo)
   ```

   `65`/`66` use an APAC cookie; `23` uses AAC-LC 48 kHz stereo.
5. `cp103_buffered()` puts the player into buffered mode (rate 0, no render
   before the first anchor), and `cp103_start_receiver()` starts the receive
   thread. `media_owner` identifies the current session — only it may render
   and accept buffered commands.
6. On `TEARDOWN`/session close, `cp103_stop()` closes TCP, the thread and the
   player; `media_detach()` hands A2I back to realtime.

**Important:** `audioOutputFormatsExtended` must include stereo (`23`) as
well, because format selection follows the source channel count; buffered
has no automatic fallback to another endpoint. `65`/`66` are APAC indices,
`23` is AAC stereo. `audioType` must be `media`.

---

## 4. APAP: framing, auth, queue, decoding

Code: `cp103.c` (`cp103_feed`, `record`, `cp103_decode_next`, `decode_packet`,
`cp103_control`, `flush_range`), `cp103_session.c` (`cp103_receive`,
`receive_audio`).

### 4.1 Receive thread

`receive_audio()` loops:

1. Takes `s->lock` and calls `cp103_decode_next()`. If an APAP packet is
   queued, it decodes it. `s->lock` is held for the whole decode/FIR, but the
   **renderer no longer takes `s->lock`** (see section 7).
2. If there is nothing to decode, it releases `s->lock` and calls
   `cp103_receive()`: accept TCP (first connection), `recv()` with a timeout,
   `cp103_feed()`.
3. `cp103_feed()` holds `s->lock` and:
   - checks backpressure (`CP103_FULL`),
   - `spa_apap_framer_push()` extracts one APAP record from the TCP bytes,
   - `record()` authenticates/decrypts it via `spa_apap_open()`
     (`apap_crypto`), validates the timestamp and enqueues the packet into the
     lifecycle queue (`spa_apap_lifecycle_enqueue`).
4. When the buffer is full, the loop sleeps 3 ms. On EOF it drains the queue
   and then exits the thread.

The lifecycle queue holds multiple APAP packets. For buffered streams,
`cp103_decode_next()` ensures PCM queue space. `CAP = 4096` PCM frames and
the `CAP-count >= 941` limit come from the maximum output of one packet:
1024 input frames at 48 kHz → 941 frames at 44.1 kHz (147/160).

### 4.2 `record()` — APAP record

`record()` calls `spa_apap_open(key, packet, nb, plain+16, ...)`, i.e. it
decrypts the record and verifies auth. `packet[0..11]` holds the APAP header
(timestamp + scale); `sample_time()` normalizes it to 48 kHz. Then `plain`
gets the variant in `plain[0]` and the 15-byte header; the packet goes to
`spa_apap_lifecycle_enqueue()`. `record()` returns `CP103_FRAME` (for
buffered) or decodes immediately (tests / non-buffered).

`apap_crypto.c`, `apap_lifecycle.c` and their headers come from the upstream
`luka-dev/mib2q-carplay-rgi` repository; they are not part of this repository.
Their file list is in `BUILD-DEPENDENCIES-CP103.md`.

### 4.3 `decode_packet()` — format, cookie, decoder

- 16-byte header: `data[0]` is the extension flag, timestamp at `data+1..8`,
  scale at `data+9..12`; audio starts at `data+16`.
- `spa_apap_parse_extension()` parses TLVs. **The inline magic cookie (TLV 18)
  is the decoder authority** — the `SETUP` index is only a hint.
  `ext.hasFormatIndex` can switch format mid-session.
- `setup()` (APAC) calls `spa_apac_create()` and checks the result:
  - `65`: 6 channels, 1024 frames, 48 kHz, layout `0x007c0006`;
  - `66`: 8 channels, 1024 frames, 48 kHz, layout `0x00c20008`;
  - `23`: FAAD2, AAC-LC 48 kHz stereo, ASC `0x11 0x90`.
- `s->format` is initialized from `SETUP`. A format change mid-session
  destroys the 66 decoder/cookie, resets FIR history and increments
  `switches`.
- `decode_packet()` returns:
  - `CP103_FRAME` — valid packet (including a state-only extension without
    audio),
  - `CP103_STALE` — timestamp went backwards (old packet after FLUSH/format
    switch); not a permanent failure,
  - `CP103_FORMAT` — bad timestamp/payload/format or missing decoder,
  - `CP103_DECODE` — decoder failure.
- **State-only empty extension:** a packet with
  `SPA_APAP_AAD_EXTENSION`, 17 bytes, trailing `0`, no audio is valid (its
  sequence was already consumed from the lifecycle queue). `decode_packet()`
  returns `CP103_FRAME` without touching the timeline or decoder. This is the
  0130 fix; previously it ended the session as `CP103_FORMAT` after a track
  change. The condition is deliberately narrow (exactly the observed shape)
  so metadata-bearing packets are not silently discarded.
- `pts` is snapped to the sample grid if a nanosecond timestamp lands one
  sample before `last_end`. `spa_apap_trim_window()` trims `start`/`frames`;
  `s->last_end = pts + 1024`, `s->cursor = (pts+start)*147`.

After decoding:

- APAC 65 → `s->pcm` has 6 channels in **`C L R Ls Rs LFE`** order,
- APAC 66 → 8 channels `L R C LFE Ls Rs TFL TFR`, then `fold_512()` to
  6 channels: `LFE *= 0.5`, `Ls += 0.5*TFL`, `Rs += 0.5*TFR` (Pioneer's
  formula from the reference),
- AAC 23 → FAAD2 yields 2 channels; `stereo()` fills L/R in the decoder
  buffer and `convert()` maps them to A2I slots 2/3; C/Ls/Rs/LFE remain zero.

---

## 5. Channels, FIR, A2I

Code: `cp103.c` (`convert`, `fold_512`), `cp_audio.c` (`mix_buffered`,
`fill_multi`, `out_open_with`, `out_open`, `main_factory`), `cp_airplay.c`
(`test_slots`).

### 5.1 Channel order

The A2I PCM slots used by CP103 are set by
`test_slots[6] = {2,3,4,7,5,6}` (in `cp_airplay.c`). `convert()` maps APAC's
`C L R Ls Rs LFE` through `from[6] = {1,2,0,5,3,4}` and writes:

| logical channel | A2I slot |
|---|---:|
| L | 2 |
| R | 3 |
| C | 4 |
| Ls | 5 |
| Rs | 6 |
| LFE | 7 |

So **slots 2..7 = L, R, C, Ls, Rs, LFE**. Slots 0/1 are a separate stereo
monitor for A2I/realtime (`mix_buffered`): roughly `0.4*L + 0.28*(C+Ls)` and
`0.4*R + 0.28*(C+Rs)`, without LFE. The physical slot→speaker map on the F32
was the subject of separate tests; if you change `test_slots`, do a
per-channel listening test. `active=0x3F` alone does not prove every speaker
is audible.

For AAC stereo (`23`) only slots 2/3 (L/R) are filled; the rest are zero.

### 5.2 48 → 44.1 kHz resampling

`filters()` builds a 64-tap FIR (Blackman-windowed sinc, 20 kHz cutoff), 147
phases, shared by all 6 channels. `convert()`:

- for each 48 kHz input frame: `phase += 147`, `cursor += 147`,
- when `phase >= 160`: `phase -= 160`, one 44.1 kHz frame is emitted,
- output PTS: `cursor - phase - 160` in **7 056 000 Hz** units, where one
  48 kHz frame = 147 ticks and one 44.1 kHz frame = 160 ticks,
- the 64-tap FIR is applied to `s->pcm` (float) before quantization to S16.

The output stream therefore shares one timeline with the iPhone anchors
(7 056 000 Hz). Do not multiply absolute Unix timestamps by a sample rate —
`ticks()` works on integer deltas.

### 5.3 Output to A2I

`fill_multi()` in `cp_audio.c` (CP103 compilation only):

```c
int speech = 0;
if (RATE == MULTI_RATE && frames <= 4096 &&
    airplay_buffered_output(o, frames, &speech) >= 0) {
    mix_buffered(o, frames, speech);
    ...
    return;
}
/* otherwise: rs_fill() — normal realtime */
```

`airplay_buffered_output()` (in `cp_airplay.c`) returns `-1` until:

- there is a current `media_owner` (`g_cur == s`),
- NTP gives `buffered_now() >= 0`,
- `cp103_output()` has rendered the first PCM
  (`buffered_rendering == 0` and `rc == 0`).

That is why `fill_multi()` **does not mute** realtime before CP103 is ready.
After the first `first PCM delivered to mixer`, the mixer switches to CP103;
if the clock temporarily disappears, it gets silence instead of stale
samples.

`mix_buffered()` handles:
- gain `g_gain_q12/4096`,
- ducking for speech/prompts (target 0.25), muting during calls (`g_calls`),
- prompt L/R mixing into monitor 0/1 and front 2/3,
- stereo monitor 0/1 (above); LFE is not sent to the monitor.

A2I:

- `out_open_with()`: 8 channels, S16, 44 100 Hz, 4096 B/buffer;
  `out_open()` tries **11 buffers**, then falls back to **3**;
- cookie `0x0ABABABA` (for `main_factory()`), write flags `0xb0c00800`;
- `A2I_Client_Start` **after two successful writes**;
- `fill_multi()` is called by the A2I audio thread; `airplay_buffered_output`
  gets the frame count (usually 256 = 4096 B / 16 B) and `now` from NTP.

---

## 6. Clock, anchor and PCM render

Code: `cp103_clock.h`, `cp_airplay.c` (NTP, `media_time`,
`airplay_buffered_output`), `cp103.c` (`control_locked`, `cp103_control`,
`render_locked`, `cp103_render_output`).

### 6.1 Network clock

- `buffered_clock` (in `cp103_clock.h`) is a small NTP client: 32.32 → Unix
  µs, four-timestamp offset, two samples, limited correction, 5 s timeout,
  monotonic `buffered_now()`.
- `timing_tx()` sends an NTP request to the iPhone every 1 s (type 210,
  token in the transmit timestamp). `timing_rx()` receives the 211 reply; if
  port/IP match, `media_reply()` calls `buffered_sample()`; the first valid
  sample logs `[CP103] clock sample accepted`.
- `media_time(s)` returns network time in µs or `-1`. **Until NTP is locked,
  `SETRATE` may get 400** (`clock_s=-1`) — this is normal at startup and the
  iPhone retries. `GETANCHOR` and `SETRATEANCHORTIME rate=1` have exceptions
  to the clock requirement in the handler.
- `timing_answer()` also handles the iPhone's own NTP queries to us (AirPlay
  clock); this is separate from `media_clock`.

### 6.2 RTSP commands

`handle()` in `cp_airplay.c` recognizes `GETANCHOR`, `SETRATE`,
`SETRATEANCHORTIME`/`POST /rateandanchortime` (when `s->buffered`) and
`FLUSHBUFFERED`; all go through `cp103_command()` → `cp103_control()`.

- **`SETRATE`** (usually start `rate=1`): without a full network time.
  Revision 0127 added: if the request has `mediaTimeValue`/`mediaTimeScale`, the
  anchor comes from that pair (`sample_time` normalizes to 48 kHz); otherwise
  from `rtpTime` (relative to the first PTS/RTP in the queue), and finally
  from the first PTS/resume. `us = now` (NTP clock).
- **`SETRATEANCHORTIME`** (`rate=1`): carries `networkTimeSecs/Frac` plus
  `mediaTimeValue/Scale` (or `rtpTime`); anchor = that pair, in
  `7 056 000 Hz`: `anchor_tick = media*147`, `anchor_us = network µs`.
  `rate=0` is pause.
- **`GETANCHOR`**: returns the current media time (anchor, queue, or first
  RTP) and network time; does not change state.
- **`FLUSHBUFFERED`**: no fields → full flush; with `flushFrom*/flushUntil*`
  → selective. `flush_range()` prunes the PCM queue by `serial`/`stamp`,
  clears the anchor/rate on full flush, and resets FIR history only when the
  current packet is in range. APAP packets in the lifecycle queue are handled
  by `spa_apap_lifecycle`.

Since 0131, `cp103_control()` **preallocates** the response and fills it under
`render_lock`; the anchor/rate/`render_playing` commit is atomic. That is why
pause/resume cannot leak samples between reading and committing the new
position.

### 6.3 Render

`render_locked()` (under `render_lock`):

- if not `anchored`, not `render_playing`, or `render_failed` → return 0
  (buffer is zeroed);
- `t = anchor_tick + ticks(now - anchor_us)`;
- for each output frame (step 160 ticks):
  - if `t < anchor_tick - 80` → skip,
  - drop queue frames with `pts < t - 80` (`late` counter),
  - if the queue is empty or `pts[rd] >= t + 80` → `empty++`, emit silence,
  - otherwise pop a frame, `rendered++`.

The ±80-tick window (half a frame) absorbs NTP jitter. `cp103_render_output()`
also spreads a burst of 256 frames from one A2I tick into real 44.1 kHz
intervals (`next_us` plus `sub_us` remainder), so it does not play 5.8 ms of
audio "at once" and leave a hole. `wait_calls/wait_total_us/wait_max_us`
measure **only** waiting on `render_lock`, not decoding time.

---

## 7. Concurrency and the 0131 fix (choppy audio)

This is the most important section for developers. In 0130 there were two
locks:

- `s->lock` — session, receive, decoding, control;
- `render_lock` in 0131 — PCM queue and presentation state.

In 0130 `cp103_output()` tried `trylock(&s->lock)`; when the receive thread was
decoding APAC/AAC + FIR (holding `s->lock`), the mixer got **silence** and
returned. From the 0130 logs:

- 5.1: ~2.165 s of silence in a 10.9 s window,
- stereo: ~2.856 s of silence in a 10.8 s window.

0131 changes the model:

- **Producer** (`receive_audio`): holds `s->lock` through decode/FIR, but first
  writes the result into a private `staged[1024]`; only then takes the
  **short** `render_lock` and appends ready frames to the queue.
- **Renderer** (`airplay_buffered_output` → `cp103_render_output`): takes only
  `render_lock`; never `s->lock`.
- **Control** (`cp103_command` → `cp103_control`): holds `s->lock` (which
  serializes it with the producer) and changes presentation state under
  `render_lock`.
- **FLUSH** prunes the queue under `render_lock`; full flush clears the anchor
  and `render_playing`; the producer cannot publish a packet across a range
  change because format/FLUSH changes are serialized by `s->lock`.
- **Errors** (`CP103_FORMAT`, `CP103_DECODE`, `CP103_AUTH`, TCP error) go to
  `s->failed`/`s->result` and to `render_failed`; the renderer then returns
  silence/error. `s->failed` is no longer read by the renderer without a lock.

Lock order: **`s->lock` → `render_lock`** (producer/control); renderer takes
only `render_lock`; `g_clock` in `cp_airplay.c` is a separate clock/
`media_owner` lock. Never take `s->lock` in the render path and never hold
`render_lock` through decoding/FIR.

New 0131 counters (log): `late`, `empty`, `rendered`, `wait_calls`,
`wait_total_us`, `wait_max_us`. The old `lock_misses`/`lock_silent_frames` are
gone.

If audio is still choppy on 0131, check: large `wait_*` = something else holds
`render_lock`; small `wait_*` with large `empty`/`late` = the problem moved to
timing/stream, not the decoder lock.

---

## 8. Badging: why `[65,23]`, not `[66,65,23]`

- `DCXEnabled` in `mainBufferedInfo` maps to `dolbyAtmosAudioSupported` /
  `IsDolbyCertified`. `65` (APAC 5.1) + `DCXEnabled` gives Apple Music
  **"Spatial Audio"**; `66` (5.1.2) gives the **"Dolby Atmos"** badge.
- The F32 has a 6-channel amplifier. Offering `66` (5.1.2) made Apple Music
  label **every** track Dolby Atmos, including non-Atmos tracks.
- Revision 0128 removed `66` from the offer: `cp103_info()` returns `[65,23]` and
  still sets `DCXEnabled=true`; the iPhone may fetch the Atmos rendition and
  deliver it as 5.1 APAC while the UI shows "Spatial Audio". The badge was
  confirmed to change correctly between stereo and 5.1 after 0128.
- `66`/the 5.1.2→5.1 fold remain in the code (for tests and a possible
  8-channel amplifier), but **66 is not offered**. Do not add 66 back on the
  F32 without retesting the badge.
- Upstream documentation:
  [`DOLBY_ATMOS.md`](https://github.com/luka-dev/mib2q-carplay-rgi/blob/main/docs/audio/DOLBY_ATMOS.md),
  [`BUFFERED_AUDIO_PATH.md`](https://github.com/luka-dev/mib2q-carplay-rgi/blob/main/docs/audio/BUFFERED_AUDIO_PATH.md).

---

## 9. Code map

| File | Role |
|---|---|
| `src/carplay/cp103.c` | core: formats, APAP decode, APAC/AAC, FIR, queue, render, RTSP control, flush, statistics |
| `src/carplay/cp103.h` | CP103 API, error codes, `cp103_stats` |
| `src/carplay/cp103_session.c` | session adapter: negotiation, `/info`, TCP, receive thread, `cp103_command`, `cp103_output` |
| `src/carplay/cp103_clock.h` | NTP 32.32 → µs, offset, `buffered_now` |
| `src/carplay/cp_airplay.c` | RTSP: features, `/info`, SETUP 103, NTP, buffered commands, `media_owner`, `airplay_buffered_output` |
| `src/carplay/cp_audio.c` | A2I: open/start, `fill_multi`, `mix_buffered`, `rs_fill` fallback, flags/cookie |
| `src/carplay/nbt_carplay.c` | CP103 gating (`0xfc`/`0x123`), revision log |
| upstream [`luka-dev/mib2q-carplay-rgi`](https://github.com/luka-dev/mib2q-carplay-rgi) | APAC decoder, `apac_bridge`, `apap_crypto`, `apap_lifecycle` (not part of this repository) |

`cp103.c` includes `apac_bridge.h`, `apap_crypto.h`, `apap_lifecycle.h`; the
full file/include list is in `BUILD-DEPENDENCIES-CP103.md`.

---

## 10. Diagnostics — what to read

In `carplay-*.log` look for:

```text
[CP103] build=FC1 source=0123 enabled=1 revision=0131
[CP103] control mainBuffered=1 enabled=1
[CP103] info offered103=1 formats=65,23 dcx=1
[CP103] request type=103 index=65 mask=0 spf=1024 apap=1
[CP103] setup accepted type=103 index=65
[CP103] tcp connected
[CP103] first packet accepted
[CP103] control SETRATE status=200 clock_s=... scale=...
[CP103] pcm index=65 codec=APAC channels=6 ... active=0x3F
[CP103] render counters: late=... empty=... rendered=... wait_calls=... wait_total_us=... wait_max_us=...
[CP103] first PCM delivered to mixer frames=...
```

Common issues:

| Symptom / log | Meaning / what to check |
|---|---|
| no `mainBuffered=1` / `offered103=1` | `mainBuffered` not negotiated, wrong source, session too short |
| `request type=103 index=65` + `pcm index=65 ...` | phone chose APAC 5.1; check `first PCM` |
| `request ... index=23` + `pcm index=23 codec=AAC` | stereo AAC over CP103; normal for non-surround tracks |
| no `first PCM delivered`, `rendered=0` | no anchor / NTP / A2I / `media_owner`; check `SETRATE`, `clock sample accepted`, `airplay_buffered_output` |
| `SETRATE status=400 clock_s=-1` | NTP not locked yet; the phone usually retries; if persistent, check NTP/port |
| `decode failed rc=-3` (`CP103_FORMAT`) | new `format: bad timestamp/bad payload/setup failed/no decoder` logs; inspect packet/cookie |
| `decode failed rc=-4` | APAC/AAC decoder failure |
| `rc=-2` (`AUTH`) | wrong key/`shk`/APAP auth |
| `lock_misses` in the log | **0130 or older**; 0131 has `wait_*` |
| large `wait_total_us`/`wait_max_us` | renderer waits on `render_lock` — find who holds it |
| large `empty`/`late` with small `wait_*` | queue is not keeping up / timing problem, not the decoder lock |
| `active=0x1F` / `0x3F` | channel activity mask; `0x3F` = all 6 channels active (not proof of physical routing) |

---

## 11. Known limitations and open issues

1. **In-car validation of the 0131 contention fix is still pending.**
   0130 confirmed the choppiness and its cause; 0131 should remove it, but
   listening and logs are still needed.
2. **"Works only if the track is already playing on the phone before
   connecting"** — a separate problem, not addressed by 0131. In the 0130 logs
   there are sessions where, after 103 SETUP, the phone also sets up **realtime
   102**, while CP103 has `rendered=0` and `audio: media: in ... out 0`. This
   may be an A2I/`media_owner`/stream-selection conflict; start-up logs from
   CarPlay are needed.
3. **5.1.2 / a true Atmos badge** — the F32 has 6 channels; `66` is not
   offered. The `66` code and fold remain for the future/8-channel hardware;
   do not enable them on the F32 without a badge test.
4. **Physical speaker map** — the code sends slots 2..7 = L,R,C,Ls,Rs,LFE;
   confirm per speaker if you change routing. `active=0x3F` is only data
   activity, not proof that a given speaker is audible.
5. **APAC decoder and glue** — they live in the upstream
   `luka-dev/mib2q-carplay-rgi` repository and are not part of this
   repository. See `BUILD-DEPENDENCIES-CP103.md` for the exact files and
   include paths.
6. **`cp103_flush` vs `FLUSHBUFFERED`** — full player reset is
   `cp103_flush` (open/tests); at runtime use `flush_range` (selective range
   and FIR history). Do not mix them without understanding.
7. **Performance** — APAC decoding is expensive on the Atom; do not go back to
   holding `s->lock` in the renderer. Any new lock in the audio path needs a
   reason and a concurrency test.

---

## 12. Adding a format / changing routing

1. **Negotiation:** add the index in `cp103_info()` (remember the
   `mainBufferedInfo` pair, stereo fallback and badge).
2. **SETUP:** extend the condition in `cp103_setup()`; add validation in
   `cp103_open()` (channel count, layout).
3. **Decoder:** add a branch in `decode_packet()`/`setup()`; the cookie takes
   precedence over the index; check `spf=1024`, 48 kHz, channels.
4. **Channels:** add the mapping in `convert()`/`slots`, and in `fold_512()`
   if needed; update `test_slots` in `cp_airplay.c`.
5. **Clock/render:** the new format must use PTS on the same 7 056 000 Hz
   timeline and an 8-slot queue; do not lengthen `render_lock`.
6. **Tests:** test `FLUSH`, format switch, pause, `codec`/`cookie`.
7. **Badge:** check the offer does not enable "Dolby Atmos" on 6ch; for the F32
   it stays `65/23`.

---

## 13. References

In this repository:

- [Build dependencies — files needed from the upstream APAC repository](BUILD-DEPENDENCIES-CP103.md)

Upstream project documentation:

- [Buffered Audio Path](https://github.com/luka-dev/mib2q-carplay-rgi/blob/main/docs/audio/BUFFERED_AUDIO_PATH.md)
- [Dolby Atmos / DCX badges](https://github.com/luka-dev/mib2q-carplay-rgi/blob/main/docs/audio/DOLBY_ATMOS.md)
- [APAC codec](https://github.com/luka-dev/mib2q-carplay-rgi/blob/main/docs/audio/APAC_CODEC.md)
- [mib2q-carplay-rgi repository](https://github.com/luka-dev/mib2q-carplay-rgi)

CP103 source files are under `src/carplay/`.
