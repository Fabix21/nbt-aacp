#!/usr/bin/env python3
"""Create a spoken stereo 2.0 MKV control for the BMW USB 5.1 test.

Windows needs Microsoft Paulina Desktop, System.Speech, Pillow and
imageio-ffmpeg. The output is original non-musical spoken test signals.
"""
import array
import base64
import math
import subprocess
import sys
import tempfile
import wave
from pathlib import Path
import imageio_ffmpeg
from PIL import Image, ImageDraw, ImageFont

RATE = 48000
SECONDS = 28
out = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path('NBT-Test-2.0-USB.mkv').resolve()
out.parent.mkdir(parents=True, exist_ok=True)
ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()

with tempfile.TemporaryDirectory(prefix='nbt-stereo-') as name:
    work = Path(name)
    def ps_quote(s):
        return "'" + str(s).replace("'", "''") + "'"
    phrases = [('intro', 'Test stereo, dwa kanały.'), ('left', 'Lewy kanał.'),
               ('right', 'Prawy kanał.'), ('both', 'Oba kanały.')]
    ps = ["Add-Type -AssemblyName System.Speech",
          "$s = New-Object System.Speech.Synthesis.SpeechSynthesizer",
          "$s.SelectVoice('Microsoft Paulina Desktop')", "$s.Rate = 0", "$s.Volume = 90",
          "$f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(48000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)"]
    for label, text in phrases:
        ps += ["$s.SetOutputToWaveFile(" + ps_quote(work / (label + '.wav')) + ", $f)",
               "$s.Speak(" + ps_quote(text) + ")", "$s.SetOutputToNull()"]
    ps.append('$s.Dispose()')
    encoded = base64.b64encode(('\n'.join(ps)).encode('utf-16le')).decode('ascii')
    subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-EncodedCommand', encoded], check=True)

    pcm = array.array('h', [0]) * (SECONDS * RATE * 2)
    def speech(label, start, channels):
        with wave.open(str(work / (label + '.wav')), 'rb') as src:
            assert (src.getnchannels(), src.getsampwidth(), src.getframerate()) == (1, 2, RATE)
            samples = array.array('h'); samples.frombytes(src.readframes(src.getnframes()))
        for i, sample in enumerate(samples):
            for ch in channels:
                pcm[(round(start * RATE) + i) * 2 + ch] = int(sample * .45)
    def beep(start, channels):
        n = round(.4 * RATE)
        for i in range(n):
            t = i / RATE
            gain = min(1., t / .02, (.4-t) / .02)
            v = round(.13 * 32767 * gain * math.sin(2 * math.pi * 700 * t))
            for ch in channels:
                pcm[(round(start * RATE) + i) * 2 + ch] = v
    speech('intro', .5, (0, 1))
    speech('left', 5, (0,))
    speech('right', 12, (1,))
    speech('both', 19, (0, 1))
    for start, channels in [(7, (0,)), (14, (1,)), (21, (0, 1))]:
        for j in range(3): beep(start + .7*j, channels)
    audio = work / 'stereo.wav'
    with wave.open(str(audio), 'wb') as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(RATE); w.writeframes(pcm.tobytes())

    image = Image.new('RGB', (640, 360), '#101827')
    d = ImageDraw.Draw(image)
    fonts = Path('C:/Windows/Fonts')
    title = ImageFont.truetype(str(fonts / 'arialbd.ttf'), 42)
    sub = ImageFont.truetype(str(fonts / 'arial.ttf'), 26)
    d.text((30, 35), 'TEST STEREO 2.0', fill='#5fe0c3', font=title)
    d.text((30, 110), 'Plik kontrolny USB BMW', fill='#eef5fd', font=sub)
    d.text((30, 160), 'Lewy  /  prawy  /  oba kanały', fill='#eef5fd', font=sub)
    d.text((30, 245), 'Odtwórz, zatrzymaj i wróć do CarPlay.', fill='#b9ccdc', font=sub)
    img = work / 'frame.png'; image.save(img)
    command = [ffmpeg, '-hide_banner', '-loglevel', 'error', '-y', '-loop', '1', '-framerate', '25',
               '-i', str(img), '-i', str(audio), '-t', str(SECONDS), '-map', '0:v:0', '-map', '1:a:0',
               '-c:v', 'libx264', '-profile:v', 'baseline', '-pix_fmt', 'yuv420p', '-r', '25',
               '-c:a', 'ac3', '-b:a', '448k', '-ar', str(RATE), '-ac', '2',
               '-metadata', 'title=BMW NBT - Test stereo 2.0', str(out)]
    subprocess.run(command, check=True)
print('Created', out)
