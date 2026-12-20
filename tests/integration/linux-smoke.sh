#!/usr/bin/env bash
# Run in a private X display. Fail before Play unless our stream reaches the test sink.
# Set FB_SMOKE_ARTIFACTS to a directory to keep logs and a screenshot on failure.
# FB_MIDI_TEST/FB_LOOPBACK_TEST are optional and need ALSA sequencer virtual ports.
# FB_SMOKE_TIMEOUT sets the overall limit in seconds (default 350). FB_SMOKE_TRACE=1
# writes a timestamped command trace to trace.log, kept with the failure artifacts.
set -euo pipefail
app=${1:?pass the path to the Natterjack executable}
for cmd in xvfb-run evilwm xdotool pactl parec python3; do command -v "$cmd" >/dev/null; done
if [[ ${2:-} != --inside-xvfb ]]; then
    # Time out inside the display so the EXIT trap below can still collect artifacts.
    exec xvfb-run -a timeout --kill-after=20 "${FB_SMOKE_TIMEOUT:-350}" bash "$0" "$app" --inside-xvfb
fi
trap 'exit 124' TERM
tmp=$(mktemp -d)
if [[ ${FB_SMOKE_TRACE:-0} == 1 ]]; then
    exec {trace}>"$tmp/trace.log"
    BASH_XTRACEFD=$trace
    PS4='+ ${SECONDS}s line ${LINENO}: '
    set -x
fi
sink=natterjack_test_$$
module=$(pactl load-module module-null-sink sink_name="$sink" rate=48000 channels=2)
cleanup() {
    local status=$?
    set +e
    if [[ $status -ne 0 && -n ${FB_SMOKE_ARTIFACTS:-} ]]; then
        mkdir -p "$FB_SMOKE_ARTIFACTS"
        snapshot "$FB_SMOKE_ARTIFACTS/failure"
        cp "$tmp"/hang* "$FB_SMOKE_ARTIFACTS/" 2>/dev/null
    fi
    for process in "${rec:-}" "${pid:-}" "${receiver:-}" "${other:-}" "${candidate:-}"; do
        if [[ -n "$process" ]]; then kill "$process" 2>/dev/null; fi
    done
    if [[ $status -ne 0 && -n ${FB_SMOKE_ARTIFACTS:-} ]]; then
        mkdir -p "$FB_SMOKE_ARTIFACTS"
        for log in "$tmp"/*.log; do
            if [[ -f "$log" ]]; then cp "$log" "$FB_SMOKE_ARTIFACTS/"; fi
        done
        cp "$tmp/alsa.conf" "$FB_SMOKE_ARTIFACTS/" 2>/dev/null
        printf 'linux-smoke exit status: %d\n' "$status" > "$FB_SMOKE_ARTIFACTS/failure.txt"
        if [[ -n ${win:-} ]] && command -v xdotool >/dev/null 2>&1; then
            xdotool getwindowgeometry --shell "$win" > "$FB_SMOKE_ARTIFACTS/window.txt" 2>&1
        fi
    fi
    pactl unload-module "$module" 2>/dev/null
    rm -rf "$tmp"
}
trap cleanup EXIT
cc "$(dirname "$0")/close-window.c" -lX11 -o "$tmp/close-window"
evilwm >"$tmp/wm.log" 2>&1 &
wm=$!
sleep 0.3
# Without a window manager Natterjack never sees a close request, so later steps
# would hang. evilwm needs X core fonts (xfonts-base) to start.
if ! kill -0 "$wm" 2>/dev/null; then
    echo "evilwm failed to start: $(cat "$tmp/wm.log")" >&2
    exit 1
fi
cat > "$tmp/alsa.conf" <<END
pcm.!default { type pulse device "$sink" hint { show on description "Test Output" } }
seq.default { type hw }
END
# A window may disappear while X_QueryTree is walking the display.
wait_for_window() {
    local id attempt
    for attempt in {1..100}; do
        if id=$(xdotool search --onlyvisible --name "^$1$" 2>/dev/null | sed -n '1p') && [[ -n "$id" ]]; then
            echo "$id"
            return
        fi
        sleep .1
    done
    echo "Missing test window: $1" >&2
    return 1
}
# Save a screenshot and the names of all visible windows, without disturbing them.
snapshot() {
    local prefix=$1
    xwininfo -root -tree 2>&1 | grep -v 'has no name' >"$prefix-windows.log"
    if command -v import >/dev/null 2>&1; then
        import -window root "$prefix.png" 2>/dev/null
    elif command -v xwd >/dev/null 2>&1; then
        xwd -root -silent -out "$prefix.xwd" 2>/dev/null
    fi
}
# Wait a bounded time for the app to exit after its window closes. Block in wait and
# let a watchdog enforce the limit: polling with forks while a job exits has corrupted
# bash 5.3's heap. On a hang, save every thread's stack (needs gdb and permission to
# attach), stop the app and fail clearly.
wait_app() {
    local limit=${FB_SMOKE_EXIT_TIMEOUT:-30} status=0 guard
    rm -f "$tmp/hung"
    (
        sleep "$limit"
        if kill -0 "$pid" 2>/dev/null; then
            : >"$tmp/hung"
            # Record what is on screen before stopping the app: a dialog that is
            # still open makes Natterjack ignore the close request.
            snapshot "$tmp/hang"
            if command -v gdb >/dev/null; then
                timeout 60 gdb -q -batch -p "$pid" -ex 'set pagination off' \
                    -ex 'thread apply all bt' >"$tmp/stacks.log" 2>&1
            fi
            kill -KILL "$pid" 2>/dev/null
        fi
    ) &
    guard=$!
    wait "$pid" || status=$?
    kill "$guard" 2>/dev/null || true
    wait "$guard" 2>/dev/null || true
    if [[ -e "$tmp/hung" ]]; then
        echo "Natterjack did not exit within $limit s after its window closed" >&2
        return 1
    fi
    return "$status"
}
# Stop a background recorder, forcing it if it ignores SIGTERM.
stop_rec() {
    local guard
    kill "$rec" 2>/dev/null || true
    ( sleep 5; kill -KILL "$rec" 2>/dev/null ) &
    guard=$!
    wait "$rec" || true
    kill "$guard" 2>/dev/null || true
    wait "$guard" 2>/dev/null || true
}
launch() {
HOME="$tmp" XDG_CONFIG_HOME="$tmp/.config" ALSA_CONFIG_PATH="$tmp/alsa.conf" PULSE_SINK="$sink" "$app" >"$tmp/app.log" 2>&1 &
pid=$!
# JUCE always replaces its initial X11 window once during startup, normally after about
# 0.1 seconds but seconds later on a busy machine. Poll quickly to catch the first window,
# then wait until its replacement keeps the 1260 x 726 workspace for 1.5 seconds. If only
# one window was ever seen, the first may have been missed: require six seconds instead.
local attempt settled=0 needed=40 first= found
for attempt in {1..400}; do
    first=$(xdotool search --onlyvisible --name '^Natterjack$' 2>/dev/null | sed -n '1p') || first=
    if [[ -n "$first" ]]; then break; fi
    sleep .03
done
if [[ -z "$first" ]]; then echo "Missing test window: Natterjack" >&2; return 1; fi
win=
for attempt in {1..200}; do
    sleep .15
    found=$(xdotool search --onlyvisible --name '^Natterjack$' 2>/dev/null | sed -n '1p') || found=
    if [[ -n "$found" && "$found" != "$first" ]]; then needed=10; fi
    if [[ -z "$found" ]]; then
        settled=0
    elif ! xdotool getwindowgeometry "$found" 2>/dev/null | grep -q 'Geometry: 1260x726'; then
        settled=0
        xdotool windowsize "$found" 1260 726 2>/dev/null || true
    elif [[ "$found" != "$win" ]]; then
        settled=1
    else
        settled=$((settled + 1))
    fi
    win=$found
    if (( settled >= needed )); then break; fi
done
if (( settled < needed )); then echo "The Natterjack window did not settle at 1260x726" >&2; return 1; fi
xdotool windowfocus "$win"
python3 - "$sink" "$pid" <<'PY'
import json, subprocess, sys
sink, pid = sys.argv[1:]
sinks = subprocess.check_output(['pactl', 'list', 'short', 'sinks'], text=True).splitlines()
index = next(int(row.split()[0]) for row in sinks if row.split()[1] == sink)
inputs = json.loads(subprocess.check_output(['pactl', '-f', 'json', 'list', 'sink-inputs']))
routes = [s['sink'] for s in inputs if s['properties'].get('application.process.id') == pid]
if routes != [index]:
    sys.exit('Could not verify an isolated audio route')
PY
}
# This pass uses the same isolated audio route and no pointer input.
keyboard_pass() {
    mkdir -p "$tmp/Documents"
    launch
    keyboard_file() {
        local dialog
        dialog=$(wait_for_window "$1")
        xdotool windowfocus "$dialog"
        sleep .4
        xdotool key ctrl+l ctrl+a
        xdotool type --delay 8 "$2"
        for attempt in 1 2 3 4; do
            xdotool key Return
            sleep .5
            if ! xdotool search --onlyvisible --name "^$1$" >/dev/null; then
                return
            fi
        done
        echo "Keyboard could not close $1" >&2
        return 1
    }
    xdotool key ctrl+n
    sleep .3
    xdotool key Tab 2 bracketright g a s F6
    # From Tempo, past the transport and the voice buttons to Cutoff.
    xdotool key --repeat 11 Tab
    xdotool key Up Up Return
    sleep .2
    xdotool key ctrl+a 6 1 0 Return
    sleep .25
    xdotool key BackSpace F6 F6 F6 shift+Tab shift+Tab shift+Tab Down
    sleep .25
    xdotool key 3 F6 F6 F6 F6 Down bracketright a
    for view in p v c r b l f; do
        xdotool key "$view"
        sleep .15
        xdotool key Escape
    done
    xdotool key t Tab Up Up Up Up Down
    sleep .2
    xdotool key shift+Tab Return
    sleep .2
    xdotool key Escape ctrl+alt+z ctrl+alt+shift+z
    # From the drum editor, F6 reaches this track's gain in the mixer.
    xdotool key bracketleft bracketright F6 F6 F6 F6 Left Left
    xdotool key F6
    xdotool key --repeat 5 Tab
    xdotool key Return
    local setup
    setup=$(wait_for_window 'Audio setup')
    xdotool windowfocus "$setup" key Tab Escape
    sleep .4
    xdotool windowfocus "$win"
    xdotool key ctrl+shift+m Return
    sleep .25
    xdotool key Escape Escape
    xdotool key ctrl+minus ctrl+minus ctrl+minus ctrl+minus i Escape ctrl+0
    xdotool key space
    sleep .35
    xdotool key space ctrl+s
    keyboard_file 'Save project' "Keyboard.fbproj"
    test -s "$tmp/Documents/Keyboard.fbproj"
    xdotool key ctrl+o
    keyboard_file 'Open project' "Keyboard.fbproj"
    xdotool key ctrl+e
    keyboard_file 'Export WAV' "Keyboard.wav"
    xdotool key F1
    local guide
    guide=$(wait_for_window 'Natterjack help')
    xdotool windowfocus "$guide" key Escape
    for attempt in {1..20}; do
        [[ -s "$tmp/Documents/Keyboard.wav" ]] && break
        sleep .25
    done
    python3 - "$tmp/Documents" <<'PYKEY'
import json, sys, wave
from pathlib import Path
root = Path(sys.argv[1])
project = json.loads((root / 'Keyboard.fbproj').read_bytes())
assert project['patterns'][1]['banks'][0]['lanes'][0][1][3:6] == [True, True, True]
assert project['patterns'][2]['banks'][0]['lanes'][1][1][3:5] == [True, True]
assert project['mixer']['tracks'][2]['gainDb'] == -2
assert project['song']['length'] == 2
with wave.open(str(root / 'Keyboard.wav')) as audio:
    assert audio.getnchannels() == 2 and audio.getnframes() > 0
print('Keyboard-only project creation, view navigation, save, reopen and WAV export passed')
PYKEY
    "$tmp/close-window" "$win"
    wait_app
    pid=
}
if [[ ${FB_SMOKE_KEYBOARD_ONLY:-0} == 1 ]]; then
    keyboard_pass
    exit
fi

# Settings saved under the earlier product name carry over on the first start.
mkdir -p "$tmp/.config/FreeBirth"
echo "/music/kick.wav" > "$tmp/.config/FreeBirth/Favorites.txt"
launch
cmp "$tmp/.config/FreeBirth/Favorites.txt" "$tmp/.config/Natterjack/Favorites.txt"
echo "Settings from the earlier name carried over"
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/audio.raw" &
rec=$!
click() { xdotool mousemove --window "$win" "$1" "$2" click 1; }
sleep 1
click 377 108
xdotool key ctrl+a 1 5 0 Return
click 510 92 # Reference tone
click 95 108  # Play
# Device start and the monitor stream may lag the UI, especially in Debug.
# Start the timed interval when audio arrives. Keep the span/frequency checks below.
python3 - "$tmp/audio.raw" <<'PYTHON'
from array import array
import sys,time
with open(sys.argv[1], 'rb') as f:
    for _ in range(250):
        data = f.read()
        if data and max(array('f',data[:len(data)//4*4]),default=0) > .02:
            break
        time.sleep(.02)
    else:
        sys.exit("No test tone reached the isolated monitor")
PYTHON
sleep 0.7
click 880 108 # Mute
sleep 0.45
click 880 108
sleep 0.6
click 202 108 # Stop
sleep 0.85
stop_rec
rec=
click 510 92 # Return to the arrangement
click 486 33 # Isolate Acid A for the clear and undo checks
click 629 33
click 772 33
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/acid.raw" &
rec=$!
sleep 0.4
click 95 108
sleep 0.55
click 262 185 # Square
click 189 475 # Enable step 02
click 189 502 # Accent
click 189 529 # Slide
click 265 610 # Change note
sleep 0.6
click 514 377 # Clear while playing
sleep 0.7
xdotool key ctrl+z
sleep 0.9
click 202 108
sleep 0.5
stop_rec
rec=
# Bring back all four tracks, edit B, then program both kits during playback.
click 486 33
click 629 33
click 772 33
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/mix.raw" &
rec=$!
sleep 0.4
click 95 108
click 414 33
click 139 475
xdotool key x
click 554 33
click 190 240
click 770 616
click 699 33
click 237 464
click 883 615
sleep 0.6
click 202 108
sleep 0.85 # Allow the same monitor drain time as the tone pass.
stop_rec
rec=
click 868 34
setup=$(wait_for_window "Audio setup")
sleep 0.4
xdotool windowfocus "$setup" key Escape
sleep 0.4
choose_file() {
    local dialog
    dialog=$(wait_for_window "$1")
    sleep 0.4
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 263 435 click 1 key ctrl+a
    xdotool type --delay 8 "$2"
    xdotool key Return
    # Navigating to a typed path can complete after the first confirmation.
    # Do not let subsequent playback clicks land on a still-modal file chooser.
    for attempt in 1 2 3 4; do
        sleep 0.5
        if ! xdotool search --onlyvisible --name "^$1$" >/dev/null; then
            sleep 0.7
            xdotool windowfocus "$win"
            return
        fi
        xdotool mousemove --window "$dialog" 544 474 click 1
    done
    sleep 0.8
    if xdotool search --onlyvisible --name "^$1$" >/dev/null; then
        echo "Dialog remained open: $1" >&2
        return 1
    fi
    xdotool windowfocus "$win"
}
# Copy Acid A into bank B, double the length, edit step 17 and pan left.
click 262 35
click 1003 309
click 1096 224
click 1087 310
click 1176 307
click 1063 262
click 138 475
click 1131 435
# Step locks, probability and ratchet on the second page.
click 188 441
click 108 668
click 310 668
click 450 668
click 635 668
click 879 666
click 327 187
click 63 525
click 119 568
click 282 506
xdotool key ctrl+z
click 786 414 # Redo
click 200 361 # Low EQ lane
click 119 565
click 879 666
click 1113 55
choose_file 'Save project' "$tmp/beat"
test -s "$tmp/beat.fbproj"
"$tmp/close-window" "$win"
wait_app
pid=
cp "$tmp/beat.fbproj" "$tmp/legacy.rbnext"
cp "$tmp/beat.fbproj" "$tmp/beat-before"
launch
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/legacy.rbnext"
xdotool windowfocus "$win" key ctrl+s
for i in {1..100}; do [[ -s "$tmp/legacy.fbproj" ]] && break; sleep 0.1; done
cmp "$tmp/beat-before" "$tmp/legacy.fbproj"
cmp "$tmp/beat-before" "$tmp/legacy.rbnext"
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/reopened.raw" &
rec=$!
sleep 0.4
click 95 108
sleep 0.8
click 202 108
sleep 0.3
stop_rec
rec=
click 1144 122
choose_file 'Export WAV' "$tmp/beat.wav"
for i in {1..100}; do
    if [[ -s "$tmp/beat.wav" ]]; then break; fi
    sleep 0.1
done
python3 - "$tmp" <<'PY'
import json, sys, wave
from pathlib import Path
from array import array
folder = Path(sys.argv[1])
p = json.loads((folder/'beat.fbproj').read_bytes())
assert (folder/'beat.fbproj').stat().st_mode & 0o077 == 0
assert (folder/'legacy.fbproj').stat().st_mode & 0o077 == 0
track = p['patterns'][0]
assert p['transport']['bpm'] == 150 and track['selected'] == 1
bank = track['banks'][1]
assert bank['length'] == 32 and not bank['lanes'][0][16][3]
assert p['mixer']['tracks'][0]['pan'] < 0
assert p['schemaVersion'] == 5 and p['transport']['swing'] > 50
chance, count, a, b = bank['lanes'][0][17][6:10]
assert 0 < chance < 100 and count == 4 and a > 0 and b > 0, (chance, count, a, b)
delay, low = p['automation'][4], p['automation'][1]
assert delay[0] > 0 and delay[1] > 0 and delay[4] > 0 and delay.count(-99) == 13, delay
assert -12 <= low[1] < 0 and low.count(-99) == 15, low
print('Step 18', chance, count, a, b, 'swing', p['transport']['swing'], 'delay', delay)
audio = array('f', (folder/'reopened.raw').read_bytes())
assert max(map(abs, audio)) > 0.003 and audio[::2] != audio[1::2]
with wave.open(str(folder/'beat.wav')) as w:
    assert (w.getframerate(), w.getnchannels(), w.getsampwidth()) == (48000, 2, 3)
    assert w.getnframes() == 307200
    data = w.readframes(w.getnframes())
    assert len(data) == 307200 * 6 and data[2::6] != data[5::6]
    print('Reopened stereo project and exported', w.getnframes(), 'frames')
PY
"$tmp/close-window" "$win"
wait_app
pid=
python3 - "$tmp/audio.raw" "$tmp/acid.raw" "$tmp/mix.raw" <<'PY'
from array import array
import sys
audio = array('f', open(sys.argv[1], 'rb').read())
assert sys.byteorder == 'little' and audio[::2] == audio[1::2]
samples = audio[::2]
peaks = [max(map(abs, samples[i:i+480])) for i in range(0, len(samples), 480)]
spans = []
for i, peak in enumerate(peaks):
    if peak > 0.001:
        if not spans or spans[-1][1] != i:
            spans.append([i, i])
        spans[-1][1] += 1
print('Tone spans (10 ms units)', spans, 'peak', max(peaks))
assert 0.030 < max(peaks) < 0.033
assert len(spans) == 2 and spans[1][0] - spans[0][1] > 25 and len(peaks) - spans[1][1] > 15
for start, end in spans:
    assert end - start >= 44
    section = samples[(start+4)*480:(start+44)*480]
    hz = sum(x < 0 <= y for x, y in zip(section, section[1:])) / 0.4
    print(hz, 'Hz')
    assert abs(hz - 440) <= 3

acid = array('f', open(sys.argv[2], 'rb').read())
assert acid[::2] == acid[1::2]
signal = acid[::2]
assert max(map(abs, signal[:9600])) < 0.00001
assert max(map(abs, signal[-9600:])) < 0.00001
assert 0.004 < max(map(abs, signal)) < 0.032
# Clearing the running pattern must silence a sustained run of blocks.
middle = signal[72000:-72000]
window = 480
longest = quiet = 0
for i in range(0, len(middle), window):
    quiet = quiet + 1 if max(map(abs, middle[i:i+window])) < 0.00001 else 0
    longest = max(quiet, longest)
assert longest >= 30, longest
print('Clear silence (10 ms units):', longest)
for segment in (signal[28800:43200], signal[-52800:-38400]):
    assert max(map(abs, segment)) > 0.003
    crossings = sum(x < 0 <= y for x, y in zip(segment, segment[1:]))
    print('Acid A positive crossings in 300 ms:', crossings)
    assert crossings > 0 and abs(crossings - 132) > 5

mix = array('f', open(sys.argv[3], 'rb').read())
assert mix[::2] == mix[1::2]
assert max(map(abs, mix[-9600:])) < 0.00001
assert 0.01 < max(map(abs, mix)) < 0.034
print('Four-track peak:', max(map(abs, mix)))
PY

# Use the private home above. Kill only this test process after two checkpoints.
launch
xdotool key t
sleep 0.4
click 172 190
click 288 282
xdotool keydown shift
click 143 320
click 192 357
xdotool keyup shift
copy="$tmp/.config/Natterjack/Recovery.fbproj"
for i in {1..100}; do [[ -s "$copy" ]] && break; sleep 0.1; done
test -s "$copy"
click 287 437
xdotool key ctrl+z ctrl+shift+z
for i in {1..100}; do [[ -s "$copy.bak" ]] && break; sleep 0.1; done
test -s "$copy.bak"
kill -KILL "$pid"
wait "$pid" 2>/dev/null || true
pid=
sleep 0.5
launch
xdotool key t
sleep 0.4
click 1100 55
choose_file 'Save project' "$tmp/song.fbproj"
test ! -f "$copy"
click 837 190
choose_file 'Export stems' "$tmp/song.stems"
for i in {1..250}; do [[ -d "$tmp/song.stems" ]] && break; sleep 0.1; done
python3 - "$tmp" <<'PY'
import json, sys, struct
from pathlib import Path
folder = Path(sys.argv[1])
song = json.loads((folder / 'song.fbproj').read_bytes())['song']
assert song['enabled'] and song['length'] == 4
assert song['scenes'][0]['clips'] == [0,4,0,0]
assert song['scenes'][1]['clips'] == [0,0,4,0]
assert song['scenes'][3] == {'clips':[1,0,0,0], 'bars':2,'steps':0,'carry':False}
stems = list((folder / 'song.stems').glob('*.wav'))
assert len(stems) == 4
assert sorted(stem.name for stem in stems) == [
    '01-Acid-A.wav', '02-Acid-B.wav', '03-Drum-08.wav', '04-Drum-09.wav']
for stem in stems:
    with stem.open('rb') as f:
        header = f.read(58)
    assert struct.unpack_from('<HHI', header, 20) == (3, 2, 48000)
    assert stem.stat().st_size == 58 + 480000 * 8
print('Forced shutdown, recovered song, four stereo stems at 480000 frames each')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Exercise the keyboard while the UI is scaled down, then read the live device report.
xdotool windowfocus "$win" key ctrl+minus
sleep 0.3
xdotool getwindowgeometry --shell "$win" | grep '^WIDTH=1134$' >/dev/null
xdotool key Tab F6 Return
sleep 0.2
xdotool key ctrl+a 1 4 5 F1
guide=$(wait_for_window "Natterjack help")
sleep 0.4
xdotool windowfocus "$guide" key Escape
sleep 0.35
xdotool windowfocus "$win"
sleep 0.3
xdotool key 3 F6 Down bracketright a
sleep 0.4
xdotool key ctrl+0
sleep 0.5
xdotool getwindowgeometry --shell "$win" | grep '^WIDTH=1260$' >/dev/null
xdotool key space
sleep 1
for i in 1 2; do
    xdotool windowfocus "$win" key F1
    guide=$(wait_for_window "Natterjack help")
    sleep 0.5
    xdotool windowfocus "$guide" mousemove --window "$guide" 560 466 click 1
    sleep 0.4
    python3 - <<'PY'
import os
import tkinter as tk
root = tk.Tk()
root.withdraw()
info = root.clipboard_get()
print(info)
assert 'Natterjack ' in info and 'frames' in info and 'Audio CPU' in info and 'xruns' in info
if expected := os.environ.get('FB_EXPECT_VERSION'):
    assert info.splitlines()[0] == f'Natterjack {expected}', info
root.destroy()
PY
    xdotool windowfocus "$guide" key Escape
    sleep 0.35
done
xdotool windowfocus "$win" key space
sleep .4
xdotool key ctrl+s
choose_file 'Save project' "$tmp/keyboard.fbproj"
python3 - "$tmp/keyboard.fbproj" <<'PY'
import json,sys
d=json.load(open(sys.argv[1]))
assert d['transport']['bpm']==145, d['transport']['bpm']
assert d['patterns'][2]['banks'][0]['lanes'][1][1][3:5] == [True,True]
print('Keyboard tempo, drum navigation, accent and scaled workspace passed')
PY
"$tmp/close-window" "$win"
wait_app
pid=

# Record two actual bank transitions. A cancelled edit must leave the nudge and pin intact.
launch
xdotool windowfocus "$win" key l
sleep .35
click 469 542
xdotool key bracketright
click 389 544
xdotool key ctrl+a minus 1 0 Return
sleep .3
click 781 543
sleep .2
xdotool key ctrl+z
sleep .3
click 839 185
sleep .35
xdotool key 2 b
sleep .2
xdotool mousemove --window "$win" 400 470 mousedown 1
sleep .35
xdotool mouseup 1
sleep 1.5
click 185 307
sleep 2.2
click 208 103
sleep .4
xdotool key t
sleep .4
xdotool key ctrl+s
choose_file 'Save project' "$tmp/live.fbproj"
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/live.fbproj"
xdotool key space
sleep .45
xdotool key space
sleep .3
xdotool windowfocus "$win" key ctrl+e
choose_file 'Export WAV' "$tmp/live.wav"
for i in {1..100}; do [[ -s "$tmp/live.wav" ]] && break; sleep .1; done
python3 - "$tmp" <<'PY'
import json,sys,wave
from pathlib import Path
folder=Path(sys.argv[1])
d=json.loads((folder/'live.fbproj').read_bytes())
song=d['song']
assert song['enabled'] and song['length']==3, song
scenes=song['scenes'][:3]
assert [s['clips'][1] for s in scenes]==[0,1,0]
assert [s['steps'] for s in scenes[:2]]==[16,16]
assert [s['carry'] for s in scenes]==[False,True,True]
row=d['patterns'][0]['banks'][0]['lanes'][0]
assert row[0][11] and row[1][10]==-10
with wave.open(str(folder/'live.wav')) as w:
    assert w.getnframes()==sum(s['steps'] for s in scenes)*6000
    print('Recorded, reopened and rendered three scenes,', w.getnframes(), 'frames')
PY
"$tmp/close-window" "$win"
wait_app
pid=

# Enter Sound from a kit, edit voice B and the shared mix, then reopen.
launch
xdotool windowfocus "$win" key 4 v
sleep .35
click 172 214
click 172 247
click 284 289
xdotool key ctrl+a 6 3 Return
sleep .25
click 748 289
xdotool key ctrl+a 3 period 7 Return
sleep .25
click 516 453
xdotool key ctrl+a 4 2 Return
sleep .25
click 864 618
xdotool key ctrl+a 7 9 Return
sleep .3
xdotool key ctrl+z
sleep .35
xdotool key ctrl+shift+z
sleep .35
click 75 213
xdotool key space
sleep .5
xdotool key space
sleep .35
xdotool key ctrl+s
choose_file 'Save project' "$tmp/sound.fbproj"
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/sound.fbproj"
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/reopened.fbproj"
python3 - "$tmp" <<'PY'
import json,sys
from pathlib import Path
folder=Path(sys.argv[1])
project=json.loads((folder/'sound.fbproj').read_bytes())
assert project==json.loads((folder/'reopened.fbproj').read_bytes())
sound=project['sound']
print('Reopened Sound settings', sound)
assert sound['voices'][0][0]==0 and sound['voices'][1][0]==63
assert sound['voices'][1][4]==37
assert sound['bus'][2]==42 and sound['bus'][11]==79
PY
"$tmp/close-window" "$win"
wait_app
pid=

# Stopped audition, replace a bassline and drum rows, undo and redo, exchange MIDI.
launch
xdotool windowfocus "$win" key r
sleep .3
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/keys.raw" &
rec=$!
sleep .4
xdotool keydown d
sleep .4
xdotool keyup d
sleep .6
stop_rec
rec=
click 484 194
click 384 192
click 254 192
sleep .18
xdotool keydown a
sleep .22
xdotool keyup a
sleep .17
xdotool keydown g
sleep .09
xdotool keyup g
sleep .2
click 847 505
sleep .2
click 254 192
sleep .2
xdotool key BackSpace
sleep .25
xdotool key ctrl+z
sleep .2
xdotool key ctrl+shift+z
sleep .2
xdotool key 3
sleep .3
click 254 192
sleep .25
click 99 364
click 223 420
sleep .25
click 254 192
sleep .2
xdotool key space
sleep .3
xdotool key ctrl+s
choose_file 'Save project' "$tmp/played.fbproj"
click 841 619
choose_file 'Export MIDI' "$tmp/take.mid"
xdotool windowfocus "$win" key 2
sleep .25
click 699 619
# A slow export dialog can consume the first click after a track switch.
if ! timeout 2 xdotool search --onlyvisible --sync --name '^Import MIDI$' >/dev/null; then
    click 699 619
fi
choose_file 'Import MIDI' "$tmp/take.mid"
sleep .4
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/midi.fbproj"
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys,array,json
p=Path(sys.argv[1])
a=array.array('f',(p/'keys.raw').read_bytes())
print('Audition peak',max(a),'tail',max(a[-12000:]))
assert max(a)>.0005 and max(a[-12000:]) < .000001
assert (p/'take.mid').read_bytes().startswith(b'MThd')
d=json.loads((p/'played.fbproj').read_bytes())
loaded=json.loads((p/'midi.fbproj').read_bytes())
def hits(doc,t,r):
 return [s[:6] for s in doc['patterns'][t]['banks'][0]['lanes'][r][:16] if s[3]]
notes=hits(d,0,0)
print('Keys', notes, 'Drums',hits(d,2,0),hits(d,2,1))
assert {36,43,59}.issubset({s[0] for s in notes}),notes
assert len(hits(d,2,0))==len(hits(d,2,1))==1
assert hits(d,2,0)[0][1]>hits(d,2,1)[0][1]
assert hits(d,1,0)!=hits(loaded,1,0)
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Load a WAV, trim it, restore the built-in voice, undo and exchange the kit.
python3 - "$tmp" <<'PY'
import sys,wave,math,struct
from pathlib import Path
with wave.open(str(Path(sys.argv[1])/'Test Hit.wav'),'wb') as w:
 w.setparams((2,2,32000,0,'NONE',''))
 w.writeframes(b''.join(struct.pack('<hh',int(22000*math.sin(0.06*i)),0) for i in range(12000)))
PY
xdotool windowfocus "$win" key b
sleep .75
click 340 187
sleep .2
xdotool key Down Return
sleep .65
click 337 607
choose_file 'Load sample' "$tmp/Test Hit.wav"
sleep .25
xdotool mousemove --window "$win" 890 389 mousedown 1 mousemove --window "$win" 733 387 mouseup 1
sleep .25
click 644 612
click 545 613
click 804 615
sleep .25
xdotool key ctrl+z
sleep .3
click 594 188
choose_file 'Save kit' "$tmp/Custom.fbkit"
click 820 613
sleep .25
click 490 189
choose_file 'Load kit' "$tmp/Custom.fbkit"
sleep .4
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/KitSong.fbproj"
python3 - "$tmp" <<'PY'
from pathlib import Path
import json,sys
path=Path(sys.argv[1])
kit=json.loads((path/'Custom.fbkit').read_bytes())
song=json.loads((path/'KitSong.fbproj').read_bytes())
assert song['schemaVersion']==6 and len(kit['assetReferences'])==13
assert song['assetReferences']==kit['assetReferences']
hit=kit['assetReferences'][0]
print('Sampler kit round trip',hit)
assert hit['name']=='Test Hit.wav' and 6800<hit['end']<7200 and hit['normalize']
assert kit['tones'][0][-1] and song['instruments']['kits'][0]==kit['tones']
assert (path/'Natterjack Samples'/(str(hit['id'])+'.wav')).is_file()
(path/'Test Hit.wav').unlink()
PY
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/KitSong.fbproj"
xdotool windowfocus "$win" key ctrl+e
choose_file 'Export WAV' "$tmp/Collected.wav"
for i in {1..100}; do [[ -s "$tmp/Collected.wav" ]] && break; sleep .1; done
test -s "$tmp/Collected.wav"
sleep .5 # Give the message thread a poll to observe render completion before close.
"$tmp/close-window" "$win"
wait_app
pid=

launch
# A three-step note, octave transpose, repeat, history and cross-bank paste.
xdotool windowfocus "$win" key ctrl+n
sleep .5
xdotool key p
sleep .35
click 1096 226
sleep .25
xdotool mousemove --window "$win" 126 380 mousedown 1 sleep .12 mousemove --window "$win" 240 380 sleep .18 mouseup 1
sleep .3
xdotool key shift+Up ctrl+d ctrl+z ctrl+shift+z ctrl+c
sleep .3
click 1147 227
xdotool key ctrl+v
sleep .25
xdotool key t
sleep .3
click 142 281
click 299 477
click 611 479
xdotool mousemove --window "$win" 895 480 click --repeat 2 1
sleep .2
xdotool key ctrl+a 2 3 Return
sleep .3
xdotool mousemove --window "$win" 192 242 mousedown 1 sleep .14 mousemove --window "$win" 287 242 sleep .2 mouseup 1
sleep .25
xdotool key ctrl+z ctrl+shift+z
sleep .3
xdotool keydown ctrl
click 290 282
xdotool keyup ctrl
sleep .35
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/Roll.fbproj"
python3 - "$tmp/Roll.fbproj" <<'END'
import json,sys
d=json.load(open(sys.argv[1]))
a=d['patterns'][0]
assert a['selected']==1
b,c=[bank['lanes'][0] for bank in a['banks'][1:3]]
assert b[:3]==b[3:6]==c[:3] and not c[3][3]
assert all(s[0]==48 and s[3] for s in b[:6])
assert [s[5] for s in b[:3]]==[True,True,False] and 50<=b[2][2]<=60
song=d['song']
assert song['length']==5
assert song['scenes'][3]=={'bars':2,'carry':True,'steps':23,'clips':[1,0,0,0]}
print('Roll draw, transpose, repeat, undo, paste and 23-step scene reorder passed')
END
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/Roll.fbproj"
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Build and edit a sustained chord, then record four live keys into another bank.
xdotool windowfocus "$win" key ctrl+n
sleep .5
xdotool key p
sleep .35
xdotool mousemove --window "$win" 125 380 mousedown 1 sleep .12 mousemove --window "$win" 240 380 sleep .2 mouseup 1
sleep .3
click 840 223
sleep .3
xdotool key ctrl+z ctrl+shift+z k Up
sleep .3
click 678 557
sleep .4
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/Chord.fbproj"
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/Chord.fbproj"
xdotool windowfocus "$win" key r
sleep .35
click 1096 226
click 480 192
click 260 191
sleep .6
xdotool windowfocus "$win" keydown a sleep .035 keydown d sleep .035 keydown g sleep .035 keydown j
sleep .48
xdotool keyup a keyup d keyup g keyup j
sleep .45
xdotool key p
sleep .25
xdotool key space
sleep .3
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/Take.fbproj"
python3 - "$tmp" <<'PY'
import json,sys
from pathlib import Path
folder=Path(sys.argv[1])
d=json.loads((folder/'Chord.fbproj').read_bytes())
take=json.loads((folder/'Take.fbproj').read_bytes())
assert d['schemaVersion']==7 and d['patterns'][0]['voicing']==1
a,b=take['patterns'][0]['banks'][:2]
assert a==d['patterns'][0]['banks'][0]
assert [lane[0][0] for lane in a['lanes'][:3]]==[36,40,43]
assert all([s[5] for s in lane[:3]]==[True,True,False] for lane in a['lanes'][:3])
notes=[[s[0] for s in lane if s[3]] for lane in b['lanes']]
assert [v[0] for v in notes if v]==[36,40,43,47], notes
print('Chord creation, independent edit, save, reopen and four-key take passed',notes)
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Change the pattern page, edit page 2 and put that pattern in a song scene.
xdotool windowfocus "$win" key period
sleep .35
click 1045 225 # A2 on pattern page 2.
sleep .3
click 139 475 # Enable step 01 in A2.
sleep .3
xdotool windowfocus "$win" key t
sleep .4
click 123 280 # First scene, Acid A: other page moves to A2.
sleep .35
xdotool windowfocus "$win" key l
sleep .45
click 525 416 # Drum 09 C2 pad on pattern page 2.
sleep .4
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/pages.fbproj"
python3 - "$tmp/pages.fbproj" <<'PY'
import json,sys
d=json.load(open(sys.argv[1]))
assert d['schemaVersion']==8, d['schemaVersion']
a=d['patterns'][0]
assert len(a['banks'])==16 and a['selected']==4
assert a['banks'][4] is not None and a['banks'][4]['lanes'][0][0][3]
assert d['song']['scenes'][0]['clips'][0]==4
assert d['patterns'][3]['selected']==6, d['patterns'][3]['selected']
print('Pattern page 2 edit, song scene, Live page 2 pad and schema 8 save passed')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Song range 17-32: edit scene 18 by mouse, including number, length and drag.
xdotool windowfocus "$win" key t
sleep .4
click 302 190 # Length combo: 4 scenes -> 20 scenes.
sleep .35
for i in {1..16}; do xdotool key Down; done
xdotool key Return
sleep .35
click 75 241 # Scene range control, then choose scenes 17-32.
sleep .35
xdotool key Down Return
sleep .4
click 192 241 # Scene 18 number in range 17-32.
sleep .2
click 600 478 # Carry on the selected scene.
sleep .2
click 192 280 # Scene 18 Acid A clip: A -> B.
sleep .25
click 192 438 # Scene 18 length cell: 1 bar -> 2 bars.
sleep .25
xdotool mousemove --window "$win" 192 241 mousedown 1
sleep .15
xdotool mousemove --window "$win" 241 241
sleep .25
xdotool mouseup 1
sleep .3
xdotool mousemove --window "$win" 241 241 mousedown 1
sleep .15
xdotool mousemove --window "$win" 192 241
sleep .25
xdotool mouseup 1
sleep .3
xdotool key Next
sleep .2
xdotool key Prior
sleep .25
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/songrange.fbproj"
python3 - "$tmp/songrange.fbproj" <<'PY'
import json, sys
d = json.load(open(sys.argv[1]))
assert d['schemaVersion'] == 8, d['schemaVersion']
song = d['song']
assert song['length'] == 20, song['length']
scenes = song['scenes']
assert len(scenes) == 20, len(scenes)
default = {'bars': 1, 'carry': False, 'steps': 0, 'clips': [0, 0, 0, 0]}
changed = {'bars': 2, 'carry': True, 'steps': 0, 'clips': [1, 0, 0, 0]}
for i, scene in enumerate(scenes):
    assert scene == (changed if i == 17 else default), (i, scene)
print('Scene range 17-32 mouse edits, drag, Page keys and scene 18 save passed')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Pick the new locks by mouse only, set them, revisit steps and save.
click 400 668
sleep .3
click 441 762 # First synth lock menu: Env lock.
sleep .3
click 450 668
sleep .2
click 572 668
sleep .3
click 613 784 # Second synth lock menu: Acc lock.
sleep .3
click 622 668
sleep .2
xdotool windowfocus "$win" key 3
sleep .4
click 400 668
sleep .3
click 441 740 # First drum lock menu: Level lock.
sleep .3
click 450 668
sleep .2
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/locks-first"
sleep .4
xdotool windowfocus "$win" key bracketright
sleep .25
xdotool windowfocus "$win" key bracketleft
sleep .25
click 465 668
sleep .2
xdotool windowfocus "$win" key 1
sleep .4
click 189 440 # Select synth step 02 by its page column.
sleep .25
click 139 440 # Return to step 01.
sleep .25
click 465 668
sleep .2
click 637 668
sleep .2
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/locks-final"
python3 - "$tmp/locks-first.fbproj" "$tmp/locks-final.fbproj" <<'PY'
import json, sys
from pathlib import Path
first = json.loads(Path(sys.argv[1]).read_bytes())
final = json.loads(Path(sys.argv[2]).read_bytes())
assert first['schemaVersion'] == 8 and final['schemaVersion'] == 8
def lengths(doc):
    synth, drum = [], []
    for t, track in enumerate(doc['patterns']):
        for bank in track['banks']:
            if bank is None: continue
            for lane in bank['lanes']:
                for idx, step in enumerate(lane):
                    if len(step) != 12:
                        (synth if t < 2 else drum).append((t, idx, len(step)))
                    assert len(step) in ((12, 15) if t < 2 else (12, 13)), (t, idx, len(step))
    return synth, drum
assert lengths(first) == ([(0, 0, 15)], [(2, 0, 13)]), lengths(first)
assert lengths(final) == ([(0, 0, 15)], [(2, 0, 13)]), lengths(final)
s1 = first['patterns'][0]['banks'][0]['lanes'][0][0]
s2 = final['patterns'][0]['banks'][0]['lanes'][0][0]
d1 = first['patterns'][2]['banks'][0]['lanes'][0][0]
d2 = final['patterns'][2]['banks'][0]['lanes'][0][0]
assert s1[8:10] == [-1, -1] and s1[12] == -1 and s1[13] > 0 and s1[14] > 0, s1
assert s2[8:10] == [-1, -1] and s2[12] == -1 and s2[13] > s1[13] and s2[14] > s1[14], (s1, s2)
assert d1[8:10] == [-1, -1] and d1[12] > 0, d1
assert d2[8:10] == [-1, -1] and d2[12] > d1[12], (d1, d2)
def diff(a, b, path=()):
    if type(a) != type(b): return [path]
    out = []
    if isinstance(a, dict):
        assert a.keys() == b.keys(), (path, a.keys() ^ b.keys())
        for k in a: out += diff(a[k], b[k], path + (k,))
    elif isinstance(a, list):
        assert len(a) == len(b), (path, len(a), len(b))
        for i, (x, y) in enumerate(zip(a, b)): out += diff(x, y, path + (i,))
    elif a != b: out.append(path)
    return out
expected = {('patterns',0,'banks',0,'lanes',0,0,13),
            ('patterns',0,'banks',0,'lanes',0,0,14),
            ('patterns',2,'banks',0,'lanes',0,0,12)}
assert set(diff(first, final)) == expected, diff(first, final)
print('Mouse lock choice, step revisit and exact saved lock fields passed')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Per-track sends by mouse only: open a schema 8 project, switch to Sends,
# drag both sends, switch back, change gain, save and undo in Song.
click 1054 57
choose_file 'Open project' "$tmp/locks-final.fbproj"
sleep .5
cp "$tmp/locks-final.fbproj" "$tmp/sends-before.fbproj"
click 1006 371 # Mixer -> Sends.
sleep .35
xdotool mousemove --window "$win" 972 437 mousedown 1
sleep .15
xdotool mousemove --window "$win" 1000 437
sleep .2
xdotool mouseup 1
sleep .3
xdotool mousemove --window "$win" 1119 674 mousedown 1
sleep .15
xdotool mousemove --window "$win" 1140 674
sleep .2
xdotool mouseup 1
sleep .3
click 1006 371 # Sends -> Mixer.
sleep .35
click 1000 437 # Acid A gain.
sleep .35
click 1116 57 # Save.
sleep .8
cp "$tmp/locks-final.fbproj" "$tmp/sends-after.fbproj"
python3 - "$tmp/sends-before.fbproj" "$tmp/sends-after.fbproj" <<'PY'
import copy, json, sys
from pathlib import Path
before = json.loads(Path(sys.argv[1]).read_bytes())
after = json.loads(Path(sys.argv[2]).read_bytes())
assert before['schemaVersion'] == 8 and after['schemaVersion'] == 8
normalized = copy.deepcopy(before)
assert 'delaySend' not in json.dumps(normalized) and 'reverbSend' not in json.dumps(normalized)
for track in normalized['mixer']['tracks']:
    track.setdefault('delaySend', 0)
    track.setdefault('reverbSend', 0)
for track in after['mixer']['tracks']:
    assert 'delaySend' in track and 'reverbSend' in track
def diff(a, b, path=()):
    if type(a) != type(b): return [path]
    out = []
    if isinstance(a, dict):
        assert a.keys() == b.keys(), (path, a.keys() ^ b.keys())
        for k in a: out += diff(a[k], b[k], path + (k,))
    elif isinstance(a, list):
        assert len(a) == len(b), (path, len(a), len(b))
        for i, (x, y) in enumerate(zip(a, b)): out += diff(x, y, path + (i,))
    elif a != b: out.append(path)
    return out
expected = {('mixer', 'tracks', 0, 'gainDb'),
            ('mixer', 'tracks', 0, 'delaySend'),
            ('mixer', 'tracks', 3, 'reverbSend')}
found = set(diff(normalized, after))
assert found == expected, found
assert after['mixer']['tracks'][0]['delaySend'] > 0
assert after['mixer']['tracks'][3]['reverbSend'] > 0
for t, track in enumerate(after['mixer']['tracks']):
    assert track['pan'] == normalized['mixer']['tracks'][t]['pan'], (t, track['pan'])
    if t != 0: assert track['delaySend'] == 0 and track['gainDb'] == normalized['mixer']['tracks'][t]['gainDb'], t
    if t != 3: assert track['reverbSend'] == 0, t
print('Mouse send view, dragged sends, gain change and exact saved fields passed')
PY
click 821 669 # Open Song.
sleep .5
for _ in {1..6}; do click 638 190; sleep .15; done # Song Undo restores the mixer and sends.
sleep .4
click 1116 57 # Save the undone project.
sleep .8
cmp "$tmp/sends-before.fbproj" "$tmp/locks-final.fbproj"
python3 - "$tmp/locks-final.fbproj" <<'PY'
import json, sys
from pathlib import Path
doc = json.loads(Path(sys.argv[1]).read_bytes())
for track in doc['mixer']['tracks']:
    assert track.get('delaySend', 0) == 0 and track.get('reverbSend', 0) == 0
print('Song undo returned the sends to zero')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Chip view: open from a drum track, change two mixes, return with Escape,
# reopen by shortcut and close with Back, then verify the saved Crunch fields.
xdotool windowfocus "$win" key 3
sleep .35
click 643 184 # Chip button.
sleep .5
click 892 245 # Acid A Crunch mix text box.
sleep .3
xdotool key ctrl+a 6 5 Return
sleep .35
click 892 357 # Drum 08 Crunch mix text box.
sleep .3
xdotool key ctrl+a 4 0 Return
sleep .35
click 125 499 # Acid A chip voice on.
sleep .25
click 520 499 # Acid A chip fade text box.
sleep .25
xdotool key ctrl+a 2 5 Return
sleep .25
click 823 499 # Acid A chip filter on.
sleep .25
click 125 551 # Acid B chip voice on.
sleep .3
xdotool windowfocus "$win" key Escape
sleep .45
xdotool windowfocus "$win" key c
sleep .45
click 890 182 # Chip Back control.
sleep .45
click 643 184 # Chip button again.
sleep .4
click 643 184 # Same button returns to steps.
sleep .45
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/chip.fbproj"
python3 - "$tmp/chip.fbproj" <<'PY'
import json, sys
from pathlib import Path
d = json.loads(Path(sys.argv[1]).read_bytes())
assert d['schemaVersion'] == 9, d['schemaVersion']
tracks = d['mixer']['tracks']
assert tracks[0].get('crunch') == [0, 2, 0, 0, 0, 1, 65], tracks[0]
assert tracks[2].get('crunch') == [0, 2, 0, 0, 0, 1, 40], tracks[2]
assert 'crunch' not in tracks[1] and 'crunch' not in tracks[3]
assert d['instruments'].get('chip') == [[1, 0, 0, 1, 25, 0, 1, 1], [1, 0, 0, 1, 0, 0, 1, 0]], d['instruments']
print('Chip view opened, Crunch mixes and chip voices changed, Escape/Back/toggle returned and schema 9 saved')
PY
click 994 57 # New resets the project and Crunch settings.
sleep .5
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/chip-new.fbproj"
python3 - "$tmp/chip-new.fbproj" <<'PY'
import json, sys
from pathlib import Path
d = json.loads(Path(sys.argv[1]).read_bytes())
assert d['schemaVersion'] == 5, d['schemaVersion']
for track in d['mixer']['tracks']:
    assert 'crunch' not in track, track
assert 'chip' not in d['instruments'], d['instruments']
print('New reset Crunch and chip voices back to defaults and schema 5')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Load the Pixel kit, try a chip voice preset, save, reopen and export.
xdotool windowfocus "$win" key b
sleep .75
click 340 187 # Factory kits: Ember, Prism, Pixel.
sleep .3
xdotool key Down Down Down Return
sleep .5
xdotool windowfocus "$win" key Escape
sleep .35
xdotool windowfocus "$win" key 1
sleep .25
click 1100 187 # Voice preset list.
sleep .35
for _ in {1..10}; do xdotool key Down; done
xdotool key Return
sleep .5
xdotool windowfocus "$win" key ctrl+shift+s
choose_file 'Save project' "$tmp/pixelchip.fbproj"
xdotool windowfocus "$win" key ctrl+o
choose_file 'Open project' "$tmp/pixelchip.fbproj"
xdotool windowfocus "$win" key ctrl+e
choose_file 'Export WAV' "$tmp/pixelchip.wav"
for i in {1..100}; do [[ -s "$tmp/pixelchip.wav" ]] && break; sleep .1; done
python3 - "$tmp" <<'PY'
import json, sys
from pathlib import Path
folder = Path(sys.argv[1])
doc = json.loads((folder / 'pixelchip.fbproj').read_bytes())
refs = doc['assetReferences']
assert len(refs) == 13, len(refs)
assert all(ref['name'].startswith('Pixel ') for ref in refs), [ref['name'] for ref in refs]
assert doc['schemaVersion'] == 9, doc['schemaVersion']
assert doc['instruments']['chip'][0] == [1, 2, 0, 0, 25, 1, 1, 0], doc['instruments']
wav = (folder / 'pixelchip.wav').read_bytes()
assert wav.startswith(b'RIFF') and any(wav[44:]), len(wav)
samples = folder / 'Natterjack Samples'
assert all((samples / f"{ref['id']}.wav").is_file() for ref in refs), sorted(samples.glob('*.wav'))
print('Pixel kit, Thin pulse chip preset, save, reopen and export passed')
PY
"$tmp/close-window" "$win"
wait_app
pid=

launch
# Shrink to the minimum window, use the side panel by mouse and key, change a
# mixer value, save, visit tracks and views, play and return to standard size.
xdotool windowsize "$win" 880 600
sleep .5
xdotool windowfocus "$win"
xdotool getwindowgeometry --shell "$win" | grep '^WIDTH=880$' >/dev/null
xdotool getwindowgeometry --shell "$win" | grep '^HEIGHT=600$' >/dev/null
click 31 30 # Panels button in the header opens the side panel.
sleep .45
xdotool windowfocus "$win" key Escape # Esc closes the panel without closing anything else.
sleep .45
xdotool windowfocus "$win" key i
sleep .45
click 656 394 # Acid A gain slider inside the open side panel.
sleep .45
xdotool windowfocus "$win" key i
sleep .45
xdotool windowfocus "$win" key ctrl+s
choose_file 'Save project' "$tmp/minimum.fbproj"
python3 - "$tmp/minimum.fbproj" <<'PY'
import json,sys
d=json.loads(open(sys.argv[1],'rb').read())
gain=d['mixer']['tracks'][0]['gainDb']
assert gain != 0, gain
print('Minimum window side panel and mixer gain saved', gain)
PY
xdotool windowfocus "$win" key 2 p
sleep .25
xdotool key Escape
xdotool key 3 b
sleep .35
xdotool key Escape
xdotool key 4 t
sleep .3
xdotool key Escape
xdotool key 1 c
sleep .3
xdotool key Escape
sleep .25
xdotool key space
sleep .6
xdotool key space
sleep .35
xdotool windowfocus "$win" key ctrl+0
sleep .6
xdotool getwindowgeometry --shell "$win" | grep '^WIDTH=1260$' >/dev/null
xdotool getwindowgeometry --shell "$win" | grep '^HEIGHT=726$' >/dev/null
"$tmp/close-window" "$win"
wait_app
pid=

keyboard_pass

# Optional, requires ALSA sequencer with only MIDI Through and this test sink.
if [[ ${FB_MIDI_TEST:-0} == 1 ]]; then
    command -v aconnect >/dev/null
    [[ $(aconnect -o | grep -c '^client ') == 1 ]]
    aconnect -o | grep -q "^client 14: 'Midi Through'"
    launch
    xdotool windowfocus "$win" key t
    sleep 1.2
    # On the 1280x1024 Xvfb display both channel menus open upwards.
    # Click the entries directly so delayed key repeats cannot change the route.
    click 501 629
    sleep .75
    click 475 601 # Acid A to 16
    sleep .6
    click 655 629
    sleep .75
    click 627 251 # Drum 08 to 2, moving Acid B to 10
    sleep .6
    click 553 600 # Exclude Acid B
    click 324 630
    sleep .25
    xdotool key ctrl+a 1 0 0 Return
    sleep .35
    click 790 604 # Save with Clock enabled. It must stay out of the library.
    click 840 560
    dialog=$(wait_for_window 'MIDI routing presets')
    sleep .6
    preset_name() {
        xdotool windowfocus "$dialog" mousemove --window "$dialog" 152 243 click 1 key ctrl+a
        xdotool type --delay 25 "$1"
        sleep .25
    }
    preset_name "Studio A"
    xdotool mousemove --window "$dialog" 406 244 click 1
    sleep .55
    preset_name "Stage B"
    xdotool mousemove --window "$dialog" 508 244 click 1
    sleep .55
    python3 - "$tmp/.config/Natterjack" <<'PY'
import json,sys
from pathlib import Path
folder=Path(sys.argv[1])
for filename,name in [('MidiRoutes.json','Stage B'),('MidiRoutes.json.bak','Studio A')]:
    p=folder/filename
    assert (p.stat().st_mode & 0o077)==0
    assert json.loads(p.read_bytes())=={'version':1,'presets':[
        {'name':name,'channels':[16,10,2,11],'tracks':13,'offsetMs':100}]}
print('Saved and renamed MIDI preset with private backup and no clock or port')
PY
    route_file() {
        xdotool windowfocus "$dialog" mousemove --window "$dialog" "$1" 335 click 1
        choose_file "$2 routing" "$tmp/$3.fbroutes"
        xdotool windowfocus "$dialog"
        sleep .4
    }
    route_file 235 Export Stage
    library="$tmp/.config/Natterjack/MidiRoutes.json"
    cmp "$library" "$tmp/Stage.fbroutes"
    # Fill an incoming file to capacity, with the exported setup in row one.
    python3 - "$tmp" <<'PY'
import json,sys
from pathlib import Path
folder=Path(sys.argv[1])
doc=json.loads((folder/'Stage.fbroutes').read_bytes())
doc['presets'].extend(dict(doc['presets'][0],name=f"Tour {i}",tracks=i%16,offsetMs=i)
                      for i in range(2,33))
(folder/'Tour.fbroutes').write_text(json.dumps(doc))
PY
    xdotool windowfocus "$dialog" key Escape
    sleep .55
    "$tmp/close-window" "$win"
    wait_app
    pid=
    # Simulate another computer with a different setup under the same name.
    echo '{"version":1,"presets":[{"name":"Stage B","channels":[1,2,10,11],"tracks":15,"offsetMs":0}]}' > "$library"
    cp "$library" "$tmp/before"
    launch
    cc "$(dirname "$0")/midi-receiver.c" -lasound -o "$tmp/receiver"
    "$tmp/receiver" > "$tmp/midi-capture" &
    receiver=$!
    sleep .35
    grep -q '^destination ' "$tmp/midi-capture"
    xdotool windowfocus "$win" key t
    sleep .6
    click 194 603
    sleep .3
    click 191 695
    sleep .6
    # Never play unless the receiver confirmed our own app's connection.
    grep -qx "connected $pid" "$tmp/midi-capture"
    click 790 604 # Clock
    click 85 105
    sleep 2.3
    click 870 604 # Panic
    sleep 1
    # Review and cancel without writing. 32 incoming rows exceed 31 free slots.
    click 840 560
    dialog=$(wait_for_window 'MIDI routing presets')
    sleep .6
    route_file 84 Import Tour
    review_click() {
        xdotool mousemove --window "$dialog" "$1" "$2" click 1
        sleep .35
    }
    review_click 112 335 # Empty selection
    review_click 350 30  # Select all
    review_click 112 335 # Too many
    cmp "$library" "$tmp/before"
    xdotool mousemove --window "$dialog" 610 335 click 1
    sleep .5
    cmp "$library" "$tmp/before"
    route_file 84 Import Tour
    review_click 350 30
    review_click 451 30 # Clear all pages
    for i in {1..6}; do review_click 474 335; done
    review_click 36 162 # Row 32 on the last page
    for i in {1..6}; do review_click 275 335; done
    review_click 36 130 # Row 1, saved as Stage B (2)
    review_click 112 335
    sleep .5
    cmp "$library.bak" "$tmp/before"
    route_file 397 Export Merged
    sleep .8 # Let the chooser release its modal peer before pressing Recall.
    cmp "$library" "$tmp/Merged.fbroutes"
    python3 - "$tmp" <<'PY'
import json,sys
from pathlib import Path
def rows(file):
    return json.loads((Path(sys.argv[1])/file).read_bytes())['presets']
assert rows('Merged.fbroutes') == rows('before') + [
    dict(rows('Stage.fbroutes')[0],name='Stage B (2)'),rows('Tour.fbroutes')[-1]]
print('Selected rows 1 and 32 across pages, preserved the original and exported all three')
PY
    xdotool windowfocus "$dialog" mousemove --window "$dialog" 407 72 click 1
    for i in {1..40}; do
        xdotool search --onlyvisible --name '^MIDI routing presets$' >/dev/null || break
        sleep .1
    done
    if xdotool search --onlyvisible --name '^MIDI routing presets$' >/dev/null; then
        echo "Recall did not close the routing dialog" >&2
        exit 1
    fi
    sleep .8
    xdotool windowfocus "$win"
    python3 -c 'import time; print(time.monotonic_ns()//1000)' > "$tmp/play-time"
    click 85 105
    sleep 1.65
    click 870 600 # Panic with future events still pending
    sleep 1
    click 398 630 # Reset channels and offset, preserve track switches and clock
    sleep .6
    click 85 105
    sleep 1.65
    click 389 605 # Disconnect during playback
    sleep .4
    click 190 105
    python3 - "$tmp/midi-capture" "$tmp/play-time" <<'PY'
from pathlib import Path
import sys
channels,clocks,active=[],[],set()
running=False
for line in Path(sys.argv[1]).read_text().splitlines()[2:]:
    if line=='start':
        assert not running and not active
        channels.append(set())
        clocks.append([])
        running=True
    elif line=='stop':
        assert running
        running=False
    elif line.startswith('clock '):
        assert running
        clocks[-1].append(int(line.split()[1]))
    else:
        kind,ch,note,v=line.split()
        key=int(ch),int(note)
        if kind=='on':
            assert running and key not in active and 0<int(v)<128
            channels[-1].add(int(ch))
            active.add(key)
        else:
            assert kind=='off'
            active.remove(key)
assert not running and not active
assert channels==[{1,2,10,11},{16,2,11},{1,10,11}],channels
assert clocks[1][0] - int(Path(sys.argv[2]).read_text()) >= 100000 # +100 ms offset
for times in clocks:
    assert len(times)>40,len(times)
    intervals=[(b-a)/1000 for a,b in zip(times,times[1:])]
    mean=sum(intervals)/len(intervals)
    print('MIDI clock pulses, mean/min/max interval in ms',len(times),round(mean,3),min(intervals),max(intervals))
    assert 18 < mean < 24,mean  # 120 BPM, 24 clocks per quarter
print('MIDI output channels, swap, offset, reset, panic, disconnect and balanced notes passed',channels)
PY
    "$tmp/close-window" "$win"
    wait_app
    pid=
    kill "$receiver"
    wait "$receiver" || true
    receiver=
    source "$(dirname "$0")/midi-split.sh"
fi
