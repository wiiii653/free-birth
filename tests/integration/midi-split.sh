# Sourced by linux-smoke.sh inside the isolated display after the single-port test.
[[ $(aconnect -o | grep -c '^client ') == 1 ]]
aconnect -o | grep -q "^client 14: 'Midi Through'"
launch
"$tmp/receiver" >> "$tmp/primary" &
receiver=$!
trap 'kill "$receiver" 2>/dev/null || true; cleanup' EXIT
sleep .5
xdotool windowfocus "$win" key t
sleep .8
click 194 603
sleep .4
click 191 695
sleep .7
grep -qx "connected $pid" "$tmp/primary"
"$tmp/receiver" "FreeBirth drums" >> "$tmp/secondary" &
other=$!
trap 'kill "$receiver" "$other" 2>/dev/null || true; cleanup' EXIT
sleep .5
grep -q '^destination ' "$tmp/secondary"
[[ $(aconnect -o | grep -c '^client ') == 3 ]]

open_split() {
    xdotool windowfocus "$win"
    sleep .6
    click 831 522
    split=$(wait_for_window "Split MIDI outputs")
    sleep .5
}
split_click() {
    xdotool windowfocus "$split" mousemove --window "$split" "$1" "$2" click 1
    sleep .4
}
choose_second() {
    split_click 388 108
    xdotool mousemove --window "$split" 255 209 click 1
    sleep .6
}
play_split() {
    xdotool windowfocus "$win"
    click 85 105
    sleep 1.8
    click 870 600
    sleep .8
    for log in primary secondary; do echo boundary >> "$tmp/$log"; done
}
open_split
choose_second
split_click 505 240 # Clock to both
split_click 500 334 # Cancel
if grep -q "^connected " "$tmp/secondary"; then exit 1; fi
open_split
choose_second
split_click 505 240
split_click 100 334 # Apply
sleep .5
# Never play before BOTH virtual receivers confirm the source PID.
grep -qx "connected $pid" "$tmp/secondary"
# Stage a third candidate, then remove it before Apply. The working pair
# must remain unchanged, and the dialog must stay open to report the error.
"$tmp/receiver" "FreeBirth temporary" >> "$tmp/temporary" &
candidate=$!
trap 'kill "$receiver" "$other" "$candidate" 2>/dev/null || true; cleanup' EXIT
sleep .5
grep -q '^destination ' "$tmp/temporary"
open_split
split_click 388 108
xdotool mousemove --window "$split" 255 241 click 1
sleep .6
kill "$candidate"
wait "$candidate" || true
trap 'kill "$receiver" "$other" 2>/dev/null || true; cleanup' EXIT
sleep .5
split_click 100 334
sleep .5
xdotool search --onlyvisible --name '^Split MIDI outputs$' >/dev/null
split_click 500 334
sleep .6
xdotool windowfocus "$win"
click 790 604 # Arm clock
play_split

open_split
split_click 65 190  # Acid A to output 2
split_click 350 190 # 808 to output 1
split_click 352 240 # Clock to output 2 only
split_click 100 334
sleep .5
click 501 629
sleep .65
click 475 601 # Acid A channel 16, still output 2
sleep .6
play_split

open_split
split_click 388 108
xdotool mousemove --window "$split" 255 145 click 1 # Return to one device and disarm Clock
sleep .6
split_click 100 334
sleep .6
play_split
python3 - "$tmp" <<'PY'
from pathlib import Path
import sys
def check(port,expected):
    rows=Path(sys.argv[1],port).read_text().split('boundary')
    assert len(rows)==4 and not rows[-1].strip()
    counts=[]
    for block,(wanted,clock) in zip(rows,expected):
        seen,held=set(),set()
        events=[line.split() for line in block.splitlines() if line.strip()]
        kinds=[e[0] for e in events]
        assert kinds.count('start')==kinds.count('stop')==int(clock), (port,kinds)
        if clock:
            assert kinds.index('start')<kinds.index('clock')<kinds.index('stop')
        counts.append(kinds.count('clock'))
        assert counts[-1]>40 if clock else counts[-1]==0
        for e in events:
            if e[0] not in ('on','off'): continue
            key=int(e[1]),int(e[2])
            if e[0]=='on':
                assert key not in held
                held.add(key)
                seen.add(key[0])
            else: held.remove(key)
        assert not held and seen==wanted,(port,held,seen,wanted)
    return counts
a=check('primary',[({1,2},True),({2,10},False),({16,2,10,11},False)])
b=check('secondary',[({10,11},True),({16,11},True),(set(),False)])
assert a[0]==b[0]
print('Dual MIDI split, clock counts, remap, Panic and return to one device passed',a,b)
PY
"$tmp/close-window" "$win"
wait "$pid"
pid=
