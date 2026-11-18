# A07 · Desktop GPU baseline capture manifest

Each row specifies one case. Substitute the three numeric IDs and the case name
into the command below. All 108 cases use the A06 native game revision
`e423eba`, seed 1, the center placement preset, yaw 0.6 radians, pitch 0,
default first-person loadout and the desktop GPU renderer. Center placement
is relative to each generated map. Use the A01 Apple M3/display configuration:
1200 × 800 logical view and 2400 × 1600 exported PNG. Capture 240 frames with
profiling enabled (30 warm-up frames, 210 in the reported window).
[A01 environment](A01-environment.md) · [A06 reference capture and timings](A06-capture.md)

## Command for one case

From the repository root, set `layout`, `time_id`, `weather` and `case_id`
from the same row. For example, the first row expands to:

```sh
layout=0
time_id=0
weather=0
case_id=layout0-compound-day-clear
out="build/ogre-baseline/e423eba/matrix/$case_id"
mkdir -p "$out"
build/fpsgame --screenshot "$out/frame.png" --layout "$layout" --seed 1 \
  --center --yaw 0.6 --pitch 0 --time "$time_id" --weather "$weather" \
  --frames 240 --perf > "$out/perf.log" 2>&1
```

The first case already has a capture and profiler log from A06 at the paths in
the reference report. The paths in the command above are for new runs.
A08 records the evidence for each batch as it is captured and inspected.

## Cases

| Case ID | Layout | Time | Weather |
| --- | ---: | ---: | ---: |
| `layout0-compound-day-clear` | 0 | 0 | 0 |
| `layout0-compound-day-rain` | 0 | 0 | 1 |
| `layout0-compound-day-storm` | 0 | 0 | 2 |
| `layout0-compound-day-fog` | 0 | 0 | 3 |
| `layout0-compound-dusk-clear` | 0 | 1 | 0 |
| `layout0-compound-dusk-rain` | 0 | 1 | 1 |
| `layout0-compound-dusk-storm` | 0 | 1 | 2 |
| `layout0-compound-dusk-fog` | 0 | 1 | 3 |
| `layout0-compound-night-clear` | 0 | 2 | 0 |
| `layout0-compound-night-rain` | 0 | 2 | 1 |
| `layout0-compound-night-storm` | 0 | 2 | 2 |
| `layout0-compound-night-fog` | 0 | 2 | 3 |
| `layout1-warehouse-day-clear` | 1 | 0 | 0 |
| `layout1-warehouse-day-rain` | 1 | 0 | 1 |
| `layout1-warehouse-day-storm` | 1 | 0 | 2 |
| `layout1-warehouse-day-fog` | 1 | 0 | 3 |
| `layout1-warehouse-dusk-clear` | 1 | 1 | 0 |
| `layout1-warehouse-dusk-rain` | 1 | 1 | 1 |
| `layout1-warehouse-dusk-storm` | 1 | 1 | 2 |
| `layout1-warehouse-dusk-fog` | 1 | 1 | 3 |
| `layout1-warehouse-night-clear` | 1 | 2 | 0 |
| `layout1-warehouse-night-rain` | 1 | 2 | 1 |
| `layout1-warehouse-night-storm` | 1 | 2 | 2 |
| `layout1-warehouse-night-fog` | 1 | 2 | 3 |
| `layout2-office-day-clear` | 2 | 0 | 0 |
| `layout2-office-day-rain` | 2 | 0 | 1 |
| `layout2-office-day-storm` | 2 | 0 | 2 |
| `layout2-office-day-fog` | 2 | 0 | 3 |
| `layout2-office-dusk-clear` | 2 | 1 | 0 |
| `layout2-office-dusk-rain` | 2 | 1 | 1 |
| `layout2-office-dusk-storm` | 2 | 1 | 2 |
| `layout2-office-dusk-fog` | 2 | 1 | 3 |
| `layout2-office-night-clear` | 2 | 2 | 0 |
| `layout2-office-night-rain` | 2 | 2 | 1 |
| `layout2-office-night-storm` | 2 | 2 | 2 |
| `layout2-office-night-fog` | 2 | 2 | 3 |
| `layout3-town-day-clear` | 3 | 0 | 0 |
| `layout3-town-day-rain` | 3 | 0 | 1 |
| `layout3-town-day-storm` | 3 | 0 | 2 |
| `layout3-town-day-fog` | 3 | 0 | 3 |
| `layout3-town-dusk-clear` | 3 | 1 | 0 |
| `layout3-town-dusk-rain` | 3 | 1 | 1 |
| `layout3-town-dusk-storm` | 3 | 1 | 2 |
| `layout3-town-dusk-fog` | 3 | 1 | 3 |
| `layout3-town-night-clear` | 3 | 2 | 0 |
| `layout3-town-night-rain` | 3 | 2 | 1 |
| `layout3-town-night-storm` | 3 | 2 | 2 |
| `layout3-town-night-fog` | 3 | 2 | 3 |
| `layout4-harbor-day-clear` | 4 | 0 | 0 |
| `layout4-harbor-day-rain` | 4 | 0 | 1 |
| `layout4-harbor-day-storm` | 4 | 0 | 2 |
| `layout4-harbor-day-fog` | 4 | 0 | 3 |
| `layout4-harbor-dusk-clear` | 4 | 1 | 0 |
| `layout4-harbor-dusk-rain` | 4 | 1 | 1 |
| `layout4-harbor-dusk-storm` | 4 | 1 | 2 |
| `layout4-harbor-dusk-fog` | 4 | 1 | 3 |
| `layout4-harbor-night-clear` | 4 | 2 | 0 |
| `layout4-harbor-night-rain` | 4 | 2 | 1 |
| `layout4-harbor-night-storm` | 4 | 2 | 2 |
| `layout4-harbor-night-fog` | 4 | 2 | 3 |
| `layout5-estate-day-clear` | 5 | 0 | 0 |
| `layout5-estate-day-rain` | 5 | 0 | 1 |
| `layout5-estate-day-storm` | 5 | 0 | 2 |
| `layout5-estate-day-fog` | 5 | 0 | 3 |
| `layout5-estate-dusk-clear` | 5 | 1 | 0 |
| `layout5-estate-dusk-rain` | 5 | 1 | 1 |
| `layout5-estate-dusk-storm` | 5 | 1 | 2 |
| `layout5-estate-dusk-fog` | 5 | 1 | 3 |
| `layout5-estate-night-clear` | 5 | 2 | 0 |
| `layout5-estate-night-rain` | 5 | 2 | 1 |
| `layout5-estate-night-storm` | 5 | 2 | 2 |
| `layout5-estate-night-fog` | 5 | 2 | 3 |
| `layout6-refinery-day-clear` | 6 | 0 | 0 |
| `layout6-refinery-day-rain` | 6 | 0 | 1 |
| `layout6-refinery-day-storm` | 6 | 0 | 2 |
| `layout6-refinery-day-fog` | 6 | 0 | 3 |
| `layout6-refinery-dusk-clear` | 6 | 1 | 0 |
| `layout6-refinery-dusk-rain` | 6 | 1 | 1 |
| `layout6-refinery-dusk-storm` | 6 | 1 | 2 |
| `layout6-refinery-dusk-fog` | 6 | 1 | 3 |
| `layout6-refinery-night-clear` | 6 | 2 | 0 |
| `layout6-refinery-night-rain` | 6 | 2 | 1 |
| `layout6-refinery-night-storm` | 6 | 2 | 2 |
| `layout6-refinery-night-fog` | 6 | 2 | 3 |
| `layout7-border-day-clear` | 7 | 0 | 0 |
| `layout7-border-day-rain` | 7 | 0 | 1 |
| `layout7-border-day-storm` | 7 | 0 | 2 |
| `layout7-border-day-fog` | 7 | 0 | 3 |
| `layout7-border-dusk-clear` | 7 | 1 | 0 |
| `layout7-border-dusk-rain` | 7 | 1 | 1 |
| `layout7-border-dusk-storm` | 7 | 1 | 2 |
| `layout7-border-dusk-fog` | 7 | 1 | 3 |
| `layout7-border-night-clear` | 7 | 2 | 0 |
| `layout7-border-night-rain` | 7 | 2 | 1 |
| `layout7-border-night-storm` | 7 | 2 | 2 |
| `layout7-border-night-fog` | 7 | 2 | 3 |
| `layout8-complex-day-clear` | 8 | 0 | 0 |
| `layout8-complex-day-rain` | 8 | 0 | 1 |
| `layout8-complex-day-storm` | 8 | 0 | 2 |
| `layout8-complex-day-fog` | 8 | 0 | 3 |
| `layout8-complex-dusk-clear` | 8 | 1 | 0 |
| `layout8-complex-dusk-rain` | 8 | 1 | 1 |
| `layout8-complex-dusk-storm` | 8 | 1 | 2 |
| `layout8-complex-dusk-fog` | 8 | 1 | 3 |
| `layout8-complex-night-clear` | 8 | 2 | 0 |
| `layout8-complex-night-rain` | 8 | 2 | 1 |
| `layout8-complex-night-storm` | 8 | 2 | 2 |
| `layout8-complex-night-fog` | 8 | 2 | 3 |
