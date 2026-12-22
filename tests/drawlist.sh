#!/usr/bin/env bash
# Debug: prints the flushed draw lists of the given frames on the smoke route.
# Usage: tests/drawlist.sh FRAME...
set -uo pipefail
cd "$(dirname "$0")/.."
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
args=(); last=0; for f in "$@"; do args+=(--drawlist "$f"); [ "$f" -gt "$last" ] && last=$f; done
tests/run-ref.sh tests/routes/smoke.route $((last + 2)) work/runs/drawlist "${args[@]}" 2>&1 | grep -A400 "^drawlist" | cut -c1-700
