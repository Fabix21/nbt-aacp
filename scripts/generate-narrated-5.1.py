#!/usr/bin/env python3
"""Generate a spoken, visual, discrete-channel 5.1 diagnostic (Windows).

Requires Pillow, imageio-ffmpeg and a Polish Windows System.Speech voice.
Announcement is on FL+FR; the three test tones use only the selected channel.
"""
import array
import base64
import json
import math
import subprocess
import sys
import wave
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import imageio_ffmpeg

RATE = 44100
CHANNELS = 6
OUT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path('narrated-5.1').resolve()
WORK = Path(sys.argv[2]).resolve() if len(sys.argv) > 2 else OUT / 'work'
OUT.mkdir(parents=True, exist_ok=True)
WORK.mkdir(parents=True, exist_ok=True)
TESTS = [
    ('FL', 'PRZEDNI LEWY', 'Przedni lewy. Wsłuchaj się z przodu, po lewej.'),
    ('FR', 'PRZEDNI PRAWY', 'Przedni prawy. Wsłuchaj się z przodu, po prawej.'),
    ('C', 'ŚRODKOWY', 'Środkowy. Wsłuchaj się z przodu, na środku.'),
    ('LFE', 'KANAŁ BASOWY LFE', 'Kanał basowy. Teraz usłyszysz niski dźwięk.'),
    ('Ls', 'TYLNY LEWY', 'Tylny lewy. Wsłuchaj się z tyłu, po lewej.'),
    ('Rs', 'TYLNY PRAWY', 'Tylny prawy. Wsłuchaj się z tyłu, po prawej.'),
]
intro = 'Test kanałów pięć jeden. Zapowiem kanał, a następnie zagrają trzy sygnały.'

def ps_quote(s):
    return "'" + str(s).replace("'", "''") + "'"

ps = ["Add-Type -AssemblyName System.Speech", "$s = New-Object System.Speech.Synthesis.SpeechSynthesizer",
      "$s.SelectVoice('Microsoft Paulina Desktop')", "$s.Rate = 0", "$s.Volume = 90",
      "$f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(44100, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)"]
spoken = [('intro', intro)] + [(c, text) for c, _, text in TESTS]
for name, text in spoken:
    ps += ["$s.SetOutputToWaveFile(" + ps_quote(WORK / (name + '.wav')) + ", $f)",
           "$s.Speak(" + ps_quote(text) + ")", "$s.SetOutputToNull()"]
ps += ['$s.Dispose()']
encoded = base64.b64encode(('\n'.join(ps)).encode('utf-16le')).decode('ascii')
subprocess.run(['powershell.exe', '-NoProfile', '-NonInteractive', '-EncodedCommand', encoded], check=True)

wav = OUT / 'test-5.1-glos-i-obraz.wav'
events = []
cursor = 0
pcm = WORK / 'samples.pcm'
with pcm.open('wb') as stream:
    def silence(seconds):
        global cursor
        n = round(seconds * RATE)
        stream.write(bytes(n * CHANNELS * 2))
        cursor += n

    def announce(name):
        global cursor
        with wave.open(str(WORK / (name + '.wav')), 'rb') as src:
            assert (src.getnchannels(), src.getsampwidth(), src.getframerate()) == (1, 2, RATE)
            a = array.array('h'); a.frombytes(src.readframes(src.getnframes()))
        frames = array.array('h')
        for sample in a:
            v = int(sample * .45)
            frames.extend((v, v, 0, 0, 0, 0))
        stream.write(frames.tobytes()); cursor += len(a)

    def tones(channel):
        global cursor
        n = round(2.4 * RATE)
        freq = 65 if channel == 3 else 700
        a = array.array('h', [0]) * (n * CHANNELS)
        for i in range(n):
            t = i / RATE
            pulse = int(t / .8)
            pos = t - pulse * .8
            if pulse < 3 and pos < .45:
                env = min(1., pos / .02, (.45-pos) / .02)
                a[i * CHANNELS + channel] = round(.15 * 32767 * env * math.sin(2 * math.pi * freq * pos))
        stream.write(a.tobytes()); cursor += n

    start = cursor; silence(2); announce('intro'); silence(.8)
    events.append({'state': 'intro', 'start': start / RATE, 'end': cursor / RATE})
    for channel, (name, title, _) in enumerate(TESTS):
        start = cursor; announce(name); silence(.8)
        events.append({'state': 'announce', 'channel': channel, 'name': name, 'title': title,
                       'start': start / RATE, 'end': cursor / RATE})
        start = cursor; tones(channel)
        events.append({'state': 'tones', 'channel': channel, 'name': name, 'title': title,
                       'start': start / RATE, 'end': cursor / RATE})
        start = cursor; silence(.8)
        events.append({'state': 'pause', 'channel': channel, 'name': name, 'title': title,
                       'start': start / RATE, 'end': cursor / RATE})
    start = cursor; silence(1)
    events.append({'state': 'end', 'start': start / RATE, 'end': cursor / RATE})

import struct
data_size = pcm.stat().st_size
with wav.open('wb') as out, pcm.open('rb') as src:
    out.write(struct.pack('<4sI4s', b'RIFF', 60 + data_size, b'WAVE'))
    out.write(struct.pack('<4sIHHIIHHH', b'fmt ', 40, 0xfffe, 6, RATE, RATE*12, 12, 16, 22))
    out.write(struct.pack('<HI', 16, 0x3f))
    out.write(bytes.fromhex('0100000000001000800000aa00389b71'))
    out.write(struct.pack('<4sI', b'data', data_size))
    while True:
        block = src.read(1048576)
        if not block: break
        out.write(block)

font_dir = Path('C:/Windows/Fonts')
font = ImageFont.truetype(str(font_dir / 'arial.ttf'), 32)
bold = ImageFont.truetype(str(font_dir / 'arialbd.ttf'), 54)
small = ImageFont.truetype(str(font_dir / 'arial.ttf'), 25)
coords = [(484, 270), (796, 270), (640, 215), (640, 350), (484, 550), (796, 550)]

def frame(event, index):
    img = Image.new('RGB', (1280, 720), '#101827'); d = ImageDraw.Draw(img)
    d.text((48, 34), 'TEST KANAŁÓW 5.1', fill='#dce8f6', font=bold)
    state = event['state']; selected = event.get('channel', -1)
    if state == 'intro': heading, sub = 'PRZYGOTUJ SIĘ', 'Zapowiedź z przodu, potem trzy sygnały z badanego kanału.'
    elif state == 'end': heading, sub = 'KONIEC TESTU', 'Zapisz log CarPlay i swoje obserwacje.'
    else:
        heading = event['title']
        sub = 'TERAZ: trzy sygnały z tego kanału' if state == 'tones' else ('Zapowiedź z przodu — zaraz sygnały' if state == 'announce' else 'Krótka przerwa')
    d.text((48, 103), heading, fill='#5fe0c3', font=bold)
    d.text((48, 168), sub, fill='#dce8f6', font=font)
    d.rounded_rectangle((400, 205, 880, 655), 110, fill='#1d3046', outline='#55728b', width=3)
    d.rounded_rectangle((455, 315, 825, 485), 45, fill='#18283c', outline='#496078', width=2)
    d.text((593, 292), 'PRZÓD', fill='#b9ccdc', font=small)
    d.text((610, 485), 'TYŁ', fill='#b9ccdc', font=small)
    for i, (x, y) in enumerate(coords):
        color = '#39dfba' if i == selected else '#60758a'
        if i == selected and state != 'tones': color = '#e9b65a'
        d.ellipse((x-42,y-42,x+42,y+42), fill=color)
        label = TESTS[i][0]
        box = d.textbbox((0,0), label, font=font)
        d.text((x-(box[2]-box[0])/2,y-21), label, font=font, fill='#0b1724')
    d.text((48, 673), 'Schemat kanałów; rzeczywiste położenie basu może być inne.', fill='#b9ccdc', font=small)
    p = WORK / ('frame-%02d.png' % index); img.save(p); return p

concat = []
for i, event in enumerate(events):
    image = frame(event, i)
    concat += ["file '" + image.as_posix().replace("'", "'\\''") + "'", 'duration %.6f' % (event['end']-event['start'])]
concat.append("file '" + image.as_posix().replace("'", "'\\''") + "'")
(WORK / 'frames.txt').write_text('\n'.join(concat) + '\n', encoding='utf8')
(OUT / 'harmonogram.json').write_text(json.dumps(events, indent=2, ensure_ascii=False), encoding='utf8')
ffmpeg = imageio_ffmpeg.get_ffmpeg_exe()
def run(*args): subprocess.run([ffmpeg, '-hide_banner', '-loglevel', 'error', '-y', *map(str,args)], check=True)
tags = ['-metadata', 'album=Test glosnikow 5.1', '-metadata', 'artist=NBT Audio Test',
        '-metadata', 'title=Zapowiedz i kanaly 5.1']
run('-i', wav, '-c:a', 'flac', *tags, OUT / 'test-5.1-glosowy.flac')
run('-i', wav, '-c:a', 'alac', *tags, OUT / 'test-5.1-glosowy.m4a')
run('-f', 'concat', '-safe', '0', '-i', WORK / 'frames.txt', '-i', wav, '-map', '0:v:0', '-map', '1:a:0',
    '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-r', '25', '-c:a', 'alac', '-shortest', '-movflags', '+faststart',
    *tags, OUT / 'test-5.1-glos-i-obraz.mp4')
print('Created', OUT, 'duration', cursor / RATE)
