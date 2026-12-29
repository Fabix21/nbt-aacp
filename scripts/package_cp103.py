"""Insert a production CP103 binary in a prepared installer payload and verify it."""
import argparse
import hashlib
import json
import os
from pathlib import Path


def install(binary: Path, payload: Path) -> None:
    data = binary.read_bytes()
    if not data.startswith(b'\x7fELF\x01\x01') or data[18:20] != b'\x03\x00':
        raise ValueError('Expected an ELF32 little-endian x86 executable')
    if b'[CP103] build=FC1' not in data or b'[CP103] pcm index=' not in data:
        raise ValueError('Not a production CP103 binary')
    if b'--cp103-replay' in data:
        raise ValueError('Offline replay binary must not be installed')
    manifest_path = payload / 'manifest.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    matches = [item for item in manifest['files'] if item['source'] == 'slot/nbt_carplay']
    if len(matches) != 1:
        raise ValueError('Expected one slot/nbt_carplay manifest entry')
    target = payload / 'slot' / 'nbt_carplay'
    if not target.is_file():
        raise ValueError('Prepared payload is missing slot/nbt_carplay')
    target.write_bytes(data)
    matches[0]['size'] = len(data)
    matches[0]['sha256'] = hashlib.sha256(data).hexdigest()
    temp = manifest_path.with_suffix('.json.tmp')
    temp.write_text(json.dumps(manifest, indent=2) + '\n', encoding='utf-8')
    os.replace(temp, manifest_path)
    for item in manifest['files']:
        source = payload / item['source']
        content = source.read_bytes()
        if len(content) != item['size'] or hashlib.sha256(content).hexdigest() != item['sha256']:
            raise ValueError('Payload verification failed: ' + item['source'])
    print('CP103 payload verified:', matches[0]['sha256'], len(data), 'bytes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', type=Path)
    parser.add_argument('--payload', type=Path, default=Path('installer/payload'))
    args = parser.parse_args()
    install(args.binary, args.payload)
