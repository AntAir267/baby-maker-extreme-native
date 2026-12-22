#!/usr/bin/env bash
# Builds the reference if needed (ref/make-ref.sh skips finished steps), then runs the smoke route
# with a few shots. Output: work/runs/smoke/{dump.txt,run.log,f*.png}.
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/smoke
mkdir -p "$O"
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
shots=()
for f in 790 970 1500 1950 2160 2300 2600 3200 4100; do shots+=(--shot "$f" "$O/f$f.png"); done
tests/run-ref.sh tests/routes/smoke.route 4200 "$O" "${shots[@]}" > "$O/run.log" 2>&1
rc=$?
tail -25 "$O/run.log"
wc -l "$O/dump.txt" 2>/dev/null
exit $rc
