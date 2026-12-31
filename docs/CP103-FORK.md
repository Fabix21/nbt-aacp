# CarPlay 5.1 on NBT

Build 0144 uses upstream 210 (`8335a3a7`) and the CP103 changes from 0143.
Keep the working slot when testing. Change **Settings → Sound → Playback method**
and restart NBT for the new selection to take effect.

| Playback method | Buffered media | Automatic C2A |
| --- | --- | --- |
| Music Collection (00FC) | APAC / AAC | 24/40, source 2 |
| F3 (5.1 test) | APAC / AAC | 24/50, source 1, experimental |
| Automatic (F3) | Original playback | Off |
| USB (0123) | APAC / AAC | Off |
| USB2 (0122), DVD (0027), Legacy (F6) | Original playback | Off |

On the test F32 with Harman Kardon, build 0142 played discrete surround
through 00FC with stereo selected in Music Collection. That session began
with a multichannel track selected. A cold boot with an empty collection
and the F3 path still need listening tests. No USB music stick is needed for 00FC.

## Control and audio boundaries

- `src/carplay/surround/audio_profiles.h` separates CP103 negotiation, factory
  PCM output and amplifier notifications. F3 multichannel requires explicit opt-in.
- CP103 offers 65 (APAC 5.1) and 23 (AAC stereo) at 48 kHz. Format 66 can be
  folded into six channels in the decoder and is covered by replay. Advertising
  it previously caused misleading badges. Eight A2I slots do not imply height speakers.
- The FIR converts 48 kHz to 44.1 kHz at 147/160. Slots 0–1 carry the monitor.
  Slots 2–7 carry L, R, C, Ls, Rs, LFE. Build 0144 retains the previous queue,
  layout flags and priming. The mixer publishes peaks in shared RAM without
  waiting for MOST or browser clients.
- `most_layout.hpp` resolves amp 22/02 and both candidate player entries using
  the MOST registry. Only the selected, active source can trigger a Get.
  After 350 ms of recent APAC output, the knob requests C2A. A missing reply
  gets one more request. An ambiguous owner or unknown template suppresses the report.
- A supported stereo reply is copied to a Status for the amp, using the
  knob client's own address. The outgoing layout byte becomes 0D. The report
  uses the selected player slot and 44.1 kHz code 02. The original eight
  bytes are saved for restore. A later native report to the amp takes precedence.
- An unsuccessful local send has up to two retries at least 250 ms apart.
  Reports need a new Get. Changing route or client discards the old state.
  Queue acceptance is only a local result. Check the physical speakers.

## Diagnostics

On ENET open [Statistics](http://169.254.199.99:8000/) after enabling the web
interface in Developer Options. The CarPlay audio section shows mixer peak
levels, buffered format, MOST owners, C2A status, partial or empty blocks and
write errors. A partial block can occur on pause or seek. Counters are local
to the current processes. An address of zero is shown as a dash.

The WAV button generates an 18-second 48 kHz WAVEFORMATEXTENSIBLE file
in the browser. At low volume, check L, R, C, LFE, Ls, Rs in three-second
windows. A phone player can downmix the file. Verify APAC in Statistics and
compare with a known multichannel player. Save `knob.log` and `carplay-1.log`
right away. `[Surround]` identifies route and C2A events. `[CP103]` includes
format and render counters. Receiver CPU time is cumulative over the receive
thread, including socket work, when supported by QNX.

## Building and updating

Run `sh scripts/test_surround.sh` on Linux and `node scripts/test_surround_web.js`
before packaging. Set `NBT_FC_AUTO_EQ=1` for **both** the full QNX build and
the CP103 build. With the local emulator inputs, run `python offline/check.py`.
Verify the packaged payload with
`python scripts/verify_cp103_directory.py <payload-directory> --auto-eq`.

The upstream `build_all.py` builds the normal CarPlay program, **not** the
CP103 variant. The stock upstream build workflow is disabled on this fork to
avoid labelling a stereo-only installer as a 5.1 build. The experimental
build used a full upstream build, then `offline/build_fc.py` with the matching
`NBT_DEPS_CACHE`, external `NBT_APAC_REF`, and `NBT_TOOLCHAIN`. The resulting
`nbt_carplay` was inserted into the installer payload and its manifest size
and SHA-256 were updated before packaging. The offline test build is not a
replacement: it refuses normal startup.

The external decoder reference used for this work was
`luka-dev/mib2q-carplay-rgi` at `ac6817a38d68e34a8e8d38f08e84f2a08644af89`.
It is not vendored here. Its NOTICE specifies GPL-3.0-or-later; upstream NBT
AACP uses PolyForm Noncommercial. The combined binary's licensing and the
rights to the decoder's inputs and other build dependencies need review before
distributing installers or publishing automated build artifacts. Separately,
the upstream Windows build needs a QNX SDK and private build inputs.

## GitHub Actions

`Build experimental CP103 5.1` runs on pushes to `fabix/**` (except
documentation-only changes) and supports manual dispatch on the fork branch.
A Linux job tests source selection, C2A retries, the mixer, network loss and
browser export before the Windows job. A successful run retains the installer
artifact for seven days and publishes a prerelease with a ZIP, SHA-256 and
recent commit subjects. The tag points to the workflow commit. The profile
revision and the GitHub run number identify separate builds.

The build reads encrypted, split inputs from the separate private repository
`Fabix21/nbt-cp103-build-inputs`, pinned to a specific commit. The repo uses a
read-only deploy key stored as the `CP103_INPUTS_DEPLOY_KEY` Actions secret;
`RES_7Z_PASSWORD` holds the archive password. The workflow reassembles the
archive and verifies its SHA-256 before extraction. `hmi-libs`, `QNX650`,
`qnxconfig`, and `pem` are siblings in that encrypted archive. Provision
these files only where permitted and never commit plaintext copies. The build
also downloads the exact decoder commit above and the SHA-256-pinned NBT toolchain 1.6.0.
After the normal build it builds the production CP103 binary, verifies its
markers, updates and checks the payload manifest, runs installer tests, then
verifies that the final PyInstaller EXE contains the same CP103 binary.

Actions artifacts are accessible to people with repository read access; in a
public repository they are not a substitute for private storage. The EXE may
include private PEM/build inputs. Confirm distribution rights and artifact
access before enabling this workflow or uploading credentials. The first run
must be checked in Actions; an uploaded artifact is not an in-car test.

For a new upstream version, merge the chosen upstream release into a new fork
branch, resolve the CarPlay/knob/settings conflicts, run the tests and verify
the CP103 binary and payload manifest before packaging. Do not distribute the
normal upstream build as a 5.1 build. Actual multichannel playback requires an
in-car test.
