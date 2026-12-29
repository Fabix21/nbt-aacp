# Experimental CarPlay 5.1 fork

This branch builds on upstream release `94fa753` and adds a buffered CP103/APAC
path for CarPlay. On the tested BMW F32, six separate channels were heard via
USB source 0123 and Music Collection source 00FC when the native player had a
5.1 track selected. The native player's channel layout still controls the
result: selecting a stereo track limits CarPlay to stereo. Forcing 5.1 without
a native 5.1 track remains unsolved. Badge text alone does not prove 5.1.

Choose the appropriate Playback method in iDrive; the change needs a restart.
Keep a known-working slot when testing experimental builds. Vehicle-specific
traces, original proprietary binaries, decoder sources, and credentials are
not part of this branch.

## Building and updating

The upstream `build_all.py` builds the normal CarPlay program, **not** the
CP103 variant. The stock upstream build workflow is disabled on this fork to
avoid labelling a stereo-only installer as a 5.1 build. The local experimental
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

For a new upstream version, merge the chosen upstream release into a new fork
branch, resolve the CarPlay/knob/settings conflicts, run the tests and verify
the CP103 binary and payload manifest before packaging. Do not distribute the
normal upstream build as a 5.1 build. Actual multichannel playback requires an
in-car test.
