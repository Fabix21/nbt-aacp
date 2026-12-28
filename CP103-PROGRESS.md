# CP103 5.1 — development progress through 0131

This branch is an experimental, source-focused snapshot of work on buffered
CarPlay audio for BMW NBT. It is based on upstream `main` at
`f564d09ddc48075878b978aab59e8b067515a42d`. The source commit combines the
CP103 integration and revision 0131 code with that upstream baseline; it is
not a byte-for-byte copy of the complete experimental 0131 checkout.

## Progress

- Multichannel playback experiments added source selections 0123/0122 (USB),
  00FC (Music Collection), and 0027 (DVD), with the A2I factory output setup
  used for multichannel sources and a stereo fallback.
- The buffered type-103 path handles APAP packets, APAC 5.1 or AAC stereo,
  timing and anchors, flushes, conversion to 44.1 kHz, and A2I output.
  CP103 is enabled only in diagnostic/offline builds using the relevant
  compile-time flag; it is not enabled by a plain upstream build.
- In vehicle tests before 0131, the owner reported discrete 5.1 and stereo
  playback over CP103. Both had audible interruptions. The six-channel F32
  setup offers APAC 65 and AAC 23 with DCX enabled; 0128 stopped offering 66.
- Revision 0130 added contention counters and fixed handling of an observed
  state-only empty APAP extension. The 0130 logs showed substantial inserted
  silence while the mixer could not acquire the session lock.
- Revision 0131 stages decoded frames before briefly acquiring a separate
  render lock, so the mixer no longer waits for decoding under the session
  lock. It also adds render and lock-wait counters. See
  [CP103-MECHANISM.md](CP103-MECHANISM.md) for the architecture and details.

## Validation and open work

The separate experimental 0131 source snapshot passed its offline QNX
emulator checks twice, including concurrent producer/render/flush and
rendering while the producer holds the session lock. Those results do **not**
verify the exact source tree on this branch: the upstream-based combination
has not yet been built or tested. The 0131 contention fix still needs an
in-car listening test and logs; the earlier reports of successful 5.1 do not
prove that 0131 fixes the interruptions.

Starting playback only after connecting CarPlay was also reported as a
separate unresolved issue: logs showed a realtime 102 stream taking over in
some sessions while CP103 had rendered no frames. Further investigation is
needed. Physical channel routing should be verified per speaker when changed.

## What is not included

- The APAC decoder and bridge/APAP protocol implementation from
  [`luka-dev/mib2q-carplay-rgi`](https://github.com/luka-dev/mib2q-carplay-rgi)
  are not vendored here. [BUILD-DEPENDENCIES-CP103.md](BUILD-DEPENDENCIES-CP103.md)
  lists the required files and include paths.
- The experimental `offline/` build and replay helpers and CP103 emulator
  scripts are absent from this branch. Existing upstream `scripts/` are not a
  proven replacement for those helpers.
- The QNX 6.5 toolchain, external dependency trees and built libraries are not
  provided as part of this CP103 work. FAAD2, Monocypher, lwIP, Mbed TLS,
  Opus and FFmpeg are among the required inputs; see the dependency note and
  the existing upstream build scripts for details.
- Experimental installers, compiled `nbt_carplay`, generated emulator outputs,
  vehicle logs, and local reference checkouts are not included.

The earlier experimental test results cannot be reproduced from this branch
alone. Obtain the missing components and helpers separately and validate the
combined tree before proposing it for integration.
