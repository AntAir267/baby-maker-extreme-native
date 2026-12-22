#!/usr/bin/env python3
"""Rebuilds a test run's sound from its dump and compares it with what the program wrote (--wav).

  python3 -I tools/soundmix.py DUMP WAV EFFECTS_DIR SONGS_DIR

An independent check of src/sound.c's mixer and src/out.c's timing: the dump gives every play call
(frame, volume, pitch, master volume) and the music's state and volume per update; the effects come
from soundcheck's WAVs and the songs from the ffmpeg program. One update is 800 samples at 48 kHz.
Prints the signal's and the difference's level; exit 0 when the difference is 60 dB down or more.
"""
import glob, os, re, struct, subprocess, sys
import numpy as np

dump, wavfile, effects, songs = sys.argv[1:5]
N = 800


def flt(h):
    return struct.unpack('>f', bytes.fromhex(h))[0]


def read_float_wav(path):
    b = open(path, 'rb').read()
    ch, rate = struct.unpack('<HI', b[22:28])
    return np.frombuffer(b[44:], '<f4').reshape(-1, ch).astype(np.float64), rate


got, _ = read_float_wav(wavfile)
want = np.zeros_like(got)
plays, music, starts = [], [], []
for line in open(dump, encoding='utf-8'):   # "N screens=.. music=NAME,STATE,MS,VOLUME ..", then "N events: a | b"
    frame = int(line.split(' ', 1)[0])
    if ' events: ' in line[:20]:
        for e in line.split(' events: ', 1)[1].rstrip('\n').split(' | '):
            if m := re.fullmatch(r'sfx (.+) v=(\w{8}) p=(\w{8}) m=(\w{8})', e):
                plays.append((frame, m[1], flt(m[2]), flt(m[3]), flt(m[4])))
            elif e.startswith('song-play '):
                starts.append((frame, e[10:]))
    elif m := re.search(r'\bmusic=(.+?),(\d),(-?\d+),(\w{8})', line):
        assert frame == len(music)
        music.append((int(m[2]), flt(m[4])))

# Effects: Catmull-Rom interpolation in numpy.
cache = {}
for f, name, vol, pitch, master in plays:
    if name not in cache:
        cache[name] = read_float_wav(os.path.join(effects, name.replace('/', '_').replace(' ', '_') + '.wav'))
    x, rate = cache[name]
    step = rate * 2.0 ** pitch / 48000
    count = min(int(np.ceil(len(x) / step)), len(want) - f * N)
    if count <= 0:
        continue
    pos = np.arange(count) * step
    k = pos.astype(np.int64)
    ok = k < len(x)
    k, t = k[ok], (pos[ok] - k[ok])[:, None]
    pad = np.vstack([np.zeros((1, x.shape[1])), x, np.zeros((3, x.shape[1]))])
    p0, p1, p2, p3 = pad[k], pad[k + 1], pad[k + 2], pad[k + 3]
    y = p1 + 0.5 * t * (p2 - p0 + t * (2 * p0 - 5 * p1 + 4 * p2 - p3 + t * (3 * (p1 - p2) + p3 - p0)))
    want[f * N:f * N + len(y)] += y * vol * master   # one channel broadcasts to both

# Music: its volume moves in a straight line over each update; paused updates don't advance it.
order = starts + [(len(music), None)]
for (f, name), (end, _) in zip(order, order[1:]):
    path = glob.glob(os.path.join(songs, glob.escape(os.path.basename(name)) + '.wma'))[0]
    pcm = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-f', 'f32le', '-ar', '48000', '-ac', '2', '-'],
                         stdout=subprocess.PIPE, check=True).stdout
    s = np.frombuffer(pcm, '<f4').reshape(-1, 2).astype(np.float64)
    at, last = 0, music[f][1]
    for i in range(f, end):
        state, vol = music[i]
        if state == 1 and (i + 1) * N <= len(want):
            part = s[at:at + N]
            want[i * N:i * N + len(part)] += part * (last + (vol - last) * (np.arange(1, len(part) + 1) / N))[:, None]
            at += N
        if state == 1:
            last = vol

n = min(len(got), len(music) * N)
got, want = got[:n], want[:n]
rms = lambda a: 20 * np.log10(np.sqrt(np.mean(a * a)) + 1e-12)
diff = got - want
per = np.sqrt(np.mean(diff.reshape(-1, N * 2) ** 2, axis=1))
print(f'{len(plays)} effects, {len(starts)} songs, {n / 48000:.1f} s: signal {rms(want):.1f} dB, difference {rms(diff):.1f} dB, '
      f'peak {np.abs(got).max():.2f}, worst update {per.argmax()} ({20 * np.log10(per.max() + 1e-12):.1f} dB)')
sys.exit(0 if rms(diff) < rms(want) - 60 else 1)
