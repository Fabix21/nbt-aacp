"""Verify the CP103 executable and payload manifest embedded in a PyInstaller installer."""
import hashlib
import json
import sys
from PyInstaller.archive.readers import CArchiveReader

archive = CArchiveReader(sys.argv[1])
binary = archive.extract('payload\\slot\\nbt_carplay')
manifest = json.loads(archive.extract('payload\\manifest.json'))
entries = [x for x in manifest['files'] if x['source'] == 'slot/nbt_carplay']
if len(entries) != 1 or entries[0]['size'] != len(binary):
    raise SystemExit('Incorrect CP103 entry or size in installer')
if entries[0]['sha256'] != hashlib.sha256(binary).hexdigest():
    raise SystemExit('Incorrect CP103 SHA-256 in installer')
if b'[CP103] build=FC1' not in binary or b'[CP103] pcm index=' not in binary or b'--cp103-replay' in binary:
    raise SystemExit('Installer does not contain the production CP103 binary')
print('Installer contains verified CP103:', entries[0]['sha256'])
