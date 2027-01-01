"""Build the standalone QNX probe and package the ENET reader. No car access."""
import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
sys.path.insert(0, str(ROOT / 'installer'))
import build_qnx as qnx
from nbt_aa_installer import posix_cksum


def build(dest):
    if dest.exists():
        raise SystemExit(f'Choose a new output file, {dest} exists')
    ref = ROOT / 'src/android_auto/knob/ref'
    qnx.use_toolchain()
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([qnx.tool('qcc'), *qnx.CXX, '-I' + ref.as_posix(),
                        (HERE / 'main.cpp').as_posix(), (ref / 'dsi_client.cpp').as_posix(),
                        '-o', 'nbt_source_map'], cwd=work, check=True)
        elf = (Path(work) / 'nbt_source_map').read_bytes()
    if elf[:6] != b'\x7fELF\x01\x01' or elf[18:20] != b'\x03\0':
        raise ValueError('Expected a 32-bit little-endian x86 executable')
    script = (HERE / 'read.ps1').read_text(encoding='ascii')
    script = script.replace('@SHA256@', hashlib.sha256(elf).hexdigest())
    script = script.replace('@CKSUM@', str(posix_cksum(elf)))
    with zipfile.ZipFile(dest, 'x', zipfile.ZIP_DEFLATED) as z:
        z.writestr('nbt_source_map', elf)
        z.writestr('read.ps1', script.replace('\n', '\r\n'))
        z.writestr('START.bat', (HERE / 'START.bat').read_text().replace('\n', '\r\n'))
        for f in (HERE / 'README.md', ROOT / 'LICENSE', ROOT / 'NOTICE.md', ROOT / 'LICENSE-GPL-3.0.txt'):
            z.write(f, f.name)
    print(hashlib.sha256(dest.read_bytes()).hexdigest(), dest)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        raise SystemExit('Usage: python scripts/source-map/build.py OUTPUT.zip')
    build(Path(sys.argv[1]).resolve())
