#!/usr/bin/env python3
"""Save files for tests/save.sh: python3 -I tests/make-saves.py OUTDIR"""
import os, sys
from xml.sax.saxutils import escape

out = sys.argv[1]
os.makedirs(out, exist_ok=True)


def save(version=1, music=4, sfx=4, names=None, nums=None, shown='false', minute=8, played=1234567):
    names = names or ['Bob McGee'] * 20
    nums = nums or [(20 - i) * 100 for i in range(20)]
    strings = ''.join(f'    <string>{escape(n)}</string>\n' if n else '    <string />\n' for n in names)
    ints = ''.join(f'    <int>{n}</int>\n' for n in nums)
    return ('<?xml version="1.0" encoding="utf-8"?>\n<optionSet xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" '
            'xmlns:xsd="http://www.w3.org/2001/XMLSchema">\n'
            f'  <SaveVersion>{version}</SaveVersion>\n  <MusicVol>{music}</MusicVol>\n  <SFXVol>{sfx}</SFXVol>\n'
            f'  <highscoreNames>\n{strings}  </highscoreNames>\n  <highscoreNums>\n{ints}  </highscoreNums>\n'
            f'  <MessageDisplayed>{shown}</MessageDisplayed>\n  <MessageDisplayMinute>{minute}</MessageDisplayMinute>\n'
            f'  <TimePlayed>{played}</TimePlayed>\n</optionSet>')


def write(name, text):
    open(os.path.join(out, name + '.sav'), 'w', encoding='utf-8', newline='').write(text)


names = ['A & B', '<baby>', 'Quote "x"', "it's", 'Ren\u00e9', '', 'x' * 40, 'Player'] + ['Someone %d' % i for i in range(12)]
played = save(music=7, sfx=2, names=names, nums=[9999 - 501 * i for i in range(20)], shown='true', minute=3)
write('played', played)
write('xbox', played.replace('\n', '\r\n'))                      # as .NET writes it on the Xbox
s = save(music=10, sfx=0, played=2000000000)
time = '  <TimePlayed>2000000000</TimePlayed>\n'
write('reordered', s.replace(time, '').replace('  <SaveVersion>', '  <!-- moved -->\n' + time + '  <Unknown><a>1</a></Unknown>\n  <SaveVersion>')
      .replace('  <MessageDisplayMinute>8</MessageDisplayMinute>\n', '').replace('<SFXVol>0<', '<SFXVol> 0 <').replace('McGee', 'Mc&#71;ee'))
write('version2', save(version=2, music=9))
write('truncated', played[:700])
write('badnumber', save(music='loud'))
