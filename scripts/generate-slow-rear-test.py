"""Use the mono announcements from generate-narrated-5.1.py's working folder.

Each word and tone stays in the test channel, even in the surrounds. No
simultaneous front announcement, so a voice in front is a useful observation.
"""
import argparse
import array
import math
from pathlib import Path
import subprocess
import sys
import wave

import imageio_ffmpeg

RATE = 44100
ORDER = ('FL', 'FR', 'C', 'LFE', 'Ls', 'Rs')
FFMPEG = imageio_ffmpeg.get_ffmpeg_exe()
COMMON = [FFMPEG, '-hide_banner', '-loglevel', 'error', '-nostdin']


def segment(folder, name, seconds):
    with wave.open(str(folder / (name + '.wav')), 'rb') as src:
        if (src.getnchannels(), src.getsampwidth(), src.getframerate()) != (1, 2, RATE):
            raise ValueError('Expected 44.1 kHz mono 16-bit recording')
        speech = array.array('h', src.readframes(src.getnframes()))
    peak = max(map(abs, speech))
    if not peak or len(speech) > 5 * RATE:
        raise ValueError('Invalid announcement for ' + name)
    mono = array.array('h', [0]) * (RATE * seconds)
    start = min(RATE // 5, (5 * RATE - len(speech)) // 2)
    mono[start:start + len(speech)] = array.array('h', (round(x * 5400 / peak) for x in speech))
    if seconds == 10:
        # Rear left has one chime per second, rear right has two.
        pair = name == 'Rs'
        hz = 740 if pair else 554
        n = round(.27 * RATE)
        tone = array.array('h')
        for i in range(n):
            t = i / RATE
            phase = 2 * math.pi * hz * t
            env = min(1., i / 600, (n-i) / 1200) * math.exp(-3*t)
            tone.append(round(2850 * env * (math.sin(phase) + .18 * math.sin(phase*2))))
        for second in range(5, 10):
            for offset in ((0, .39) if pair else (0,)):
                pos = round((second + offset) * RATE)
                mono[pos:pos+n] = tone
    block = array.array('h', [0]) * (len(mono) * 6)
    block[ORDER.index(name)::6] = mono
    if len(block) != seconds * RATE * 6:
        raise ValueError('Unexpected segment duration: ' + name)
    return block.tobytes()


def encode(dest, title, pcm):
    subprocess.run(COMMON + ['-y', '-f', 's16le', '-ar', str(RATE), '-channel_layout', '5.1',
                            '-i', 'pipe:0', '-c:a', 'alac', '-metadata', 'title=' + title,
                            '-metadata', 'artist=NBT F32', '-movflags', '+faststart', str(dest)],
                   input=pcm, check=True)
    decoded = subprocess.check_output(COMMON + ['-i', str(dest), '-map', '0:a:0',
                                                 '-c:a', 'pcm_s16le', '-f', 's16le', 'pipe:1'])
    if decoded != pcm:
        raise ValueError('ALAC round trip mismatch for ' + str(dest))
    print(dest.name, len(pcm) // (12 * RATE), 'seconds, PCM verified')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('voices', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if sys.byteorder != 'little':
        raise SystemExit('Requires little-endian PCM')
    args.output.mkdir(parents=True, exist_ok=True)
    front = segment(args.voices, 'FL', 5) + segment(args.voices, 'FR', 5)
    left = segment(args.voices, 'Ls', 10)
    right = segment(args.voices, 'Rs', 10)
    encode(args.output / 'NBT-51-80s.m4a', '5.1 | Przód – lewy tył – prawy tył – przód',
           front + left * 3 + right * 3 + front)
    encode(args.output / 'NBT-51-Ls-60s.m4a', '5.1 | Tylko lewy tył', left * 6)
    encode(args.output / 'NBT-51-Rs-60s.m4a', '5.1 | Tylko prawy tył', right * 6)
