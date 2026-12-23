#!/usr/bin/env bash
# The program as it runs on a Steam Deck (SteamOS itself; build it in a container first). Nothing shows on
# the Deck's screen or plays from its speakers. Usage: tests/deck.sh routes|window [GAME FOLDER]
#   routes  every route headless on its graphics chip, by script and by virtual controller: prints a sum of
#           each run's state and draw calls, to compare with another PC's (run this there too), and screenshots
#   window  the real window in a hidden 1280x800 gamescope: frame times of a whole route,
#           a screenshot of the screen, and what the game sends to a throwaway sound output
set -uo pipefail
cd "$(dirname "$0")/.."
G=${2:-$HOME/.local/share/babymaker-native/game}
O=$PWD/work/runs/deck-$1; rm -rf "$O"; mkdir -p "$O"
B=$PWD/build/babymaker
rc=0
case $1 in
routes)
	run() { local n=$1 r=$2 f=$3; shift 3
		timeout 300 "$B" --test --game "$G" --route "tests/routes/$r.route" --frames "$f" --dump "$O/$n.txt" --drawlog "$O/$n.draws" "$@" > "$O/$n.log" 2>&1 || echo "$n: FAILED: $(tail -1 "$O/$n.log")"; }
	run smoke smoke 4200 & run pause pause 3410 & run avatar avatar 4200 & wait
	run female avatar 4200 --avatar female & run err err 3500 & run pause-pads pause 3410 --pads & wait
	run smoke-pads smoke 4200 --pads & run avatar-pads avatar 4200 --pads & wait
	run shots smoke 4200 --shot 300 "$O/300.png" --shot 970 "$O/970.png" --shot 1500 "$O/1500.png" --shot 2300 "$O/2300.png" --shot 4100 "$O/4100.png"
	grep -ho 'headless on .*' "$O"/*.log | sort | uniq -c
	for n in smoke pause avatar female err pause-pads smoke-pads avatar-pads; do echo "$n $(cat "$O/$n.txt" "$O/$n.draws" | sha256sum | cut -c1-16) $(grep -c '^[0-9]* screens=' "$O/$n.txt")"; done ;;
window)
	export XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
	unset DISPLAY WAYLAND_DISPLAY SDL_AUDIO_DRIVER SDL_VIDEODRIVER SDL_VIDEO_DRIVER
	before=$(pactl get-default-sink)
	mod=$(pactl load-module module-null-sink sink_name=babymaker_test) || { echo "no sound server"; exit 1; }
	trap 'pactl unload-module $mod' EXIT
	[ "$(pactl get-default-sink)" = "$before" ] || echo "note: the default output changed while testing"
	hidden() { timeout "$1" gamescope --backend headless -W 1280 -H 800 -r 60 -- bash -c "$2" > "$O/$3.log" 2>&1; }
	# 1: a whole route, paced as in play
	hidden 110 "SDL_AUDIO_DRIVER=dummy '$B' --test --window --fullscreen --game '$G' --route tests/routes/smoke.route --frames 4200; echo game exit \$?" speed
	grep -E "game exit|the window is|frame" "$O/speed.log" | grep -v Gamescope
	# as fast as it goes, nothing shown: how much of each 16.67 ms it needs
	t=$(date +%s%N); "$B" --test --game "$G" --route tests/routes/smoke.route --frames 4200 > "$O/fast.log" 2>&1 || rc=1
	echo "headless, unpaced: $(( ($(date +%s%N) - t) / 4200000 )) us a frame, start-up included"
	# 2: started as a player starts it
	hidden 40 "PIPEWIRE_NODE=babymaker_test PULSE_SINK=babymaker_test '$B' --fullscreen --game '$G' --settings '$O/settings.ini' --save '$O/save.sav' & p=\$!
		sleep 9; pactl list short sink-inputs > '$O/streams.txt'; timeout 6 parecord -d babymaker_test.monitor --file-format=wav '$O/sound.wav'
		gamescopectl screenshot '$O/screen.png'; sleep 2; kill -TERM \$p; wait \$p; echo game exit \$?" play
	grep "game exit" "$O/play.log"; cat "$O/streams.txt"; ls -l "$O"
	pactl unload-module "$mod"; trap - EXIT
	[ "$(pactl get-default-sink)" = "$before" ] && echo "sound output as before" || { echo "the default output is not what it was ($before)"; rc=1; } ;;
*) echo "usage: tests/deck.sh routes|window [GAME FOLDER]"; exit 1 ;;
esac
exit $rc
