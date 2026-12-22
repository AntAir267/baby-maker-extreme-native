#!/usr/bin/env python3
"""Avatar files for tests/avatar.sh, made up here (no Microsoft assets): python3 -I tests/make-avatar.py OUTDIR
good.glb has the 71 joints src/antavatar/skeleton.c wires, a box on each main bone (a checked texture, so its
direction shows; red on the left side) and a half-clear visor. The others must be refused."""
import json, os, re, struct, sys, zlib

out = sys.argv[1]
os.makedirs(out, exist_ok=True)
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '../src/antavatar/skeleton.c')).read()
bones = [(n, int(p), tuple(float(v.rstrip('f')) for v in xyz.split(',')))
         for n, p, xyz in re.findall(r'\{"(\w+)", (-?\d+), ([^}]*)\}', src)]
assert len(bones) == 71
at = []
for n, p, o in bones:
    b = at[p] if p >= 0 else (0, 0, 0)
    at.append(tuple(b[i] + o[i] for i in range(3)))


def png(w, h, px):
    raw = b''.join(b'\0' + b''.join(bytes(px(x, y)) for x in range(w)) for y in range(h))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b'')


def make(name, joints=71, rewire=False):
    pos, nrm, uv, col, jnt, wgt = [], [], [], [], [], []

    def box(bone, lo, hi, c):
        for ax in range(3):
            for side in (0, 1):
                u, v = (ax + 1) % 3, (ax + 2) % 3
                for a, b in ((0, 0), (1, 0), (1, 1), (0, 0), (1, 1), (0, 1)):
                    q = [0, 0, 0]
                    q[ax] = (lo, hi)[side][ax]; q[u] = (lo, hi)[a][u]; q[v] = (lo, hi)[b][v]
                    n = [0, 0, 0]; n[ax] = side * 2 - 1
                    pos.append(q); nrm.append(n); uv.append((a, b)); col.append(c); jnt.append((bone, 0, 0, 0)); wgt.append((1, 0, 0, 0))

    limb = {1: 5, 5: 14, 2: 6, 3: 8, 6: 11, 8: 15, 20: 25, 22: 28, 25: 33, 28: 36}
    for b, c in limb.items():
        r = 0.12 if b in (1, 5) else 0.05
        lo = [min(at[b][i], at[c][i]) - (0 if abs(at[b][i] - at[c][i]) > 0.02 else r) for i in range(3)]
        hi = [max(at[b][i], at[c][i]) + (0 if abs(at[b][i] - at[c][i]) > 0.02 else r) for i in range(3)]
        box(b, lo, hi, (1, .3, .3, 1) if 'Left' in bones[b][0] else (.3, .5, 1, 1) if 'Right' in bones[b][0] else (1, 1, 1, 1))
    h = at[19]
    box(19, [h[0] - .1, h[1], h[2] - .1], [h[0] + .1, h[1] + .25, h[2] + .1], (1, .9, .6, 1))
    first = len(pos)
    box(19, [h[0] - .11, h[1] + .1, h[2] + .1], [h[0] + .11, h[1] + .18, h[2] + .13], (1, 1, 1, 1))

    blob, views, accs = b'', [], []

    def view(d):
        nonlocal blob
        blob += b'\0' * (-len(blob) % 4)
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(d)}); blob += d
        return len(views) - 1

    def acc(rows, kind, fmt, ct):
        accs.append({'bufferView': view(b''.join(struct.pack('<' + fmt, *r) for r in rows)), 'componentType': ct, 'count': len(rows), 'type': kind})
        return len(accs) - 1

    def prim(a, b, mat):
        return {'attributes': {'POSITION': acc(pos[a:b], 'VEC3', '3f', 5126), 'NORMAL': acc(nrm[a:b], 'VEC3', '3f', 5126),
                               'TEXCOORD_0': acc(uv[a:b], 'VEC2', '2f', 5126), 'COLOR_0': acc(col[a:b], 'VEC4', '4f', 5126),
                               'JOINTS_0': acc(jnt[a:b], 'VEC4', '4B', 5121), 'WEIGHTS_0': acc(wgt[a:b], 'VEC4', '4f', 5126)}, 'material': mat}

    prims = [prim(0, first, 0), prim(first, len(pos), 1)]
    ibm = acc([(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -x, -y, -z, 1) for x, y, z in at[:joints]], 'MAT4', '16f', 5126)
    nodes = [{'name': f'joint_{i:02d}', 'translation': o} for i, (n, p, o) in enumerate(bones[:joints])]
    for i, (n, p, o) in enumerate(bones[:joints]):
        if p >= 0:
            nodes[0 if rewire and i == 25 else p].setdefault('children', []).append(i)
    nodes.append({'mesh': 0, 'skin': 0})
    images = [{'bufferView': view(png(64, 64, lambda x, y: (255, 255, 255, 255) if (x // 16 + y // 16) % 2 else (150, 150, 150, 255))), 'mimeType': 'image/png'},
              {'bufferView': view(png(32, 8, lambda x, y: (0, 160, 90, 128) if 4 <= x < 28 else (0, 0, 0, 0))), 'mimeType': 'image/png'}]
    doc = {'asset': {'version': '2.0'}, 'nodes': nodes, 'skins': [{'joints': list(range(joints)), 'inverseBindMatrices': ibm}],
           'meshes': [{'primitives': prims}], 'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': i}}} for i in (0, 1)],
           'textures': [{'source': 0}, {'source': 1}], 'images': images, 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    j = json.dumps(doc).encode()
    j += b' ' * (-len(j) % 4); blob += b'\0' * (-len(blob) % 4)
    d = struct.pack('<4sII', b'glTF', 2, 28 + len(j) + len(blob)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(blob), 0x004E4942) + blob
    open(os.path.join(out, name + '.glb'), 'wb').write(d)
    return d


good = make('good')
make('bones70', joints=70)
make('rewired', rewire=True)
open(os.path.join(out, 'truncated.glb'), 'wb').write(good[:len(good) // 2])
open(os.path.join(out, 'text.glb'), 'w').write('not an avatar\n')
