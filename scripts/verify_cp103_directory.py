"""Check every payload item plus the production CarPlay/knob/HMI/remote contract."""
import argparse
import hashlib
import json
from pathlib import Path
import re


def revision():
    header = Path(__file__).resolve().parents[1] / "src/carplay/surround/audio_profiles.h"
    return re.search(r'^#define NBT_CP_REVISION "(\d{4})"$', header.read_text(), re.M)[1]


def verify(payload, automatic):
    manifest = json.loads((payload / 'manifest.json').read_text(encoding='utf-8'))
    files = set()
    for entry in manifest['files']:
        name = entry['source']
        path = (payload / name).resolve()
        if name in files or not path.is_relative_to(payload.resolve()):
            raise ValueError(f'Invalid manifest path {name}')
        files.add(name)
        data = path.read_bytes()
        if len(data) != entry['size'] or hashlib.sha256(data).hexdigest() != entry['sha256']:
            raise ValueError(f'Size or digest mismatch for {name}')

    def require(name, *markers):
        if 'slot/' + name not in files:
            raise ValueError(f'{name} missing from manifest')
        data = (payload / 'slot' / name).read_bytes()
        if not data.startswith(b'\x7fELF\x01') or data[18:20] != b'\x03\x00':
            raise ValueError(f'Unexpected architecture for {name}')
        for token in markers:
            if token not in data:
                raise ValueError(f'{name} missing {token!r}')
        return data

    carplay = require('nbt_carplay', b'[CP103] build=FC1', b'[CP103] pcm index=')
    knob = require('nbt_knob')
    for test in (b'--cp103-replay', b'--fc-layout-test', b'--fc-layout-refresh',
                 b'/dev/sysregs/AUDIO_CHANNEL_0', b'/nbt-surround-apac-replay'):
        if test in carplay or test in knob:
            raise ValueError(f'Diagnostic-only marker {test!r} in production')
    if automatic:
        name = b'/nbt-surround-apac'
        require('nbt_carplay', name, b'NBT_F3_51',
                f'revision={revision()} layout=auto-c2a'.encode())
        require('nbt_knob', name, b'NBT_F3_51', b'C2A %s', b'[Surround]', b'[FC gap]')
        require('nbt_carplay', b'F3 slots 2-7 test')
        require('nbt_carplay', b'[F3 wide] A2I ready')
        require('nbt_knob', b'[F3 wide]', b'AuxInOE1')
        require('native_service', b'f3-wide')
        require('libNbtAndroidAutoMain.so', b'f3-wide', b'F3 (wide init)')
        require('native_service', b'f3-51', b'f3-slots', b'NBT_F3_51')
        require('libNbtAndroidAutoMain.so', b'f3-51', b'F3 (5.1 test)', b'f3-slots', b'F3 (test slots 2-7)')
        require('nbt_remote', name, b'Stats_SurroundWave', b'surroundPeaks', b'surroundMonitor',
                b'Stats_AudioExport', b'surroundSave', b'NBTPACK1', b'bmwKind', b'TX SrcNr')
    print(f"Verified {manifest['version']}, {len(files)} items, auto C2A check={automatic}")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('payload', type=Path)
    parser.add_argument('--auto-eq', action='store_true')
    args = parser.parse_args()
    verify(args.payload, args.auto_eq)
