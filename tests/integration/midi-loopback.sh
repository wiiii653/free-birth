# Optional dual return check, sourced only after both sender PIDs were verified.
# These are the only three application inputs on the isolated test system.
[[ $(aconnect -i | grep -c '^client ') == 4 ]] # System, MIDI Through, two returns
sleep .5
click 662 522
timing=$(wait_for_window "MIDI timing check")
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
sleep .25
timing_click 101 435 # cancel midway
sleep .6
grep -qx stop "$tmp/primary"
grep -qx stop "$tmp/secondary"
timing_click 101 435 # retry with fresh return handles
sleep 2.5
timing_click 290 435
python3 - <<'PY'
import tkinter as tk, re
root=tk.Tk()
root.withdraw()
report=root.clipboard_get()
print(report)
assert '120 BPM, 96 paired clock pulses' in report and 'Offsets   0 ms   /   65 ms' in report
assert 55 < float(re.search(r'median ([-+\d.]+) ms',report)[1]) < 75
assert 0 <= float(re.search(r'p95 absolute deviation ([\d.]+) ms',report)[1]) < 10
PY
timing_click 509 435
for log in primary secondary; do
    [[ $(grep -cx start "$tmp/$log") == 2 && $(grep -cx stop "$tmp/$log") == 2 ]]
    : > "$tmp/$log" # receivers use append mode
done
echo 'MIDI loopback, cancel, retry and clipboard passed'
