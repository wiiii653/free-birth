#!/usr/bin/env bash
# Retake the documentation screenshots from the current Release build.
# Usage: packaging/screenshots.sh <Natterjack executable> <Glass Harbor .fbproj> <output directory>
# The project must be the converted Glass Harbor demo with Natterjack Samples beside it.
# Runs under a private Xvfb display, a private HOME and XDG directories, and a
# temporary PulseAudio-compatible null sink. Never touches the real audio device.
# Exit status: 0 when all 19 images were captured; 3 when the 14 non-MIDI images
# were captured and the five MIDI images were skipped because ALSA sequencer
# virtual receivers are unavailable; 1 on error.
set -euo pipefail
if [[ $# -ne 3 ]]; then
    echo "Usage: $0 <Natterjack executable> <Glass Harbor .fbproj> <output directory>" >&2
    exit 1
fi
script=$(realpath -- "${BASH_SOURCE[0]}")
script_dir=$(dirname -- "$script")
repo=$(cd -- "$script_dir/.." && pwd -P)
app=$(realpath -- "$1")
project=$2
if [[ -d "$project" ]]; then
    project="$project/01 Glass Harbor.fbproj"
fi
project=$(realpath -- "$project" 2>/dev/null) || { echo "Demo project not found: $2" >&2; exit 1; }
[[ -f "$project" ]] || { echo "Demo project not found: $project" >&2; exit 1; }
[[ -x "$app" ]] || { echo "Natterjack executable not found or not executable: $1" >&2; exit 1; }
out=$(realpath -m -- "$3")
for cmd in xvfb-run Xvfb xauth evilwm xdotool pactl import identify; do
    command -v "$cmd" >/dev/null || { echo "Missing required command: $cmd" >&2; exit 1; }
done
mkdir -p "$out"
if [[ ${FB_SCREENSHOTS_INSIDE:-0} != 1 ]]; then
    exec env FB_SCREENSHOTS_INSIDE=1 xvfb-run -a -s "-screen 0 1280x1024x24" \
        bash "$script" "$app" "$project" "$out"
fi

work=$(mktemp -d /tmp/natterjack-screenshots.XXXXXX)
mkdir -p "$work/shots"
sink=natterjack_shots_$$
if ! pactl info >/dev/null 2>&1; then
    echo "A PulseAudio-compatible server is required for the virtual output." >&2
    rm -rf "$work"
    exit 1
fi
module=$(pactl load-module module-null-sink sink_name="$sink" rate=48000 channels=2)
pid=
wm=
r1=
r2=
cleanup() {
    set +e
    for process in "${pid:-}" "${wm:-}" "${r1:-}" "${r2:-}"; do
        if [[ -n "$process" ]]; then kill "$process" 2>/dev/null; fi
    done
    pactl unload-module "$module" 2>/dev/null
    rm -rf "$work"
}
trap cleanup EXIT

caller_home=${HOME:-/nonexistent}
caller_cookie=${PULSE_COOKIE:-$caller_home/.config/pulse/cookie}
cat > "$work/alsa.conf" <<END
pcm.!default { type pulse device "$sink" hint { show on description "Test Output" } }
seq.default { type hw }
END

evilwm >"$work/wm.log" 2>&1 &
wm=$!
sleep .3
if ! kill -0 "$wm" 2>/dev/null; then
    echo "evilwm failed to start: $(cat "$work/wm.log")" >&2
    exit 1
fi

wait_for_window() {
    local name=$1 id
    for attempt in {1..100}; do
        if id=$(xdotool search --onlyvisible --name "^$name\$" 2>/dev/null | sed -n '1p') && [[ -n "$id" ]]; then
            echo "$id"
            return
        fi
        sleep .1
    done
    echo "Missing window: $name" >&2
    return 1
}

start_app() {
    local slot=$1 home="$work/$1-home"
    mkdir -p "$home/.config/pulse" "$home/.config" "$home/.data" "$home/.cache" "$home/.state"
    if [[ -f "$caller_cookie" ]]; then
        cp "$caller_cookie" "$home/.config/pulse/cookie"
    fi
    local env_args=(HOME="$home" XDG_CONFIG_HOME="$home/.config" XDG_DATA_HOME="$home/.data"
        XDG_CACHE_HOME="$home/.cache" XDG_STATE_HOME="$home/.state"
        ALSA_CONFIG_PATH="$work/alsa.conf" PULSE_SINK="$sink")
    if [[ -f "$home/.config/pulse/cookie" ]]; then
        env_args+=(PULSE_COOKIE="$home/.config/pulse/cookie")
    fi
    env "${env_args[@]}" "$app" >"$work/$slot-app.log" 2>&1 &
    pid=$!
    wait_for_window Natterjack >/dev/null
    sleep 1.2
    win=$(wait_for_window "Natterjack")
    # Some Xvfb starts leave the peer at its initial tiny geometry.
    if ! xdotool getwindowgeometry "$win" | grep -q 'Geometry: 1260x726'; then
        xdotool windowsize "$win" 1260 726
        sleep .3
        win=$(wait_for_window "Natterjack")
        if ! xdotool getwindowgeometry "$win" | grep -q 'Geometry: 1260x726'; then
            echo "Could not size the Natterjack window to 1260x726" >&2
            exit 1
        fi
    fi
    xdotool windowfocus "$win"
}

stop_app() {
    if [[ -n ${pid:-} ]]; then
        kill "$pid" 2>/dev/null || true
        for attempt in {1..50}; do
            kill -0 "$pid" 2>/dev/null || break
            sleep .1
        done
        kill -KILL "$pid" 2>/dev/null || true
        wait "$pid" 2>/dev/null || true
        pid=
    fi
}

choose_file() {
    local dialog
    dialog=$(wait_for_window "$1")
    sleep .4
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 263 435 click 1 key ctrl+a
    xdotool type --delay 8 "$2"
    xdotool key Return
    for attempt in 1 2 3 4; do
        sleep .5
        if ! xdotool search --onlyvisible --name "^$1\$" >/dev/null; then
            sleep .7
            xdotool windowfocus "$win"
            return
        fi
        xdotool mousemove --window "$dialog" 544 474 click 1
    done
    sleep .8
    if xdotool search --onlyvisible --name "^$1\$" >/dev/null; then
        echo "Dialog remained open: $1" >&2
        return 1
    fi
    xdotool windowfocus "$win"
}

click() { xdotool mousemove --window "$win" "$1" "$2" click 1; }
defocus() {
    xdotool mousemove --window "$win" 1250 12 click 1
    sleep .15
}
capture_win() {
    local name=$1
    xdotool mousemove 1279 1023
    sleep .5
    import -window "$win" "$work/shots/$name.png"
}
capture_dialog() {
    local id=$1 name=$2
    xdotool mousemove 1279 1023
    sleep .5
    import -window "$id" "$work/shots/$name.png"
}

# Base images, in a clean project state.
start_app base
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$project"
sleep .8
# Acid A step editor while playing.
defocus
xdotool windowfocus "$win" key 1
sleep .2
xdotool mousemove 1279 1023
sleep .3
xdotool windowfocus "$win" key space
sleep .75
capture_win natterjack
xdotool windowfocus "$win" key space
sleep .3
# Drum 09 step editor.
xdotool windowfocus "$win" key 4
sleep .4
capture_win kit
# Keys view on Acid A, then Drum 08 pads.
xdotool windowfocus "$win" key 1
sleep .15
xdotool windowfocus "$win" key r
sleep .4
capture_win keys
xdotool windowfocus "$win" key 3
sleep .4
capture_win pads
# Sampler with the trimmed Ember kick from the demo project.
xdotool windowfocus "$win" key Escape
sleep .3
xdotool windowfocus "$win" key b
sleep .6
click 110 300
sleep .4
defocus
capture_win sampler
# Sound while the demo is playing.
xdotool windowfocus "$win" key Escape
sleep .3
xdotool windowfocus "$win" key 1
sleep .2
xdotool windowfocus "$win" key space
sleep .45
xdotool windowfocus "$win" key v
sleep .4
capture_win sound
xdotool windowfocus "$win" key space
sleep .3
xdotool windowfocus "$win" key Escape
sleep .3
# Piano roll from a clean loaded project.
xdotool windowfocus "$win" key 1
sleep .15
xdotool windowfocus "$win" key p
sleep .5
capture_win roll
# Master effects and delay automation from Drum 08.
xdotool windowfocus "$win" key Escape
sleep .3
xdotool windowfocus "$win" key 3
sleep .2
xdotool windowfocus "$win" key f
sleep .5
capture_win effects
# Help while playing.
xdotool windowfocus "$win" key Escape
sleep .3
xdotool mousemove 1279 1023
sleep .3
xdotool windowfocus "$win" key space
sleep .6
xdotool windowfocus "$win" key F1
help=$(wait_for_window 'Natterjack help')
sleep .7
capture_dialog "$help" help
xdotool windowfocus "$help" key Escape
for attempt in {1..30}; do
    xdotool search --onlyvisible --name '^Natterjack help$' >/dev/null || break
    sleep .1
done
if xdotool search --onlyvisible --name '^Natterjack help$' >/dev/null; then
    echo "Help did not close with Escape" >&2
    exit 1
fi
sleep .3
xdotool windowfocus "$win" key space
sleep .2
# Live take with two queued banks and a held snare roll.
xdotool windowfocus "$win" key l
sleep .4
click 698 190
sleep .3
click 843 190
sleep .45
xdotool windowfocus "$win" key 1 c
xdotool windowfocus "$win" key 2 b
xdotool windowfocus "$win" key 1
xdotool mousemove --window "$win" 450 477 mousedown 1
sleep .2
xdotool mousemove 1279 1023
sleep .2
import -window "$win" "$work/shots/live.png"
xdotool mouseup 1
stop_app

# Compact layouts at the minimum window: side panel closed and open.
start_app compact
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$project"
sleep .8
xdotool windowsize "$win" 880 600
sleep .5
xdotool windowfocus "$win" key 1
sleep .3
defocus
capture_win compact
xdotool windowfocus "$win" key i
sleep .5
xdotool mousemove 1279 1023
sleep .4
capture_win compact-side
stop_app

# Mixer sends with a delay on Acid A and reverb on Drum 09, while playing.
start_app sends
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$project"
sleep .8
click 1006 371
sleep .3
drag() {
    xdotool mousemove --window "$win" "$1" "$2" mousedown 1
    sleep .15
    xdotool mousemove --window "$win" "$3" "$2"
    sleep .15
    xdotool mouseup 1
    sleep .2
}
drag 976 437 995
drag 1123 674 1136
defocus
xdotool windowfocus "$win" key space
sleep .75
capture_win sends
xdotool windowfocus "$win" key space
sleep .3
stop_app

# Chip view with the chip voice on, Crunch on Acid A and Drum 08, while playing.
start_app chip
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$project"
sleep .8
click 643 184 # Chip.
sleep .5
click 892 245 # Acid A Crunch mix.
sleep .3
xdotool key ctrl+a 6 5 Return
sleep .35
click 892 357 # Drum 08 Crunch mix.
sleep .3
xdotool key ctrl+a 4 0 Return
sleep .35
click 125 499 # Acid A chip voice on.
sleep .3
defocus
xdotool windowfocus "$win" key space
sleep .75
capture_win chip
xdotool windowfocus "$win" key space
sleep .3
stop_app

midi_available=0
if command -v aconnect >/dev/null 2>&1 && command -v cc >/dev/null 2>&1 \
        && [[ -r "$repo/tests/integration/midi-receiver.c" ]] \
        && [[ $(aconnect -o 2>/dev/null | grep -c '^client ') == 1 ]] \
        && aconnect -o 2>/dev/null | grep -q "^client 14: 'Midi Through'"; then
    if cc "$repo/tests/integration/midi-receiver.c" -lasound -o "$work/receiver" 2>"$work/cc.log"; then
        FB_LOOPBACK_TEST=1 "$work/receiver" "Natterjack capture" >"$work/primary.log" &
        r1=$!
        FB_LOOPBACK_TEST=1 "$work/receiver" "Natterjack drums" >"$work/secondary.log" &
        r2=$!
        sleep .6
        if grep -q '^destination ' "$work/primary.log" && grep -q '^destination ' "$work/secondary.log"; then
            midi_available=1
        else
            kill "$r1" "$r2" 2>/dev/null || true
            r1=
            r2=
        fi
    fi
fi

if [[ $midi_available == 1 ]]; then
    start_app midi
    xdotool windowfocus "$win" key ctrl+o
    choose_file 'Open project' "$project"
    sleep .8
    xdotool windowfocus "$win" key t
    sleep .8
    # Select the first virtual receiver as MIDI output 1.
    click 194 603
    sleep .5
    click 191 695
    sleep .8
    if ! grep -qx "connected $pid" "$work/primary.log"; then
        echo "Could not route MIDI output 1 to the first virtual receiver." >&2
        exit 1
    fi
    split=
    open_split() {
        click 831 522
        sleep .5
        split=$(wait_for_window 'Split MIDI outputs')
        sleep .5
    }
    split_click() {
        xdotool windowfocus "$split" mousemove --window "$split" "$1" "$2" click 1
        sleep .4
    }
    set_offset() {
        split_click 388 "$1"
        shift
        xdotool key ctrl+a "$@" Return
        sleep .4
    }
    open_split
    split_click 388 108
    xdotool mousemove --window "$split" 255 209 click 1
    sleep .6
    split_click 505 240
    split_click 490 286
    set_offset 363 1 0
    split_click 100 464
    sleep .6
    if ! grep -qx "connected $pid" "$work/secondary.log"; then
        echo "Could not route MIDI output 2 to the second virtual receiver." >&2
        exit 1
    fi
    xdotool windowfocus "$win"
    click 790 604
    sleep .5
    # Song view while playing and sending to both receivers.
    xdotool mousemove 1279 1023
    sleep .5
    xdotool windowfocus "$win" key space
    sleep 2.0
    import -window "$win" "$work/shots/song.png"
    xdotool windowfocus "$win" key space
    sleep .5
    # Split MIDI dialog with both outputs, clock and independent timing.
    open_split
    capture_dialog "$split" split
    set_offset 363 6 5
    split_click 100 464
    sleep .6
    # MIDI timing check with the two looped-back clock returns.
    click 662 522
    timing=$(wait_for_window 'MIDI timing check')
    sleep .6
    timing_click() {
        xdotool windowfocus "$timing" mousemove --window "$timing" "$1" "$2" sleep .1 click 1
        sleep .5
    }
    timing_click 350 108
    timing_click 240 173
    timing_click 350 150
    timing_click 240 247
    timing_click 101 435
    sleep 3.0
    capture_dialog "$timing" timing
    timing_click 509 435
    sleep .4
    # Reviewing an imported routing file before saving any presets.
    click 840 560
    sleep .6
    dialog=$(wait_for_window 'MIDI routing presets')
    sleep .5
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 84 335 click 1
    sleep .5
    choose_file 'Import routing' "$repo/examples/Stage.fbroutes"
    xdotool windowfocus "$dialog"
    sleep .6
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 451 30 click 1
    sleep .3
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 36 130 click 1
    sleep .4
    capture_dialog "$dialog" import
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 610 335 click 1
    sleep .5
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 612 335 click 1
    sleep .5
    # Save and rename a routing preset with custom channels, switches and offset.
    xdotool windowfocus "$win"
    click 501 629
    sleep .75
    click 475 601
    sleep .6
    click 655 629
    sleep .75
    click 627 251
    sleep .6
    click 553 600
    sleep .3
    click 324 630
    sleep .3
    xdotool key ctrl+a 1 0 0 Return
    sleep .5
    click 840 560
    sleep .6
    dialog=$(wait_for_window 'MIDI routing presets')
    sleep .5
    preset_name() {
        xdotool windowfocus "$dialog" mousemove --window "$dialog" 152 243 click 1 key ctrl+a
        xdotool type --delay 25 "$1"
        sleep .25
    }
    preset_name "Studio A"
    xdotool mousemove --window "$dialog" 406 244 click 1
    sleep .6
    preset_name "Stage B"
    xdotool mousemove --window "$dialog" 508 244 click 1
    sleep .6
    capture_dialog "$dialog" routing
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 612 335 click 1
    sleep .3
    stop_app
fi

# Verify sizes and copy the captured images into the requested output folder.
expected=(
    natterjack:1260x726 kit:1260x726 keys:1260x726 pads:1260x726 sampler:1260x726
    sound:1260x726 live:1260x726 roll:1260x726 effects:1260x726 sends:1260x726 chip:1260x726
    compact:880x600 compact-side:880x600 help:672x544
)
if [[ $midi_available == 1 ]]; then
    expected+=(song:1260x726 split:602x528 timing:602x502 routing:682x442 import:682x442)
fi
for item in "${expected[@]}"; do
    name=${item%%:*}
    size=${item##*:}
    file="$work/shots/$name.png"
    if [[ ! -s "$file" ]]; then
        echo "Missing screenshot: $name.png" >&2
        exit 1
    fi
    actual=$(identify -format '%wx%h' "$file")
    if [[ "$actual" != "$size" ]]; then
        echo "Unexpected size for $name.png: $actual (expected $size)" >&2
        exit 1
    fi
    install -m 0644 "$file" "$out/$name.png"
done
if [[ $midi_available == 1 ]]; then
    echo "Captured all 19 screenshots in $out"
else
    echo "Waiting on ALSA sequencer virtual MIDI receivers: skipped song.png, split.png, timing.png, routing.png and import.png." >&2
    echo "The MIDI screenshots need aconnect, a C compiler, ALSA headers and only the default Midi Through output at startup." >&2
    echo "Captured the 14 other screenshots in $out." >&2
    exit 3
fi
