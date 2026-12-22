#!/usr/bin/env bash
# Controllers, with SDL's virtual ones: tools/padcheck.c checks src/input.c by itself (every button, stick and
# trigger values, several at once, plugged in late, unplugged, rumble); then whole routes are played on a
# controller plugged in late beside a silent one (babymaker --pads), and every frame and draw call must be the
# same as when the route is handed straight to the game. Usage: tests/pads.sh
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/pads
rm -rf "$O"; mkdir -p "$O"
make -j"${JOBS:-4}" build/babymaker build/padcheck > "$O/build.log" 2>&1 || { grep -E "error" "$O/build.log"; exit 1; }
[ "${PIX_GPU:-}" = hw ] || export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
rc=0
build/padcheck || rc=1
run() { timeout 300 build/babymaker --test --game game --route "tests/routes/$1.route" --frames "$2" --dump "$O/$1$3.txt" --drawlog "$O/$1$3.draws" ${4:-} > "$O/$1$3.log" 2>&1 || echo "$1$3: failed to run"; }
for r in "pause 3410" "avatar 4200" "smoke 4200"; do set -- $r; run "$1" "$2" "" & run "$1" "$2" -pads --pads & done; wait
for r in pause avatar smoke; do
	if cmp "$O/$r.txt" "$O/$r-pads.txt" && cmp "$O/$r.draws" "$O/$r-pads.draws"; then echo "$r: the same on a controller ($(grep -c '^[0-9]* screens=' "$O/$r.txt") frames)"; else rc=1; fi
done
[ $rc = 0 ] && echo "pads: ok"
exit $rc
