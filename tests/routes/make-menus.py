# Writes tests/routes/pause.route and tests/routes/err.route (frames are game updates).
# pause.route: title, Baby mode, then the pause menu before labour: outfits (every piece toggled),
#   hints & tips, music and SFX volume round the clock, credits (left with B), other games, resume;
#   the pad unplugged and plugged back (pauses), resume; pause again and restart the level.
# err.route: the smoke route to the score screen, B (the "can't message" error box), A to close it,
#   then Y (restart).
def taps(lines, *steps):
    for f, b in steps:
        lines.append(f'{f} {b}')
        lines.append(f'{f + 2} -')

p = ['# Pause menu route (made by tests/routes/make-menus.py).']
steps = [(800, 'A'), (980, 'X'), (1400, 'Start')]   # "Get Ready" ends at 1372; Start does nothing before
f = 1420
def at(b, gap=10):
    global f
    steps.append((f, b)); f += gap
at('Down'); at('Down'); at('A')                      # Outfits
for b in ['Down', 'A', 'Down', 'A', 'Down', 'A', 'Down', 'A', 'Down', 'A', 'Down', 'A', 'Down', 'A', 'Down', 'A',
          'Down', 'Up', 'A']:
    at(b)                                            # Diaper .. Scuba, back to Tattoo (toggled off again)
at('B', 20)                                          # leave Outfits
at('Down'); at('A')                                  # Hints & Tips
for b in ['Down', 'Right', 'A', 'Left', 'Up', 'Down']:
    at(b)
at('B', 20)
at('Down')                                           # Music volume, 12 presses: wraps past 100%
for _ in range(12):
    at('A')
at('Down')                                           # SFX volume
for _ in range(12):
    at('A')
at('Down'); at('A', 300)                             # Credits, scrolling
at('B', 120)                                         # fade out and back to the menu
at('Down'); at('Down'); at('A')                      # Other Games
for b in ['Right', 'Right', 'Left', 'Up', 'Down']:
    at(b)
at('B', 20)
at('Start', 60)                                      # resume
taps(p, *steps)
p.append(f'unplug {f}')
p.append(f'plug {f + 40}')
f += 100
steps2 = [(f, 'Start'), (f + 60, 'Start'), (f + 80, 'Down'), (f + 90, 'A')]   # resume; pause; Restart Level
taps(p, *steps2)
p.append(f'# frames: run {f + 700}')
p.append('# visits: PauseScreen CreditScreen')
open('tests/routes/pause.route', 'w').write('\n'.join(p) + '\n')
print('pause.route: run', f + 700, 'frames')

smoke = [l for l in open('tests/routes/smoke.route').read().splitlines()
         if not l.startswith('#') and int(l.split()[0]) < 2800]
e = ['# Score screen error box route (made by tests/routes/make-menus.py).'] + smoke
taps(e, (2850, 'B'), (2950, 'A'), (3050, 'Y'))
e.append('# visits: ScoreScreen GenericErrScreen')
open('tests/routes/err.route', 'w').write('\n'.join(e) + '\n')
print('err.route: run 3500 frames')
