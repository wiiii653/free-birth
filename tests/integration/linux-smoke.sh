#!/usr/bin/env bash
# Run in a private X display. Fail before Play unless our stream reaches the test sink.
set -euo pipefail
app=${1:?pass the path to the FreeBirth executable}
for cmd in xvfb-run evilwm xdotool pactl parec python3; do command -v "$cmd" >/dev/null; done
if [[ ${2:-} != --inside-xvfb ]]; then
    exec timeout 25 xvfb-run -a bash "$0" "$app" --inside-xvfb
fi
tmp=$(mktemp -d)
sink=freebirth_test_$$
module=$(pactl load-module module-null-sink sink_name="$sink" rate=48000 channels=2)
cleanup() {
    if [[ -n ${rec:-} ]]; then kill "$rec" 2>/dev/null || true; fi
    if [[ -n ${pid:-} ]]; then kill "$pid" 2>/dev/null || true; fi
    pactl unload-module "$module"
    rm -rf "$tmp"
}
trap cleanup EXIT
cc "$(dirname "$0")/close-window.c" -lX11 -o "$tmp/close-window"
evilwm >"$tmp/wm.log" 2>&1 &
sleep 0.3
cat > "$tmp/alsa.conf" <<END
pcm.!default { type pulse device "$sink" hint { show on description "Test Output" } }
seq.default { type hw }
END
ALSA_CONFIG_PATH="$tmp/alsa.conf" PULSE_SINK="$sink" "$app" &
pid=$!
win=$(xdotool search --sync --onlyvisible --name '^FreeBirth$' | head -1)
xdotool windowfocus "$win"
sleep 0.6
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
parec --latency-msec=20 --device="$sink.monitor" --rate=48000 --channels=2 --format=float32le >"$tmp/audio.raw" &
rec=$!
click() { xdotool mousemove --window "$win" "$1" "$2" click 1; }
sleep 1
click 362 170
xdotool key ctrl+a 1 5 0 Return
click 95 185  # Play
sleep 0.7
click 787 119 # Mute
sleep 0.45
click 787 119
sleep 0.6
click 213 180 # Stop
sleep 0.5
kill "$rec"
wait "$rec" || true
rec=
click 790 42
setup=$(xdotool search --sync --onlyvisible --name '^Audio setup$' | head -1)
sleep 0.4
xdotool windowfocus "$setup" key Escape
sleep 0.4
"$tmp/close-window" "$win"
wait "$pid"
pid=
python3 - "$tmp/audio.raw" <<'PY'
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
PY
