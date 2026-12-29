"""Run the downloaded BMW-NBT-Emulator viewer with QEMU TCG (software CPU).

The upstream viewer decides WHPX vs TCG only from HypervisorPresent. On a
VM without nested virtualization that says True while QEMU's WHPX fails; this
wrapper forces the TCG path so the same native-profile image can boot.
Extra arguments are passed to viewer.py, e.g. --smoke-test 30 --native.
"""
import sys
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EMULATOR = Path(os.environ.get("NBT_EMULATOR_ROOT", ROOT / "references/BMW-NBT-Emulator-src/BMW-NBT-Emulator-main"))
RUNNER = EMULATOR / "work/graphics-port/hmi-runner"
sys.path.insert(0, str(RUNNER))
import viewer  # noqa: E402
import run_hmi  # noqa: E402

run_hmi.hypervisor_available = lambda: False
if os.environ.get("NBT_EMULATOR_IMAGE"):
    viewer.NATIVE_IFS = Path(os.environ["NBT_EMULATOR_IMAGE"])
sys.argv = [str(RUNNER / "viewer.py")] + sys.argv[1:]
viewer.main()
