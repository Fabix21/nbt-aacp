"""Build the stand-alone RAM probe with the existing QNX SDP. No deployment."""
from pathlib import Path
import subprocess
import sys
import hashlib

here = Path(__file__).resolve().parent
repo = here.parents[1]
sys.path.insert(0, str(repo / 'scripts'))
import build_qnx as sdk

sdk.use_toolchain()
ref = repo / 'src/android_auto/knob/ref'
out = repo / 'build/fc-route'
out.mkdir(parents=True, exist_ok=True)
target = out / 'fc_route'
subprocess.run([sdk.tool('qcc'), *sdk.CXX, '-I'+ref.as_posix(), here/'fc_route.cpp',
                ref/'most/client.cpp', ref/'dsi_client.cpp', '-o',target], cwd=out, check=True)
subprocess.run([sdk.tool('ntox86-strip'), target], check=True)
b = target.read_bytes()
assert b[:6] == b'\x7fELF\x01\x01' and b[18:20] == b'\x03\x00'
assert b'FC EQ t=' in b and b'FC READY' in b
print(target, len(b), hashlib.sha256(b).hexdigest())
