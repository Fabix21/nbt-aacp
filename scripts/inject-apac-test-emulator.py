"""Build a copy of the BMW-NBT-Emulator native IFS with apac_frames_test run at boot.

Private development aid: source image is untouched; output is a separate IFS.
The test prints into /dev/ser1 (serial_com1.log of the emulator run).
"""
import os
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EMULATOR = Path(os.environ.get("NBT_EMULATOR_ROOT", ROOT / "references/BMW-NBT-Emulator-src/BMW-NBT-Emulator-main"))
APAC = Path(os.environ.get("NBT_APAC_REF", ROOT / "references/mib2q-apac")) / "apac_decoder"
SOURCE = EMULATOR / "work/bridge-v2/ifs/walthread_keyboard_dma_v2_native.ifs"
TEST = APAC / ".build-i686-qnx-emu/apac_frames_test"
if not TEST.is_file():
    TEST = APAC / ".build-i686-qnx/apac_frames_test"
FIXTURE = APAC / "tests/fixtures/frames.bin"
OUT_DIR = EMULATOR / "work/apac-test"
OUTPUT = OUT_DIR / "native_apac_test.ifs"
ANCHOR = b"echo HMI_ORIGINAL_RUN_TEST;"
INSERT = (b"echo NBT_APAC_TEST_START > /dev/ser1; "
          b"/boot/bin/apac_frames_test /boot/test/frames.bin > /dev/ser1 2>&1; "
          b"echo NBT_APAC_TEST_DONE > /dev/ser1; ")

sys.path.insert(0, str(EMULATOR / "tools"))
from inspect_nbt_ifs import find_imagefs  # noqa: E402
from repack_nbt_ifs import repack  # noqa: E402

def patch_script(data: bytes, anchor: bytes, insert: bytes) -> bytes:
    result = bytearray()
    offset = 0
    patched = 0
    while offset + 4 <= len(data):
        size = struct.unpack_from("<H", data, offset)[0]
        if not size:
            result.extend(data[offset:])
            break
        record = data[offset:offset + size]
        if anchor in record:
            if record.count(anchor) != 1:
                raise SystemExit("anchor occurs more than once in a record")
            record = record.replace(anchor, insert + anchor)
            record = bytearray(record)
            record.extend(b"\0" * (-len(record) % 4))
            if len(record) > 0xFFFF:
                raise SystemExit("patched startup record too long")
            struct.pack_into("<H", record, 0, len(record))
            patched += 1
        result.extend(record)
        offset += size
    if patched != 1:
        raise SystemExit("expected exactly one HMI start record, got %d" % patched)
    return bytes(result)

def main() -> int:
    for path in (SOURCE, TEST, FIXTURE):
        if not path.is_file():
            raise SystemExit("missing: %s" % path)
    image = SOURCE.read_bytes()
    entry = next(e for e in find_imagefs(image)["entries"] if e["path"] == "proc/boot/.startupscript")
    script = image[entry["absolute_offset"]:entry["absolute_offset"] + entry["size"]]
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    script_path = OUT_DIR / "startupscript-acap-test.bin"
    script_path.write_bytes(patch_script(script, ANCHOR, INSERT))
    OUTPUT.unlink(missing_ok=True)
    repack(SOURCE, OUTPUT, {"proc/boot/.startupscript": script_path},
           {"boot/bin/apac_frames_test": TEST, "boot/test/frames.bin": FIXTURE}, add_mode=0o755)
    print("built %s (%d bytes)" % (OUTPUT, OUTPUT.stat().st_size))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
