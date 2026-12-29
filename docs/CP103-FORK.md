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
documentation-only changes) and supports `workflow_dispatch`. GitHub requires
the workflow file on the default branch for manual dispatch to appear; use a
branch push until that prerequisite is met. It produces an Actions artifact,
retained for seven days, and never creates a GitHub Release.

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
