#!/usr/bin/env bash
# Determinism check: the smoke route twice with the same seed; the dumps (state, events, draw
# hashes) must be identical. Output: work/runs/repeat/{a,b}/dump.txt
set -uo pipefail
cd "$(dirname "$0")/.."
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
mkdir -p work/runs/repeat
for r in a b; do tests/run-ref.sh tests/routes/smoke.route 4200 "work/runs/repeat/$r" --shot 7 "work/runs/repeat/$r/f7.png" > "work/runs/repeat/$r.log" 2>&1 || { tail -20 "work/runs/repeat/$r.log"; exit 1; }; done
if cmp -s work/runs/repeat/a/dump.txt work/runs/repeat/b/dump.txt; then
	echo "repeat: identical ($(wc -l < work/runs/repeat/a/dump.txt) lines)"
else
	echo "repeat: DIFFERENT"; diff work/runs/repeat/a/dump.txt work/runs/repeat/b/dump.txt | head -10 | cut -c1-300; exit 1
fi
