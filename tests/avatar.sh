#!/usr/bin/env bash
# The avatar on screen (its pose and camera are checked by tests/lockstep.sh tests/routes/avatar.route):
# the stand-in, female and hidden all differ; a made-up avatar file (tests/make-avatar.py) is drawn; files
# that aren't 360 avatars are refused with the reason and give the stand-in's picture. Software-rendered
# unless PIX_GPU=hw. Usage: tests/avatar.sh
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/avatar
rm -rf "$O"; mkdir -p "$O"
make -j"${JOBS:-4}" build/babymaker > "$O/build.log" 2>&1 || { grep -E "error" "$O/build.log"; exit 1; }
python3 -I tests/make-avatar.py "$O/files" || exit 1
[ "${PIX_GPU:-}" = hw ] || export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
run() { local n=$1; shift; build/babymaker --test --game game --route tests/routes/avatar.route --frames 972 --shot 970 "$O/$n.png" "$@" > "$O/$n.log" 2>&1 || echo "$n: failed to run"; }
run male & run female --avatar female & run hidden --hide-avatar & run good --avatar-file "$O/files/good.glb" & wait
bad="bones70 rewired truncated text missing"
for b in $bad; do run "$b" --avatar-file "$O/files/$b.glb" & done; wait
rc=0
same() { cmp -s "$O/$1.png" "$O/$2.png"; }
for p in "male female" "male hidden" "male good" "good hidden"; do set -- $p; same "$1" "$2" && { echo "$1 and $2 look the same"; rc=1; }; done
for b in $bad; do
	why=$(grep -o "can't be used: .*" "$O/$b.log") || { echo "$b: not refused"; rc=1; }
	same male "$b" || { echo "$b: not the stand-in's picture"; rc=1; }
	echo "$b: $why"
done
[ $rc = 0 ] && echo "avatar: ok"
exit $rc
