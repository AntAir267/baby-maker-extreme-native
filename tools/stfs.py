# Read-only Xbox 360 STFS (LIVE/CON/PIRS) package reader: lists the files and, given OUTDIR,
# extracts them. Usage: python3 -I tools/stfs.py PACKAGE [OUTDIR]. Our own code (babymaker-native).
import sys, struct, os
f = open(sys.argv[1], 'rb').read(); out = sys.argv[2] if len(sys.argv) > 2 else None
hs = struct.unpack('>I', f[0x340:0x344])[0]
vd = f[0x379:0x379+0x24]
sex = (~vd[2]) & 1
ftcount = struct.unpack('<H', vd[3:5])[0]
ftblock = int.from_bytes(vd[5:8], 'little')
base = (hs + 0xFFF) & 0xFFFFF000
step0 = 0xAB if sex == 0 else 0xAC
def backing(b):
    r = (((b + 0xAA) // 0xAA) << sex) + b
    if b < 0xAA: return r
    if b < 0x70E4: return r + (((b + 0x70E4) // 0x70E4) << sex)
    return (1 << sex) + r + (((b + 0x70E4) // 0x70E4) << sex)
def addr(b): return (backing(b) << 12) + base
def l0hash(b):
    if b < 0xAA: n = 0
    else:
        n = (b // 0xAA) * step0 + (((b // 0x70E4) + 1) << sex)
        if b // 0x70E4: n += 1 << sex
    return (n << 12) + base + (b % 0xAA) * 0x18
def nxt(b):
    h = l0hash(b); return int.from_bytes(f[h+0x15:h+0x18], 'big')
def chain(start, n, consec):
    bl = [start]
    while len(bl) < n: bl.append(bl[-1] + 1 if consec else nxt(bl[-1]))
    return bl
ft = b''.join(f[addr(b):addr(b)+0x1000] for b in chain(ftblock, ftcount, False))
ents = []
for i in range(0, len(ft), 0x40):
    e = ft[i:i+0x40]
    if e[0] == 0: break
    fl = e[0x28]; name = e[:fl & 0x3F].decode('latin1')
    ents.append(dict(name=name, dir=bool(fl & 0x80), consec=bool(fl & 0x40),
        nblk=int.from_bytes(e[0x29:0x2C], 'little'), start=int.from_bytes(e[0x2F:0x32], 'little'),
        parent=struct.unpack('>h', e[0x32:0x34])[0], size=struct.unpack('>I', e[0x34:0x38])[0]))
def path(i):
    p = []; 
    while i != -1 and i != 0xFFFF: p.append(ents[i]['name']); i = ents[i]['parent']
    return '/'.join(reversed(p))
for i, e in enumerate(ents):
    p = path(i)
    if e['dir']: continue
    data = b''.join(f[addr(b):addr(b)+0x1000] for b in chain(e['start'], e['nblk'], e['consec']))[:e['size']]
    print(f"{e['size']:10d} {'C' if e['consec'] else 'f'} {data[:4]!r:12} {p}")
    if out:
        d = os.path.join(out, p); os.makedirs(os.path.dirname(d), exist_ok=True); open(d, 'wb').write(data)
