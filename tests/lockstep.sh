#!/usr/bin/env bash
# Lockstep: the FNA reference and the C game on the same route, compared frame by frame (state
# fields, random-number calls, music, events, every draw call). Runs the reference unless REF_DIR
# names the output folder of a reference run on the same route and frame count made with --drawlog
# (dump.txt and draws.txt in it).
# REF_READY=1 skips building the reference (for several of these at once: build it first).
# A route's "# visits: SCREEN ..." line names the screens it must reach: the run fails if one never shows.
# Usage: [AVATAR=female] tests/lockstep.sh ROUTE FRAMES [NAME]
set -uo pipefail
cd "$(dirname "$0")/.."
route=$1 frames=$2 name=${3:-$(basename "$route" .route)}
O=work/runs/lockstep-$name
mkdir -p "$O"
make -j"${JOBS:-4}" build/babymaker-test > "$O/build.log" 2>&1 || { grep -E "error|warning" "$O/build.log" | head -30; exit 1; }
ref=${REF_DIR:-}
if [ -z "$ref" ]; then
	[ -n "${REF_READY:-}" ] || ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -30 work/make-ref.log; exit 1; }
	tests/run-ref.sh "$route" "$frames" "$O/ref" --avatar "${AVATAR:-male}" --drawlog "$O/ref/draws.txt" > "$O/ref.log" 2>&1 || { tail -20 "$O/ref.log"; exit 1; }
	ref=$O/ref
fi
build/babymaker-test --game game --route "$route" --frames "$frames" --avatar "${AVATAR:-male}" --dump "$O/c-dump.txt" --drawlog "$O/c-draws.txt" \
	> "$O/c.log" 2>&1 || { tail -20 "$O/c.log"; exit 1; }
python3 -I tools/lockdiff.py "$ref/dump.txt" "$O/c-dump.txt" --draws "$ref/draws.txt" "$O/c-draws.txt" | tee "$O/result.txt"
rc=$?
for s in $(sed -n 's/^# visits: //p' "$route"); do
	grep -q "screens=\[[^]]*$s" "$O/c-dump.txt" || { echo "$route never reached $s"; rc=1; }
done
exit $rc
