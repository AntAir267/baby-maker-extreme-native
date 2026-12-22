#!/usr/bin/env bash
# Prop tables: reads every Scene.PropGenerator.Create* method from the player's BabyMaker.exe through
# src/proptables.c (build/proptables) and diffs the result with an independent regex parse of the
# ILSpy decompile (tools/proptables_decomp.py); then checks the per-method summary lines against the
# table in work/notes/gameplay.md section 8. Outputs (game-derived: never commit) in
# work/runs/proptables. Small and fast: runs anywhere the game folder and the decompile are.
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/proptables
mkdir -p "$O"
make build/proptables > "$O/build.log" 2>&1 || { tail -30 "$O/build.log"; exit 1; }
EXE=${1:-game/584E07D1/BabyMaker.exe}
build/proptables "$EXE" > "$O/il.txt" || exit 1
python3 -I tools/proptables_decomp.py work/decomp > "$O/decomp.txt" || exit 1
echo "$(grep -c '^method ' "$O/il.txt") methods from the IL, $(grep -c '^method ' "$O/decomp.txt") from the decompile"
rc=0
if diff "$O/il.txt" "$O/decomp.txt" > "$O/diff.txt"; then
	echo "IL and decompile agree ($(wc -l < "$O/il.txt") lines)"
else
	echo "IL and decompile DIFFER ($(grep -c '^[<>]' "$O/diff.txt") lines; $O/diff.txt)"
	head -20 "$O/diff.txt"
	rc=1
fi
if [ -f work/notes/gameplay.md ]; then
	python3 -I tools/proptables_decomp.py --check-notes work/notes/gameplay.md "$O/il.txt" || rc=1
else
	echo "work/notes/gameplay.md missing: notes table not checked"
fi
exit $rc
