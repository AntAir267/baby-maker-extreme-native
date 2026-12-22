#!/usr/bin/env bash
# The port's options screen (src/options.c) and settings file (src/settings.c):
#  - the pause route with six visits to the screen gives the game the same frames, draw calls and random numbers
#    as without them (tests/options-route.py makes the visits), and the settings changed there are saved;
#  - changing the avatar on the screen gives the same picture as starting with it;
#  - damaged settings files keep the defaults; a settings file that can't be written is no trouble.
# Software-rendered unless PIX_GPU=hw. Usage: tests/options.sh
set -uo pipefail
cd "$(dirname "$0")/.."
O=work/runs/options
rm -rf "$O"; mkdir -p "$O"
make -j"${JOBS:-4}" build/babymaker > "$O/build.log" 2>&1 || { grep -E "error" "$O/build.log"; exit 1; }
python3 -I tests/make-avatar.py "$O/files" || exit 1
[ "${PIX_GPU:-}" = hw ] || export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json
rc=0
bad() { echo "$*"; rc=1; }
run() { local n=$1; shift; timeout 300 build/babymaker --test --game game "$@" > "$O/$n.log" 2>&1 || echo "$n: failed to run" >> "$O/failed"; }

# The title is up from about frame 797 and the route leaves it at 800: stay there 60 frames longer.
awk '/^#/{next} {i=($1 ~ /plug/) ? 2 : 1; if ($i >= 800) $i += 60; print}' tests/routes/pause.route > "$O/base.route"
F=$(($(sed -n 's/^# frames: run //p' tests/routes/pause.route) + 60))
visits=(805:Down,A,Down,A,B 1030:Up,A,A,Back 1466:Down,Down,Down,A,Y 1850:A,Right,Left,Start 2730:B 2833:Up,Up,A,B)
added=$(python3 -I tests/options-route.py "$O/base.route" "$O/visits.route" "${visits[@]}")
grep -v -E '^(98|99|1[0-9]{3}|2[0-9]{3})' tests/routes/avatar.route > "$O/choose.route"
pick() { python3 -I tests/options-route.py "$O/choose.route" "$O/$1.route" "970:$2"; }   # the picture 30 frames after the visit
at=1000
nf=$(pick to-female Up,A,B); ns=$(pick to-standin Up,Up,A,B); no=$(pick to-own Up,Up,A,A,B)
printf 'own_avatar = 0\nfemale_avatar = 1\nvsync = 0' > "$O/set.ini"                       # no newline at the end
printf 'vsync = 2\nrumble = 00\nfemale_avatar = 1 1\nfullscreen = yes\nown_avatar\n= 1\n\n[x]\nnope = 1\n' > "$O/wrong.ini"
head -c 100000 /dev/urandom > "$O/noise.ini"
mkdir "$O/folder.ini"
choose() { local n=$1 r=$2 f=$3; shift 3; run "$n" --options --route "$r" --frames $((f + 2)) --shot "$f" "$O/$n.png" "$@"; }

run plain --route "$O/base.route" --frames "$F" --dump "$O/plain.txt" --drawlog "$O/plain.draws" &
run visits --options --settings "$O/visits.ini" --route "$O/visits.route" --frames $((F + added)) --dump "$O/visits.txt" --drawlog "$O/visits.draws" &
choose male "$O/choose.route" $at &
choose female "$O/choose.route" $at --avatar female &
choose own "$O/choose.route" $at --avatar-file "$O/files/good.glb" &
choose to-female "$O/to-female.route" $((at + nf)) --settings "$O/new/deep/female.ini" &
choose to-standin "$O/to-standin.route" $((at + ns)) --avatar-file "$O/files/good.glb" &
choose to-own "$O/to-own.route" $((at + no)) --avatar-file "$O/files/good.glb" &
wait
choose set "$O/choose.route" $at --settings "$O/set.ini" &
choose wrong "$O/choose.route" $at --settings "$O/wrong.ini" &
choose noise "$O/choose.route" $at --settings "$O/noise.ini" &
choose folder "$O/to-female.route" $((at + nf)) --settings "$O/folder.ini" &
choose bad-own "$O/to-own.route" $((at + no)) --avatar-file "$O/files/truncated.glb" &
wait
[ -f "$O/failed" ] && { cat "$O/failed"; rc=1; }

strip() { sed -E 's/^(F )?[0-9]+ ?//' "$1"; }   # the frame numbers
cmp <(strip "$O/plain.txt") <(strip "$O/visits.txt") || bad "the visits changed the game's state"
cmp <(strip "$O/plain.draws") <(strip "$O/visits.draws") || bad "the visits changed what the game draws"
n=$(grep -c '^[0-9]* screens=' "$O/plain.txt")
[ "$n" -ge 3000 ] || bad "only $n frames compared"
echo "six visits, $added updates: $n game frames the same"
want="fullscreen = 1 vsync = 0 rumble = 0 own_avatar = 1 female_avatar = 0"
got=$(grep -v '#' "$O/visits.ini" | tr '\n' ' ' | sed 's/ $//')
echo "saved: $got"
[ "$got" = "$want" ] || bad "expected: $want"
grep -q 'female_avatar = 1' "$O/new/deep/female.ini" || bad "the settings folder wasn't made"
same() { cmp -s "$O/$1.png" "$O/$2.png" || bad "$1 and $2 should look the same"; }
differ() { cmp -s "$O/$1.png" "$O/$2.png" && bad "$1 and $2 look the same"; }
differ male female; differ male own
same female to-female; same male to-standin; same own to-own
same female folder; same male wrong; same male noise; same male bad-own
same female set
grep -q "can't save the settings" "$O/folder.log" || bad "no word about the settings that couldn't be saved"
[ -d "$O/folder.ini" ] || bad "folder.ini was replaced"
ls "$O"/*.new >/dev/null 2>&1 && bad "a .new file was left behind"
[ $rc = 0 ] && echo "options: ok"
exit $rc
