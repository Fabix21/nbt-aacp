# F3 and 00FC audio routing audit · CP103 0145

The F32 listener heard a left-surround-only signal at the left front on F3.
The same installation has reproduced discrete surround on 00FC. The 0144
panel showed APAC 5.1, eight mixer slots, no write errors and a queued C2A
report. These observations cover different stages. Neither the iPhone badge
nor a queued status establishes what reached the speakers.

## What the BMW references show

Run `python scripts/audit_f3_routes.py PATH_TO_AUDIOPROCESS` against a local
reference. Use `python scripts/test_audit_f3_routes.py` for synthetic checks.
The reader matches two known ARM ELF32 layouts and fails on unknown
constructors. No BMW image, raw dump or private log is included.

| Input | Device | Source | Descriptor words 2,7 | Registry key → raw allocation |
|---|---|---|---|---|
| 2013 and 2014 | AuxInOE1 (24/50) | 00F3 | 1,0 | 1 → 4 |
| 2013 and 2014 | AuxInHDD1 (24/40) | 00EA | 1,0 | 1 → 4 |
| 2013 and 2014 | AuxInHDD1 (24/40) | 00FC | 2,5 | 2 → 12 |

Each listed route occurs six times per image. HDD1 registers both keys.
OE1 registers only key 1. Its 2013 aliases 00F4 and 00F5 also have 1,0.
No OE1 descriptor with the 00FC pattern was found. These are reference
images. The Intel-side player from the vehicle identifies both OE1 and HDD1,
but does not establish that the car runs either ARM image.

In the 2014 resource manager, the device controllers enumerate the registered
source keys. The reader returns two bytes per key, logged as type and
channels. The second byte becomes the first byte of a per-source record.
After the device reaches state 3, the synchronous source job builder validates
the requested key and copies this value into the job. The subrequest builder
uses the saved count, and a quantity change reads the source record again.
There is a separate path with zero initial allocation while the device is
unready. An apparent bandwidth override belongs to a MOST **sink** request.
It supplies no demonstrated way for CarPlay to add a source key.

The 4 and 12 values are resource units. Their ratio fits stereo versus six
channels at equal sample width. Do not equate them to speaker counts,
the Intel router CC, PCM slot numbers, or the layout byte in C2A. No
observed path connects an amp-directed C2A status to editing this source
registry. Do not try an unregistered F3 source number. This limits the
evidence for a direct stock F3 path without proving it impossible.

## Audit findings and changes

* With a rear-only input, the normal mixer puts 0.28 × Ls on the left monitor
  and also preserves Ls in slot 5. Hearing it at the front therefore has
  two plausible explanations, monitor selection and downstream mixing.
  The new optional F3 probe removes only the monitor contribution on clean
  APAC media. It leaves speech, prompts and stereo available. A missing
  monitor mapping disables isolation. The existing F3 option remains available.
* Realtime stereo previously looked like a missing buffered tick to the APAC
  heartbeat. It could keep a stale positive indication for up to 600 ms.
  Clear it on the first successful realtime write. Preserve tolerance for
  short buffered gaps. This fix does not establish discrete F3 playback.
* Reviewed the C2A ownership and restore checks. A source change, ambiguous
  owner or newer player report can invalidate an operation. Neither the source
  numbers nor the set of supported C2A routes changed. No USB, USB2 or DVD
  auto-reporting. No firmware, coding, decoder or license changes.
* Statistics now shows both monitor peaks and isolates the test state by
  source and format. The local JSON download covers up to 30 seconds in the
  active tab, with relative sample age, a fixed list of counters, addresses
  and levels. Null rows indicate unavailable telemetry. Peak levels cover a
  rolling sequence of roughly 500 ms measurement windows, not audio samples.
  Queued means accepted for sending. There is no amplifier acknowledgement.

## Verification

Build `c8c253c2` uses upstream 210 and the 0144 base. The local version
has the expected `+DIRTY` suffix because the commit is local only.

* Linux host tests passed for both menus, MOST, metering over 620157 blocks,
  all three audio configurations and loss recovery. The realtime regression
  checks the first stereo write. Web tests cover history expiry, field
  filtering, mute display and single-channel WAV generation.
* QNX replay passed all six impulse inputs for 00FC, normal F3 and the F3
  probe. Slots 2–7 matched the control sample for sample with silent probe
  monitors. Realtime, APAC/AAC transitions, prompts, reconnection, and the
  1505280-frame resampling run passed. The emulator has no physical MOST amp.
* Windows installer checks passed. The final archive was unpacked and
  compared against all 1051 source files. The 45 payload entries passed
  hash and feature validation. Existing warnings in the upstream cluster
  and iDrive code remain outside this change.

## Decisive next observation

Follow [the in-car A/B/C procedure](TEST-0145-PL.md). If silencing the
monitor silences F3 while the discrete signal remains active, prioritize
the native route allocation and look for a supported wider OE descriptor in
the actual ARM version. If front output survives, trace the downstream mixer
and DSP. If rear output survives, check all six channels before claiming a
solution. Using 00FC audio while retaining an F3 user interface would be a
separate design and must not be reported as native F3 surround.
