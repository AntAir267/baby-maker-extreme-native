#!/usr/bin/env bash
# The fixed physics scene through the game's own Farseer (reference) and the C port; identical output
# or the first difference (same PC for both: sin/cos come from its libm).
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/physcheck
mkdir -p "$O"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/physcheck > "$O/build.log" 2>&1 || { grep -E "error|warning" "$O/build.log" | head -30; exit 1; }
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
D=$(for d in work/dotnet ../*/work/dotnet; do [ -x "$d/dotnet" ] && { echo "$d"; break; }; done)
DOTNET_ROOT=$PWD/$D DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 work/ref-build/bin/babymaker-ref --physcheck "$O/ref.txt" > "$O/ref.log" 2>&1 || { tail -20 "$O/ref.log"; exit 1; }
build/physcheck "$O/c.txt" || exit 1
if cmp -s "$O/ref.txt" "$O/c.txt"; then echo "physcheck: identical ($(wc -l < "$O/c.txt") lines)"; exit 0; fi
python3 -I - "$O/ref.txt" "$O/c.txt" <<'PY'
import sys
a = open(sys.argv[1]).read().splitlines(); b = open(sys.argv[2]).read().splitlines()
for i, (x, y) in enumerate(zip(a, b)):
    if x != y:
        print('first difference at line', i + 1)
        wx, wy = x.split(), y.split()
        for k, (p, q) in enumerate(zip(wx, wy)):
            if p != q: print('  field', k, 'ref', p, 'c', q)
        print('  ref:', x[:200]); print('  c:  ', y[:200])
        break
else:
    print('lengths differ', len(a), len(b))
PY
exit 1
