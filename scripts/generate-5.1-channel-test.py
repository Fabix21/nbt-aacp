#!/usr/bin/env python3
"""Create a discrete, non-musical 5.1 WAVE_FORMAT_EXTENSIBLE channel probe."""
import math
import struct
import sys
from pathlib import Path

RATE = 44100
CHANNELS = 6
SECONDS = 22
AMP = 0.15 * 32767
# Windows 5.1 speaker mask 0x3f: FL, FR, FC, LFE, back left, back right.
FREQUENCIES = (440, 554, 660, 65, 784, 880)
FRAMES = RATE * SECONDS
DATA_SIZE = FRAMES * CHANNELS * 2
dest = Path(sys.argv[1]) if len(sys.argv) > 1 else Path('test-kanalow-5.1.wav')
dest.parent.mkdir(parents=True, exist_ok=True)
with dest.open('wb') as out:
    out.write(struct.pack('<4sI4s', b'RIFF', 60 + DATA_SIZE, b'WAVE'))
    out.write(struct.pack('<4sIHHIIHHH', b'fmt ', 40, 0xfffe, CHANNELS, RATE,
                          RATE * CHANNELS * 2, CHANNELS * 2, 16, 22))
    out.write(struct.pack('<HI', 16, 0x3f))
    out.write(bytes.fromhex('0100000000001000800000aa00389b71'))
    out.write(struct.pack('<4sI', b'data', DATA_SIZE))
    for frame in range(FRAMES):
        t = frame / RATE
        channel = int((t - 3) // 3) if t >= 3 else -1
        values = [0] * CHANNELS
        if 0 <= channel < CHANNELS:
            section = t - (3 + 3 * channel)
            pulse = int(section / 0.6)
            pos = section - pulse * 0.6
            if pulse < 3 and pos < 0.4:
                envelope = min(1.0, pos / 0.02, (0.4 - pos) / 0.02)
                values[channel] = round(AMP * envelope * math.sin(2 * math.pi * FREQUENCIES[channel] * pos))
        out.write(struct.pack('<6h', *values))
print(dest)
