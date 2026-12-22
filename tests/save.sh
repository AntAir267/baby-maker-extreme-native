#!/usr/bin/env bash
# Save files: the original (reference) and the port start from the same SaveData.sav, play
# tests/routes/err.route to the score screen and restart, which saves. Every frame and draw call must
# match, and the file each leaves must be the same byte for byte. Cases: tests/make-saves.py, plus none.
# Usage: tests/save.sh [CASE...]     (needs ref/make-ref.sh to have run)
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/save
F=3500
mkdir -p "$O"
make -j"${JOBS:-${CMAKE_BUILD_PARALLEL_LEVEL:-4}}" build/babymaker-test > "$O/build.log" 2>&1 || { grep -E "error|warning" "$O/build.log" | head -30; exit 1; }
python3 -I tests/make-saves.py "$O/saves" || exit 1
[ $# -gt 0 ] || set -- none $(cd "$O/saves" && ls *.sav | sed 's/\.sav$//')
one() {
	local c=$1 d=$O/$1 r s=
	rm -rf "$d"; mkdir -p "$d/ref"
	[ "$c" = none ] || { s=$O/saves/$c.sav; cp "$s" "$d/SaveData.sav"; }
	REF_SAVE=$s tests/run-ref.sh tests/routes/err.route $F "$d/ref" --drawlog "$d/ref/draws.txt" > "$d/ref.log" 2>&1 || { echo "$c: the reference failed"; return 1; }
	build/babymaker-test --game game --route tests/routes/err.route --frames $F --dump "$d/dump.txt" --drawlog "$d/draws.txt" --save "$d/SaveData.sav" > "$d/c.log" 2>&1 \
		|| { echo "$c: the port failed"; return 1; }
	r=$(python3 -I tools/lockdiff.py "$d/ref/dump.txt" "$d/dump.txt" --draws "$d/ref/draws.txt" "$d/draws.txt") || { echo "$c: $r"; return 1; }
	cmp "$d/ref/save/BabyMakerStorage/SaveData.sav" "$d/SaveData.sav" || { echo "$c: the saved files differ"; return 1; }
	echo "$c: $(tail -1 <<< "$r"); saved file the same"
}
rc=0 pids=()
for c; do one "$c" & pids+=($!); done
for p in "${pids[@]}"; do wait "$p" || rc=1; done
exit $rc
