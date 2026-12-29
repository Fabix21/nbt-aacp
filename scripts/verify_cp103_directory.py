"""Verify CP103 in a PyInstaller one-directory installer payload."""
import hashlib
import json
import sys
from pathlib import Path

payload = Path(sys.argv[1])
binary = (payload / 'slot' / 'nbt_carplay').read_bytes()
manifest = json.loads((payload / 'manifest.json').read_text(encoding='utf-8'))
entries = [x for x in manifest['files'] if x['source'] == 'slot/nbt_carplay']
if len(entries) != 1 or entries[0]['size'] != len(binary):
    raise SystemExit('Incorrect CP103 entry or size in installer')
if entries[0]['sha256'] != hashlib.sha256(binary).hexdigest():
    raise SystemExit('Incorrect CP103 SHA-256 in installer')
if b'[CP103] build=FC1' not in binary or b'[CP103] pcm index=' not in binary or b'--cp103-replay' in binary:
    raise SystemExit('Installer does not contain production CP103')
print('Installer contains verified CP103:', entries[0]['sha256'])
