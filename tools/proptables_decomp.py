#!/usr/bin/env python3
"""Independent check for src/proptables.c: parses ILSpy's decompile of Scene.PropGenerator with
regexes and prints the same text format as tools/proptables.c (tests/proptables.sh diffs them).

  python3 -I tools/proptables_decomp.py DECOMP_DIR            -> tables (DECOMP_DIR/BabyMaker)
  python3 -I tools/proptables_decomp.py --check-notes NOTES.md SUMMARY.txt
      compares 'summary' lines with the table in work/notes/gameplay.md section 8

Reads only the local decompile; prints nothing of it except the comparison format, which goes to
build/ (never committed). Float literals: ILSpy prints float32 as the shortest round-trip decimal,
so float32(literal) gives back the IL bits; any statement shape it does not know is an error.
"""
import collections
import os
import re
import struct
import sys

FLT = r'(-?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?)f'
INT = r'(-?\d+)'


def f32(lit):
    b = struct.pack('<f', float(lit))
    return struct.unpack('<f', b)[0], struct.unpack('<I', b)[0]


def pf(lit_or_val):
    v, bits = lit_or_val
    return ' %s 0x%08x' % (fmt9g(v), bits)


def fmt9g(v):
    return '%.9g' % v


def read_enum(path, name):
    src = open(path, encoding='utf-8-sig').read()
    m = re.search(r'enum\s+' + name + r'\s*\{([^}]*)\}', src)
    if not m:
        sys.exit('enum %s not found in %s' % (name, path))
    out, nxt = {}, 0
    for item in [x.strip() for x in m.group(1).split(',') if x.strip()]:
        if '=' in item:
            k, v = [x.strip() for x in item.split('=')]
            nxt = int(v)
        else:
            k = item
        out[k] = nxt
        nxt += 1
    return out


class Sprite:
    def __init__(self, tex, rect, depth):
        self.tex, self.rect, self.depth = tex, rect, depth
        self.origin = None


def parse_expr(e, enums, nrand):
    """Returns (kind, value). nrand is a one-element list (GetRand counter)."""
    e = e.strip()
    if e == 'null':
        return ('null', None)
    if re.fullmatch(r'new List<.*>\(\)', e):
        return ('list', [])
    m = re.fullmatch(r'new Vector2\(' + FLT + r', ' + FLT + r'\)', e)
    if m:
        return ('vec', (f32(m.group(1)), f32(m.group(2))))
    m = re.fullmatch(r'SpriteManager\.GetSprite\("([^"\\]*)", new Rectangle\(' + INT + ', ' + INT + ', ' + INT + ', '
                     + INT + r'\), default, (.*)\)', e)
    if m:
        d = m.group(6)
        dm = re.fullmatch(FLT, d)
        if dm:
            depth = ('const', f32(dm.group(1)))
        else:
            dm = re.fullmatch(r'SceneRenderer\.GetRand\(' + FLT + ', ' + FLT + r'\)', d)
            if not dm:
                raise ValueError('depth: ' + d)
            depth = ('rand', nrand[0], f32(dm.group(1)), f32(dm.group(2)))
            nrand[0] += 1
        return ('sprite', Sprite(m.group(1), tuple(int(m.group(i)) for i in range(2, 6)), depth))
    m = re.fullmatch(INT, e)
    if m:
        return ('int', int(m.group(1)))
    m = re.fullmatch(r'(MassTypes|PhysicsJointType)\.(\w+)', e)
    if m:
        return ('int', enums[m.group(1)][m.group(2)])
    raise ValueError('expression: ' + e)


def parse_methods(path, enums):
    lines = [l for l in open(path, encoding='utf-8-sig') if '//IL_' not in l]
    methods, cur = [], None
    for ln, line in enumerate(lines, 1):
        s = line.strip()
        m = re.fullmatch(r'public static void (Create\w+)\(PhysicsOutfit outfit\)', s)
        if m:
            cur = {'name': m.group(1), 'vars': {}, 'nrand': [0], 'init': None}
            methods.append(cur)
            continue
        if cur is None or s in ('', '{', '}') or cur['init'] is not None and s == '}':
            continue
        if cur['init'] is not None:
            sys.exit('%s: statement after Initialize: %s' % (cur['name'], s))
        try:
            v = cur['vars']
            m = re.fullmatch(r'List<.*> (\w+) = new List<.*>\(\);', s)
            if m:
                v[m.group(1)] = []
                continue
            m = re.fullmatch(r'(\w+)((?:\.Last\(\))*)\.Add\((.*)\);', s)
            if m:
                target = v[m.group(1)]
                for _ in range(m.group(2).count('Last')):
                    if target[-1][0] != 'list':
                        raise ValueError('Last() of a ' + target[-1][0])
                    target = target[-1][1]
                target.append(parse_expr(m.group(3), enums, cur['nrand']))
                continue
            m = re.fullmatch(r'(\w+)\.Last\(\)\.Last\(\)\.Origin = new Vector2\(' + FLT + ', ' + FLT + r'\);', s)
            if m:
                kind, sp = v[m.group(1)][-1][1][-1]
                if kind != 'sprite':
                    raise ValueError('Origin on ' + kind)
                sp.origin = (f32(m.group(2)), f32(m.group(3)))
                continue
            m = re.fullmatch(r'outfit\.Initialize\((\w+), (\w+), (\w+), (\w+), (\w+), (\w+), (\w+)\);', s)
            if m:
                cur['init'] = [v[m.group(i)] for i in range(1, 8)]
                continue
            raise ValueError('statement')
        except (ValueError, KeyError, IndexError) as ex:
            sys.exit('%s:%d (%s): cannot parse %r: %s' % (path, ln, cur['name'], s, ex))
    for mt in methods:
        if mt['init'] is None:
            sys.exit('%s: no Initialize' % mt['name'])
    return methods


def items(lst, kind):
    out = []
    for k, val in lst:
        if k != kind:
            raise SystemExit('expected %s, got %s' % (kind, k))
        out.append(val)
    return out


def emit(methods, enums):
    mass_names = {v: k for k, v in enums['MassTypes'].items()}
    joint_names = {v: k for k, v in enums['PhysicsJointType'].items()}
    out = []
    for e in ('MassTypes', 'PhysicsJointType'):
        for k, v in sorted(enums[e].items(), key=lambda kv: kv[1]):
            out.append('enum %s %d %s' % (e, v, k))
    summaries = []
    for mt in methods:
        parts, passes, conn, jpos, jtype, mass, grp = mt['init']
        parts = [items(p, 'vec') for p in items(parts, 'list')]
        passes = items(passes, 'list')
        conn, jpos, jtype = items(conn, 'int'), items(jpos, 'vec'), items(jtype, 'int')
        mass, grp = items(mass, 'int'), items(grp, 'int')
        n = len(parts)
        for what, l in (('masses', mass), ('groups', grp)) + tuple(('pass', p) for p in passes):
            if len(l) != n:
                sys.exit('%s: %d %s for %d parts' % (mt['name'], len(l), what, n))
        if len(jpos) != len(jtype) or len(conn) != 2 * len(jpos):
            sys.exit('%s: joint list lengths differ' % mt['name'])
        out.append('method %s parts %d passes %d joints %d rand %d' % (mt['name'], n, len(passes), len(jpos), mt['nrand'][0]))
        for p, verts in enumerate(parts):
            out.append('part %d verts %d mass %d %s group %d' % (p, len(verts), mass[p], mass_names.get(mass[p], '?'), grp[p]))
            for i, (x, y) in enumerate(verts):
                out.append('  v %d%s%s' % (i, pf(x), pf(y)))
        rand_at = {}
        upper = glow = nul = other = 0
        for s, ps in enumerate(passes):
            for p, (k, sp) in enumerate(ps):
                if k == 'null':
                    out.append('sprite %d %d null' % (s, p))
                    nul += 1
                    continue
                if k != 'sprite':
                    sys.exit('%s: pass %d holds %s' % (mt['name'], s, k))
                if sp.tex == 'images/bodypartsUpper':
                    upper += 1
                elif sp.tex == 'images/bodypartsGlow':
                    glow += 1
                else:
                    other += 1
                zero = f32('0')
                line = 'sprite %d %d "%s" rect %d %d %d %d pos%s%s' % ((s, p, sp.tex) + sp.rect + (pf(zero), pf(zero)))
                if sp.depth[0] == 'rand':
                    line += ' depth rand %d%s%s' % (sp.depth[1], pf(sp.depth[2]), pf(sp.depth[3]))
                    rand_at[sp.depth[1]] = (s, p)
                else:
                    line += ' depth' + pf(sp.depth[1])
                line += (' origin%s%s' % (pf(sp.origin[0]), pf(sp.origin[1]))) if sp.origin else ' origin -'
                out.append(line)
        for r in range(mt['nrand'][0]):
            out.append('rand %d sprite %d %d' % ((r,) + rand_at[r]))
        for j in range(len(jpos)):
            out.append('joint %d conn %d %d type %d %s pos%s%s' % (j, conn[2 * j], conn[2 * j + 1], jtype[j],
                                                                   joint_names.get(jtype[j], '?'), pf(jpos[j][0]), pf(jpos[j][1])))
        summaries.append(summary(mt['name'], parts, (upper, glow, nul, other), mass, jtype, grp, mass_names, joint_names))
    return out + summaries


def short(name):
    return name.rsplit('_', 1)[0]


def summary(name, parts, sprites, mass, jtype, grp, mass_names, joint_names):
    upper, glow, nul, other = sprites
    sp = '%d/%d/%d' % (upper, glow, nul) + ('+%d other' % other if other else '')
    mc = collections.Counter(mass)
    ms = ', '.join('%s %d' % (short(mass_names.get(k, '?')), mc[k]) for k in dict.fromkeys(mass))
    jc = collections.Counter(jtype)
    js = ', '.join('%d %s' % (jc[k], short(joint_names.get(k, '?'))) for k in dict.fromkeys(jtype)) or '0'
    g = sorted(set(grp))
    runs, i = [], 0
    while i < len(g):
        j = i
        while j + 1 < len(g) and g[j + 1] == g[j] + 1:
            j += 1
        runs += ['%d-%d' % (g[i], g[j])] if j - i >= 2 else [str(x) for x in g[i:j + 1]]
        i = j + 1
    return 'summary %s | %d | %d | %s | %s | %s | %s' % (name, len(parts), sum(len(p) for p in parts), sp, ms, js, ','.join(runs))


def norm_counts(field, count_first):
    c = collections.Counter()
    field = field.strip()
    if field == '0':
        return c
    for it in field.split(','):
        w = it.split()
        if len(w) == 1:
            c[w[0]] += 1
        elif count_first:
            c[w[1]] += int(w[0])
        else:
            c[w[0]] += int(w[1])
    return c


def norm_groups(field):
    field = re.sub(r'\(.*?\)', '', field).strip()
    out = set()
    for it in field.split(','):
        if '-' in it:
            a, b = it.split('-')
            out.update(range(int(a), int(b) + 1))
        else:
            out.add(int(it))
    return out


def norm_row(cols):
    name = re.sub(r'\s*\(.*', '', cols[0]).strip()
    return (name, int(cols[1]), int(cols[2]), cols[3].strip(), norm_counts(cols[4], False),
            norm_counts(cols[5], True), norm_groups(cols[6]))


def check_notes(notes, summary_file):
    text = open(notes, encoding='utf-8').read()
    sec = text.split('## 8.', 1)[1].split('\n## ', 1)[0]
    want = {}
    for line in sec.splitlines():
        if line.startswith('| Create'):
            r = norm_row([c for c in line.strip().strip('|').split('|')])
            want[r[0]] = r
    got = {}
    for line in open(summary_file):
        if line.startswith('summary '):
            r = norm_row(line[len('summary '):].split('|'))
            got[r[0]] = r
    bad = 0
    for k in sorted(set(want) | set(got)):
        if want.get(k) != got.get(k):
            print('notes mismatch %s:\n  notes %s\n  ours  %s' % (k, want.get(k), got.get(k)))
            bad += 1
    print('notes table: %d rows, %d methods, %d mismatches' % (len(want), len(got), bad))
    return 1 if bad else 0


def main():
    if len(sys.argv) == 4 and sys.argv[1] == '--check-notes':
        sys.exit(check_notes(sys.argv[2], sys.argv[3]))
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    d = os.path.join(sys.argv[1], 'BabyMaker', 'Scene')
    enums = {e: read_enum(os.path.join(d, e + '.cs'), e) for e in ('MassTypes', 'PhysicsJointType')}
    methods = parse_methods(os.path.join(d, 'PropGenerator.cs'), enums)
    sys.stdout.write('\n'.join(emit(methods, enums)) + '\n')


if __name__ == '__main__':
    main()
