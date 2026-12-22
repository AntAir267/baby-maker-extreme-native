#!/usr/bin/env bash
# Debug: prints a texture's format, levels and texels as the reference build loaded it, twice.
# Usage: tests/texinfo.sh ASSET...   (e.g. images/whitesquare)
set -uo pipefail
cd "$(dirname "$0")/.."
ref/make-ref.sh > work/make-ref.log 2>&1 || { tail -n 30 work/make-ref.log; exit 1; }
args=(); for a in "$@"; do args+=(--texinfo "$a"); done
for r in 1 2; do echo "== run $r"; tests/run-ref.sh tests/routes/smoke.route 2 work/runs/texinfo "${args[@]}" 2>&1 | grep -A40 "^texinfo" | cut -c1-600; done
