# Puts visits to the port's options screen into a route: everything after a visit moves back by its length, so
# the game itself, which stands still meanwhile, should notice nothing.
# Usage: options-route.py ROUTE OUT FRAME:BUTTON,BUTTON,... ...   (buttons pressed on the screen; the last closes it,
# and stays down a while after, when the game mustn't see it). Prints the frames added.
import sys
steps = []
for l in open(sys.argv[1]):
    w = l.split('#')[0].split()
    if w: steps.append((int(w[1]), w[0], None) if w[0] in ('plug', 'unplug') else (int(w[0]), None, ' '.join(w[1:])))
added, out = 0, []
visits = sorted((int(v.split(':')[0]), v.split(':')[1].split(',')) for v in sys.argv[3:])
def put(limit):
    while steps and steps[0][0] < limit:
        f, plug, b = steps.pop(0)
        out.append(f'{plug} {f + added}' if plug else f'{f + added} {b}')
for at, buttons in visits:
    put(at)
    f = at + added
    for b in ['Y'] + buttons:
        out += [f'{f} {b}', f'{f + 4} -']
        f += 8
    # The press that closes the screen is its last frame (f - 8); keep it held for 6 frames more.
    out[-1] = f'{f - 2} -'
    added += f - 8 - (at + added) + 1
put(10**9)
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
print(added)
