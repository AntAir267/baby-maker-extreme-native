# Writes tests/routes/smoke.route. Frames are game updates (16 ms of game clock each).
# Timings from the first reference run (2026-11-18): loading done at 765, choose screen 156 updates
# after the title claim, labour 392 updates after choosing, contractions 6.5 s = 407 updates, then a
# 2500 ms (157-update) push prequel.
lines = ['# Smoke route (made by tests/routes/make-smoke.py): title, Baby mode, labour, push, air.']
def tap(f, b, hold=2):
    lines.append(f'{f} {b}'); lines.append(f'{f+hold} -')
tap(800, 'A')                       # claim the title
tap(980, 'X')                       # Baby mode
f = 1380                            # contractions: alternate triggers
while f < 1775:
    tap(f, 'LT=1' if (f // 16) % 2 == 0 else 'RT=1', 3); f += 16
f = 1940                            # push: mash B
while f < 2140:
    tap(f, 'B'); f += 4
f = 2200                            # air: boost, then dive
while f < 4000:
    tap(f, 'X'); tap(f + 45, 'A'); f += 90
open('tests/routes/smoke.route', 'w').write('\n'.join(lines) + '\n')
