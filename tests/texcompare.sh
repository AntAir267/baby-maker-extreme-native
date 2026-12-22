#!/usr/bin/env bash
# Compares every texture and font sheet as the C loader decodes it (assetcheck) with the bytes FNA
# uploads in the reference build (--texhash). Same size, format, levels and hash = same texels.
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/texcompare
mkdir -p "$O"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/assetcheck > "$O/build.log" 2>&1 || { tail -30 "$O/build.log"; exit 1; }
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
build/assetcheck "$HOME/.local/share/babymaker-native/game" > "$O/c.txt"
tests/run-ref.sh tests/routes/smoke.route 2 "$O/ref" --texhash > "$O/ref.log" 2>&1
python3 -I - "$O/c.txt" "$O/ref.log" <<'PY'
import sys, re
fmt = {'color': ('Color', 'ColorBgraEXT'), 'dxt1': ('Dxt1',), 'dxt3': ('Dxt3',), 'dxt5': ('Dxt5',)}
c = {}
for line in open(sys.argv[1]):
    w = line.split()
    if w and w[0] in ('tex', 'font'):
        asset = w[1].split('Content/', 1)[1][:-4]
        if w[0] == 'tex':
            size, f, lv, h = w[2], w[3], w[4].split('=')[1], w[5].split('=')[1]
        else:
            d = dict(x.split('=', 1) for x in w[2:] if '=' in x)
            size, f, lv, h = d['tex'], w[-2], None, d['hash']
        c[asset] = (w[0], size, f, lv, h)
r = {}
for line in open(sys.argv[2]):
    if line.startswith('texhash '):
        w = line.split()
        r[w[2]] = (w[1], w[3], w[4], w[5].split('=')[1], w[6].split('=')[1])
same = diff = skipped = 0
for a in sorted(set(c) | set(r)):
    if a not in c or a not in r:
        print('only in', 'C' if a in c else 'reference', a); diff += 1; continue
    ck, cs, cf, cl, ch = c[a]; rk, rs, rf, rl, rh = r[a]
    if rh == 'skip':
        skipped += 1
        if not (cs == rs and rf in fmt.get(cf, ()) and (cl is None or cl == rl)): diff += 1; print('DIFF', a, c[a], r[a])
        continue
    ok = cs == rs and rf in fmt.get(cf, ()) and (cl is None or cl == rl) and (ck == 'font' or ch == rh)
    if ck == 'font': ok = ok and ch == rh   # font sheets: level 0 only on both sides
    if ok: same += 1
    else: diff += 1; print('DIFF', a, c[a], r[a])
print(f'{same} textures/fonts identical, {skipped} compressed (size/format/levels only), {diff} different')
sys.exit(1 if diff else 0)
PY
