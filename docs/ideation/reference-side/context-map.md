# Context Map: reference-side

**Phase**: 3 (extends the maps of phases 1 and 2, which are kept below)
**Gates**: 5/5 ready
**Verdict**: GO

Line numbers in the phase 3 sections are from commit 8a9e592 (phases 1 and 2 done). All paths are relative to `/Users/tinetti/Projects/slide-guide-overlays/.worktrees/feat-reference-side`. Nothing was built or run on the Sim PC while scouting.

# Phase 3: Teammates' laps

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | Two places in `TeamTelemetry.cpp` (encode 71-84, decode 240-248) and the comment at `TeamTelemetry.h:52-56`; `drivenLaps()` and a new suite in `tests/telemetry_tests.cpp`; `SidePlan`, `FakeRelay` and `Test-Side` in `tests/smoke.ps1`; `CLAUDE.md:292`, `README.md`. No new files, so no project files change |
| Pattern familiarity | ready | Read the whole path of the gear (`encodeBody()`, `readTelemetry()`, `test_gear_packets()`), of a teammate's laps (`peerAccept()`, `takeNewLaps()`, `offerTeam()`), `measureSides()`, `FakeRelay`, `SidePlan`, `Test-Side` |
| Dependency awareness | ready | Consumers listed below. `relay/src/lib.rs` read: its `Header` ignores unknown fields and the packet is forwarded byte for byte, so it needs no change |
| Edge case coverage | ready | List below, including a data race that the obvious way of writing `--side` would create |
| Test strategy | ready | `tests/sim-pc.sh unit`, `side`, `smoke side`, then `smoke all` into the hashed file. Exact patterns are named below |

## Key Patterns

- `TeamTelemetry.cpp:71-84`, `inputs` in `encodeBody()`: `delta` and `gear` are optional members there. `heading` goes beside them, only if valid. `num()` turns NAN into 0, which would be a real heading (north), so the check before it is essential.
- `TeamTelemetry.cpp:240-248`, `inputs` in `readTelemetry()`: the gear is read with `getNum()` into the double `d` and checked. Do the same for the heading: a number from -7 to 7, and only then `(float)d`. It must stay out of the `&&` chain for `extra`.
- `Rows.h:41`: `RowData::heading` exists, default NAN, "Not covered by `extra`". `localRowData()` (`TeamTelemetry.cpp:674`) fills it, and `sendPacket()` uses that, so the runtime needs nothing else.
- `TeamTelemetry.cpp:289-309` `peerAccept()` already gives `p.data` to `peer.trace` and `peer.recorder`. `LapTrace::between()` mixes headings (`LapTrace.h:115`). So laps get their path by themselves.
- `tests/telemetry_tests.cpp:2789-2816` `test_gear_packets()`: the model for good, missing and malformed values, with the lambda `with( text )` around `signedBody()`.
- `tests/telemetry_tests.cpp:800-822` `test_largest_packet()`: add `in.data.heading` here. The packet is 995 bytes now by my own calculation in Python, and about 1021 with the longest heading (`,"heading":-1.23456794e-30`), so 1200 is enough. The suite needs its own check too, because the contract wants the size in `side-packets`.
- `tests/telemetry_tests.cpp:4286-4365` `SideCar` (with `hz`, `withoutHeading`) and 4703-4752 `test_side_recorder()`: laps at 20 Hz and one sample without a heading, but directly into a `LapRecorder`. The new suite does the same through `encodePacket()`, `decodeDatagram()` and `peerAccept()`, as `TestMate::drive()` does (3910-3954, there with `lapSample()`, which has no heading).
- `tests/telemetry_tests.cpp:10105-10111`: how a suite is registered. The contract greps `suite side-packets: ok`.
- `tests/telemetry_tests.cpp:4948-4974` `drivenLaps( rows, sent )`: with `sent` it already takes each third row and drops 5%, but gives `row.d` straight to the recorder. That is the part that has to go through packets. The cases "teammate" and the last line `PASS: side, 5 pairs, 3 optimums, 5 teammates` exist (5130-5211).
- `tests/smoke.ps1`:
  - 897-951 `SidePlan`: `At( seconds )`, `Drive( seconds, meters, degrees )`; the constant `LapTime = 10`.
  - 1287-1452 `FakeRelay`: the class `Driver` (1294), `DrivePlan()` (1324) and `Pass()`, which builds the JSON. In `Pass()` the speed is always 40, the yaw rate 0.1, and there is no heading.
  - 4386-4451 `Test-Side`: `$relay` is null today, and the config has no team key.
  - 3843-3846: a config with `team_key`, `team_name`, `relay_host`, `relay_port`. End with `Assert-Relay $relay` (1776) and dispose of the relay in `finally`.
- `OverlaySlipAngleFrontRear.h:792-801` `sideNote()`: "needs the new version" for the three team presets is done (phase 2).

## Dependencies

- `encodePacket()` — consumed by → `sendPacket()` (`TeamTelemetry.cpp:710`) and tests. Tests compare whole bodies: 7469 has no `inputs`, and 690-697 and 2801 have a NAN heading, so all of them stay valid.
- `decodeDatagram()` — consumed by → `receive()` (`TeamTelemetry.cpp:642`) and tests.
- `RowData::heading` of a teammate — consumed by → `LapRecorder` (path), `LapTrace`, `SidePosition::setReference()`. No graph draws it.
- `Peer::recorder` → `takeNewLaps()` → `laps_tick()` (`ReferenceLap.cpp:835`) → `LapStore::offerTeam()` (624) → `teamBest`, `teamOptimum`, `mateOptimum`. "Use B's last lap" saves the same lap, now with its path.
- The relay (`relay/src/lib.rs`): `verify()` checks size (33 to 1200), tag, `v`, name, `seq` and `ts`; `handle()` sends the packet on unchanged. No change, no deployment. `FakeRelay.Check()` mirrors it and needs none either.
- Older app versions read `inputs` by name and ignore the new key.
- `SidePlan` — consumed by → `FakeSim` (1051, 1175-1182, and `Pass()`), later also `FakeRelay`. A changed constructor has to keep 10 s for `FakeSim`.
- `FakeRelay.Pass()` — consumed by → every case with teammates. The JSON of the other kinds of drivers must stay as it is; some of them imitate older versions on purpose.

## Conventions

As in phases 1 and 2 (below). In addition:

- Comments in `TeamTelemetry.h` list which fields are optional and what a malformed one does; add the heading there.
- In `FakeRelay` numbers are formatted with `ToString( "F4", CultureInfo.InvariantCulture )`, the position with `F6`. Use at least `F6` for the heading.
- Smoke assertion: the text must start with `side team:`.
- `CLAUDE.md` in the same commit: the field in "Packets have two optional objects" (292), what `side` does for teammates (241 and near it), `FakeRelay` and `SidePlan` in the paragraph about the smoke cases (46). `README.md`: 79 already explains "needs the new version"; 87 and 120 say what older versions don't send.

## Test strategy

1. Suite `side-packets` first; it has to fail before the codec changes.
2. `tests/sim-pc.sh unit`, then `tests/sim-pc.sh side` (last line `PASS: side, 5 pairs, 3 optimums, 5 teammates`).
3. `tests/sim-pc.sh smoke side`, and `smoke reference drivers lineup` because `FakeRelay` changed.
4. The final run from the spec, after the last change of code. The hash covers all files except `docs` and `*.md`, so `CLAUDE.md` and `README.md` can still change afterwards.

## Risks

1. **Data race in `--side`.** `encodeBody()` changes the global `picojson::fractional_format()` (`picojson.h:137-142`, "single-threaded main loop") and sets it back. `drivenLaps()` runs in one thread for each recording (`inThreads()` in `measureSides()`). If it encodes packets there, some get numbers with only 2 decimals, at random, and the result of `side` changes from run to run. Do the `sent` laps one after the other on the main thread, after the threads that read the files. Don't change picojson for it.
2. **A tie doesn't make a teammate the best.** `offerTeam()` replaces the team's best only with a faster lap (`ReferenceLap.cpp:645`), and the user already has one of 10 s. With the same `SidePlan` the reference stays the user's own. Give the teammate's plan a shorter lap, for example 9.5 s: that is 0.105 laps/s, and `droveOn()` allows 0.15. The lap time is sent with one decimal, so choose one that has only one.
3. **The smoke check must tell the two references apart.** Choose a line that gives another side than the user's own lap would (which is on the middle line). For example the user 2 m left and the teammate 4 m left: the bar goes left, while with the user's own lap it goes right. Also wait until the window says that the team's best lap is B's before looking at the strip.
4. **Room in the time limit.** The last full run in phase 2 took 293 s of 300. A teammate's lap needs about 12.5 s of driving (0.5 s to the line, 9.5 s, 2.5 s for incidents). Start the teammate together with `SetSidePlan()`, so the lap is driven during the skips that are there already, and check it at the end. Don't add a second run of the app.
5. **The relay must take part in all skips.** `Skip-Time` passes `$relay`, but the reset in `Test-Side` calls `[TestClock]::Skip( $sim, $null, 0.15 )`. Pass `$relay` there, or the teammate has a gap; over 0.25 s ends their lap. In real time a stall of the PC can do the same, so wait with `Wait-Skipping` long enough for one more lap.
6. **`FakeRelay` sends only after it has heard from the app** (`app == null` until then). Start the teammate after "On track".
7. **Changing the reference in the middle of the case.** `SidePosition::setReference()` aligns the new path to the old one, so the position should stay known, but the case resets and counts notes before that. Do the team check after the reset, and don't expect a new line `reference side:` in the log.
8. **Everything has to agree in `Pass()`.** `VelocityX`, `VelocityY`, `YawNorth` and the position must come from one `At( seconds )` with the same `seconds` as `ts`. The speed of 40 that is sent now would give a circle of the wrong size.
9. **One known unstable smoke check.** "marker between corners" in the case `corners` fails at times, also before this feature (notes of phase 2). If the final run fails only there, report it and run again; don't count it as caused by this phase, and don't hide it.
10. **A note that can be wrong, outside this phase.** `restartTeam()` starts the team's best with the user's own session lap. If that is from an older version without a path, `sideNote()` says "needs the new version" although the lap is the user's own. It goes with the next faster lap. Mention it, or decide by `lap->driver` if John wants it.
11. **Decision log**: no contradiction found. The rejected "only .ibt recordings" is still partly true in the code: `sent` loses rows but doesn't go through packets yet, which is this phase's work.

## Edge cases for the builder

- Heading 0, -pi, 6.2, exactly -7 and 7, just beyond them; missing; `"1"`, `null`, `true`, `[1]`, `1e300`. In all of them `extra`, `throttle`, `delta`, `gear` and `lap` stay as they were.
- A number that picojson can't read at all (`1e999`) still rejects the whole packet, as for every other field.
- NAN, infinity and values out of range when sending: left out, never 0.
- Not driving, or `extra` false: no `inputs`, so no heading.
- One packet without a heading in the middle of a lap: only that lap has no path, the next one has. At the line it can be both laps (see `test_side_recorder()`).
- A lost packet isn't a missing heading: gaps up to 0.25 s keep the path.
- A heading over +-pi between two packets: `mixHeading()` goes the short way.
- The longest name, track and car with every optional field: at most 1200 bytes.
- `--side`: `seq` has to rise from 1, `ts` is in whole microseconds, the row's `pos.valid` false still has to interrupt the recorder, and `first` / `last` of `DrivenLap` stay row numbers. `IbtFile.cpp:147` sets `extra`, so the heading is sent. The laps have no incident count, so they are `Unknown`; `takeNewLaps()` returns them all the same.

---

# Phase 2: The strip (done, commit 8a9e592)

**Gates then**: 5/5 ready, GO. Line numbers in the phase 2 sections are from commit 38f2ecf (phase 1 done).

What came out differently (`implementation-notes-phase-2.html`): `limitTopStrips()` makes both top strips lower where they leave no room; each chevron stays in its own 0.62 h; the bar is in whole pixels; the log has `reference side: <note>` or `ok` when the note changes; a reset in `SidePlan` happens in the fifth row of a skip; the rows in Settings are closer together; a full smoke run took 287 to 293 s.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and change. Found in addition: the menu's list of graphs in `tests/smoke.ps1:3287`, the list the spec places in the case `graphs` is in `choices` (3579-3581), `ValidateSet` and `switch` in `smoke.ps1`, two exclusions in `tests/telemetry_tests.cpp` (653, 663), and the three project files |
| Pattern familiarity | ready | Read every place where `cornerDelta` / `cornerSize` is a special case: overlay, `CornerDisplay.h`, `PanelMessages`, `main.cpp`, `panel.html`, unit tests, the smoke case `corners` |
| Dependency awareness | ready | `rg` for `cornerDelta`, `cornerSize`, `GRAPHS`, `validMetric`, `RowSize`; consumers listed below |
| Edge case coverage | ready | List below. Two of them (heights of both strips, exact spot of a reset) need a decision by the builder; a suggestion is given |
| Test strategy | ready | `bun test tests/panel-rules.test.js`, `tests/sim-pc.sh build`, `unit`, `smoke side graphs choices corners menu`, `smoke all`. Pattern for the suite at `tests/telemetry_tests.cpp:1094-1123` and 10023-10026, for the case at `tests/smoke.ps1:3972` |

## Key Patterns

- `SidePosition.h` (phase 1): `side_now()` gives `Side { known, offset, headingKnown, heading }`. `offset`: meters to the reference, **right is positive**. `heading`: degrees the user points further **right** than the reference. So the user points toward the reference when both have the same sign (green), and away when they differ (red). It returns an empty `Side` on pit road, off track and for a reference without a path. `main.cpp` calls `side_tick()` after `laps_tick()`; it is before the overlays.
- `CornerDisplay.h`: head comment and style of a header-only pure file. Reuse `mixColor()` (23), `cornerStripHeight( rowHeight, percent )` (87) and the shape of `limitCornerSize()` (81, clamps and rounds). 100 to 300 are `MIN_CORNER_SIZE` / `MAX_CORNER_SIZE` (78).
- `OverlaySlipAngleFrontRear.h`, all places with a special case for the corner delta:
  - 152-163 `readCornerSize()` / `writeCornerSize()` (`General.corner_delta_size`); 491 read in `onConfigChanged()`; 1432 `m_cornerSize`.
  - 401-411 `isCornerDelta()`, `cornerDeltaOf()` (looks in front and back).
  - 670-730 `drawPanel()`: `cornerH`, `belowCorners` (translation for curves, title, readout), `graphH` (692), `drawCornerStrip()` (711), `drawTitle( ..., h - cornerH )`, `drawReadout( ..., h - cornerH )`. With both strips, Reference Side is at y = 0, the corner strip below it needs its own translation, and everything else goes below both.
  - 752-761 `cornerNote()`; 838 where it is added (only if `live`).
  - 840-862 end of `sampleMetric()`: a graph that isn't handled here falls into `graphValues()`, which gives NAN. Reference Side should add nothing. This is also the place to take the `Side` for this update (sample or `side_now()`), because `onUpdate()` can run twice for the window and VR and must only draw.
  - 1171-1179 `drawMetric()`: returns for strips.
  - 1261 `drawTitle()`: takes labels from `metricName( m, m_mates, note, scale )`.
- `OverlayCornerMarker.h:193-216` `drawIcon()`: a filled path geometry with a dark outline (`DrawGeometry` 2 x px, then `FillGeometry`). The pattern for chevrons. `createGapPath()` in the slip overlay (1437) is the one inside this class.
- Setting, end to end: `PanelMessages.h` 20 (enum), 30 (field), 114 (state), 151 (comment with the commands); `PanelMessages.cpp` 171-176 (parse, limits), 630 (state); `main.cpp` 587 and 1071-1073. Put the default into `SideDisplay.h` and include it in `PanelMessages.h`, as it does for `CornerDisplay.h`.
- `ui/panel.html`:
  - 461-466 `GRAPHS` and `validMetric` (inside the `Metric rules` markers), 583 `LINES`, which also gives a graph's chip its colors: an entry is required.
  - 610-692 `drawPlot()`: `FRONT_STRIP = 9` of 64, `TOP`, `HEIGHT`, `down` (translation applied by `add()`), `isCurve` (must exclude the new graph, or `draw()` looks up `SAMPLE`), and the corner strip after `down = 0`.
  - `cornerSize` is in seven more places: slider 357-361; key and call in `renderPanel()` 930 and 933; render loop 1496; send loop 1569; Enter list 1599 (`...Value`); `renderOnBlur` list 1621 (both ids); sample state 1674.
- `testdata/metric_drops.json:290-315`: the six cases for the corner delta. `mate1` and `reference` are `Invalid`. The contract greps for `"drop":{"graph":"referenceSide","who":"me"` with `"result":"Done"` **on one line**, so keep the format of the file.
- `tests/telemetry_tests.cpp`: 1094-1123 `test_corner_size()` (limits, heights, command with bad values), 470 and 513 (state), 9849-9870 `test_corner_metric()` (valid only for me, read from a layout and a file), 10023-10026 (`suite <name>: ok`). The contract looks for `suite side-strip: ok`.
- `tests/smoke.ps1`:
  - `[Win]::Corners` (318) and `[Win]::CornerStrip` (331): C# pixel helpers on a capture; the border is 2 pixels, so the strip starts at y = 2.
  - `CornerPlan` (799-873): the model for `SidePlan`. `At( seconds )` calculates everything from the time, `Last` comes 0.25 s after the line, `Reset()`.
  - `FakeSim`: `SetCornerPlan()` / `Corners()` / `Reset()`, and the block in `Pass()`, which takes one reading of the clock for all values.
  - `Test-Corners` 4090-4111: a size test with preview and a value that is too small.
  - `LapFile.Write` (917): writes SGL1 or SGL2 for "smoke track" and "smokecar gt3".

## Dependencies

- `Rows.h` `GRAPHS` — consumed by → `graphLabel()`, the menu (`OverlaySlipAngleFrontRear.h:279`, already filtered by `validMetric()`, so the new entry shows only under "Me"), `tests/telemetry_tests.cpp:661` (made-up driving moves every graph: exclude the new one like `cornerDelta`), 5386 (uses only the first ones, so append at the end) and 6151 (through `validMetric()`, fine).
- `Rows.h` `validMetric()` — consumed by → `Layout.cpp` (reading, `dropMetric()`), `PanelMessages.cpp`, the menu. Copy in `panel.html:466`.
- The label "Reference Side" in lists of the smoke tests, which break without a change:
  - `tests/smoke.ps1:3287` `$myGraphs = "$graphs|Corner Delta"` (case `menu`).
  - `tests/smoke.ps1:3579-3581` `$ids`, `$labels` **and `foreach ($i in 10..0)`, which becomes `11..0`** (case `choices`, not `graphs`). So also run `smoke choices`; it isn't in the spec's list of commands.
- `cornerStripHeight()` — consumed by → `drawPanel()` and unit tests. Use it unchanged.
- `drawPlot()` — consumed by → `renderPanel()` only.
- `FakeSim` — consumed by → every case with a session. Changes must be additive.
- Cases of `sim-pc.sh` — `smoke_cases` in `tests/sim-pc.sh:13`, `ValidateSet` in `tests/smoke.ps1:5`, `switch ($Case)` at the end of `smoke.ps1`. `tests/check.sh` has no list of its own. `side` is also a command of `sim-pc.sh` (`sim-pc.sh side`); `smoke side` doesn't collide with it.
- Project files: `SideDisplay.h` next to `CornerDisplay.h`: `iron.vcxproj:216`, `iron.vcxproj.filters:81`, `tests/telemetry-tests.vcxproj:122`.
- Docs: `CLAUDE.md` 23 (list of tested files), 43 (smoke cases), 98 (settings in the window), 146 (`cornerDelta` only `me`), 149 (a bullet after the corner delta), 208+ (notes if needed); `README.md` 75 (table of graphs) and 150 (settings).

## Conventions

As in phase 1 (below). In addition:

- The class `OverlaySlipAngleFrontRear` mixes two styles: static helpers with spaces inside parentheses, drawing code without. Follow the neighbors.
- Colors in the overlay: `D2D1::ColorF( 0xRRGGBB )`. Pure code returns `unsigned` 0xRRGGBB.
- Strips are in whole pixels.
- Drawing takes its size from `m_innerWidth` and the row's inner height, never from `m_width`, and the same function draws for the window and VR.
- PowerShell assertions: `Assert ($bool) 'text'`; the log has `ok: <text>`, and the contract greps `ok: side left:` and so on, so each text has to start with these words. `side team:` is phase 3.

## Test strategy

1. `bun test tests/panel-rules.test.js` (new cases in the table fail before `validMetric` and `GRAPHS` change).
2. `tests/sim-pc.sh unit`, suite `side-strip`: bar, color, chevrons, limits of the setting, heights, command, state, metric only for `me`.
3. `ui/panel.html` in a normal browser: put a `referenceSide` metric in the sample state only for looking at it.
4. `tests/sim-pc.sh build`, `tests/sim-pc.sh smoke side graphs choices corners menu`, then `smoke all` once (budget 20 s for the case; over 290 s in all means a shorter case).
5. `git ls-files` decides what is synced, so new files needn't be committed first.

## Risks

1. **Both strips at 300% plus strips at the bottom don't fit.** Today one strip is at most 42% of the row. Two are 84%: at an inner height of 116, 49 + 49 = 98, a gear takes 16 and the drivers 16. Then the top strips (drawn last) cover the gears, which can't happen today. At the lowest saved row (26 inside) it is 11 + 11 = 22, which leaves 4. The spec's "never leave less than what `graphH` keeps today" (`lineThickness() + 1`) isn't more exact. Suggestion: one pure function in `SideDisplay.h` that limits the two heights to what is left above the bottom strips, tested for rows from 26 to 600. Rows zoomed below 26 also exist (`minRowHeight()`).
2. **The page has the same problem.** `HEIGHT = 64 - TOP - ...`: with both at 300% `TOP` is 54, a gear in front takes 9 and three behind 3 each, so `HEIGHT` is -8 and `HEIGHT - 5` turns the curves upside down. Limit it the same way.
3. **A reset must hit a recorded sample almost exactly.** `SidePosition::drivenBefore()` accepts only 0.0002 laps, 0.3 m/s and 0.15 degrees. At 10 s per lap that is 2 ms, but rows are 16 ms apart, so an arbitrary spot "that was driven" usually doesn't match. In `SidePlan` keep a row that was published after the position was known, return to exactly its pct, speed and heading, and apply the reset inside `Pass()` with that row's clock reading, not with `Lap.Now` of the call. The app must also see that first row and have seen the old one: every row is seen during a skip, but one can be missed in real time.
4. **`Skip-Time` throws when a lap is lost.** A reset drops the lap in progress. `Test-Corners` resets in real time and waits with `Wait-Until { Get-DroppedLaps }` before it skips on. To reset within a skip, call `[TestClock]::Skip( $sim, $relay, ... )` directly, or do it in a lap that already doesn't count.
5. **`side unknown:` needs the right moment.** A clean lap becomes the reference only about 2.5 s after the line (`INCIDENT_DELAY`), and that clears the estimate. From there the position is known after about a quarter of the circle, so 2 to 3 s. Skip in small steps to the moment when the reference appears. Leaving and entering the track doesn't work as a start: `drivenBefore()` can find the spot again.
6. **The reference must not change in between.** The best lap is replaced only by a faster one (`LapStore::offer()`, strictly less), so laps of exactly 10 s keep the first one (d = 0). `droveOn()` allows at most 0.15 laps/s, and 10 s laps are 0.1.
7. **Room in FakeSim.** `YawNorth` is there since phase 1 (offset 68, `RowSize` 72, constant 0), so the spec's "`RowSize` and the offsets have to grow" is done. Only one more variable fits before `RowAt` (20 of 144 bytes from 1024 on), and rows may grow to 128 bytes. `SidePlan` needs none: `VelocityX`, `VelocityY`, `YawNorth`, `LapDistPct`, `LapLastLapTime`, and `Throttle` exist. Set `YawRate` too if the slip graph is in the picture.
8. **The sideways change must be consistent.** While `d` changes, the course isn't the tangent any more: add its sideways speed to the velocity, and turn `VelocityX/Y` against `YawNorth` so that `pi/2 - YawNorth + atan2( vy, vx )` is the real course (`groundVelocity()` in `Rows.h`). `YawNorth` is clockwise, the circle counterclockwise. On this circle, more meters left means closer to the middle, so the reference is on the **right** (`offset > 0`).
9. **An SGL3 lap for `side noheading:`.** `LapFile.Write` makes only SGL1 and SGL2. SGL2 takes the same path in the app (no heading, no path); extend it to SGL3 only if the spec is taken literally. Such a file as the saved lap is shown at once when `General.reference` isn't chosen.
10. **Titles can't be read from pixels, and nothing logs them.** For the note, check the gray strip by its pixels and add one log line when the note changes, as the corner list does (`corner list: ...`). It must not repeat in every frame.
11. **Which note for a lap without a path.** `lap->driver` isn't only for teammates: imported laps have one too. Decide by `laps_shown()` (`teamBest`, `teamOptimum`, `mateOptimum` give "needs the new version"). "finding the position" only if on track, not on pit road (`own.spot.valid && !own.spot.onPit`), or the title would say it in the pits all the time.
12. **`headingKnown` and a missing path.** `SidePosition::add()` returns an empty `Side` for a reference without a path, so the chevrons go too. That is what the spec wants ("without a reference heading only background and middle mark, dimmed").
13. **Layout files and older versions.** `layoutFromJson()` of an older app leaves out an unknown graph; nothing to do.
14. **Decision log**: no contradiction found. `CLAUDE.md` says that anything Move & resize shows without driving is made up by `clock_sec()`, which fits the spec.

## Edge cases for the builder

- Offset exactly 0.2 m, 3 m and beyond, NAN never; heading exactly 0.4, 2 and 12 degrees; heading and offset of 0.
- Bar and color when the offset is under 0.2 m: no bar, chevrons stay.
- Known position without a heading of the reference in this bin, and heading without a position.
- Chevrons: `half` smaller than `0.8 h` in a narrow panel at 300% makes the length formula shrink with the angle; limit it to `half`, keep at least one, and none may leave the strip, including its outline.
- Strip of 4 pixels: the 4 px upright line and the 2 px mark still have to fit; no geometry with zero size.
- Metric in the background: the strip looks the same as in front (as for the corner delta).
- Panel with only Reference Side: guides and title below the strip, no curve.
- Move & resize while driving shows real data; without driving the made-up one, also in VR.
- `General.reference_side_size` missing, of the wrong type, 99, 301, 150.5 (default 150, unlike the corner delta's 100).
- Opacity layer and rounded corners: draw inside the panel's layer.

---

# Phase 1: Position estimate and laps with heading (done, commit 38f2ecf)

**Gates then**: 5/5 ready, GO. Line numbers in this part are from commit 11103a2 (code identical to e687db7).

What came out differently (`implementation-notes-phase-1.html`): joins of an optimum are found by the jump in the path, not by `Lap::source`; the path is at the middle of each bin; `alignPath()` has a small diagonal for straight paths; `FakeSim` has `YawNorth` = 0 already; `side_tick()` runs right after `laps_tick()`; the file version is `SGL4`.

## Gates

| Gate | Status | Evidence |
| --- | --- | --- |
| Scope clarity | ready | The spec names every file and change. Three additions found here: `tests/smoke.ps1` (FakeSim needs `YawNorth` already in this phase, Risk 1), the project files `iron.vcxproj`, `iron.vcxproj.filters`, `tests/telemetry-tests.vcxproj`, and existing unit tests that must change (see Test strategy) |
| Pattern familiarity | ready | Read `LapTrace.h`, `ReferenceLap.h/.cpp`, `OptimumLap.h/.cpp`, `IbtFile.h/.cpp`, `Corners.cpp` (runtime half, `setReference()`), `localRowData()`, `sim-pc.sh/.ps1`, and the tests for laps, gears and optimums |
| Dependency awareness | ready | Consumers of each changed function and struct found with `rg`, listed below |
| Edge case coverage | ready | Spec's failure modes plus the list under Risks and Edge cases |
| Test strategy | ready | `tests/sim-pc.sh build`, `unit`, `side`, `smoke reference drivers corners`; suite pattern at `tests/telemetry_tests.cpp:8960-8965`. The recordings themselves were not checked |

## Key Patterns

- `ReferenceLap.cpp:26-143` `LapRecorder::add()`. `passedAt( place )` (line 53) interpolates between two samples. `m_at` is filled at lines 57-59, and for the new lap after the line at 95-97. At the line the finished lap is moved into `m_finished` (79-89) and the new trace is started. The path state has to go the same way: finish the old one, start the new one at the line.
- `ReferenceLap.cpp:168-360` file format. Header comment, `VALUES`, `MAX_FILE`, `lapWrite()`, `parseLap()` with `version >= n` conditions, an exact size check (318), and the gears read **from the end of the file** (338: `file[file.size() - LAP_BINS + i]`). If heading and path are appended after the gears, that expression must change. New: the magic's `'3'` at 203 and `version > 3` at 283.
- `ReferenceLap.cpp:456-466` `LapStore::read()`: the condition that drops files, already has `isOptimum( preset )`. The place for "an optimum without a path" and its log line.
- `OptimumLap.cpp:145-197` `improveOptimum()`: the first lap is copied whole (150-157); `faster[i]` says which lap a bin is from; returns at 183 when nothing changed. Align and take over the path (or empty it) only after that return, so a lap that wins nothing leaves the path alone.
- `OptimumLap.cpp:115-127` `joinedTrace()` copies whole `RowData`, so the heading comes along by itself.
- `LapTrace.h:100-116` `between()`: field by field, so a new `RowData` field is lost there unless added. Same for `parseLap()`, `lapWrite()` and the test's `sameRow()`.
- `Corners.cpp:270-294` `CornerBoard::setReference()`: how to notice another reference (version, track, car) and an optimum that improved in place (`lap->time` differs, version the same). Keeps no `Lap*`.
- `Corners.cpp:438-489` runtime half: static object, `corners_tick( status )`, `localRowData()` + `team_myLapPos()` + `ir_SessionTime`, session change through `ir_session`. Copy this shape for `side_tick()` / `side_now()`.
- `Corners.cpp:133-183` `DriveHistory::add()`: order of the checks (invalid, pit, same time, `droveOn()`), and a bounded number of pieces.
- `CornerDisplay.h:1-15`: head comment and style of a header-only pure file.
- `TeamTelemetry.cpp:675`: how an optional variable is read (`ir_Gear.isValid() && ...`). `ir_YawNorth` exists already (`iracing.h:172`, `iracing.cpp:143`).
- `IbtFile.cpp:109-128`: table of `Var`, `{ "Gear", false }` is the optional one. `lat` and `lon` there are `LatAccel` and `LongAccel`, not the position.
- `tests/telemetry_tests.cpp:4127-4257`: `printIncidents()` reads extra variables per row in the test tool, `listIbt()` is the `--ibt` mode, dispatched in `wmain()` at 8923-8926. `--side` goes next to them.
- `tests/telemetry_tests.cpp:1713-1756` `TestDrive` (drives a `LapRecorder`), `2137-2230` `TestIbt` (writes a small .ibt), `2862` `pieceLap()`, `2703` `oldLapBytes()` (SGL1 and SGL2; there is no writer for SGL3 yet, the new suite needs one).

## Dependencies

- `Rows.h:33` `RowData` — used by nearly everything. A new last field with default `NAN` breaks no caller. `SessionLog.cpp` writes named fields, so `.sgsession` files stay as they are. `encodePacket()` also writes named fields (the heading in packets is phase 3).
- `LapTrace.h` `between()` — consumed by → `LapTrace::add()` only, which is used by `LapRecorder` and `Peer::trace` (`TeamTelemetry.cpp:302`).
- `ReferenceLap.h` `LapRecorder` — consumed by → `laps_tick()` (`ReferenceLap.cpp:763`), `ibtReadLaps()` (`IbtFile.cpp:134`), `Peer::recorder` (`TeamTelemetry.h:41`, `TeamTelemetry.cpp:304`), tests. Teammates' samples have no heading until phase 3, so their paths are empty.
- `ReferenceLap.h` `Lap` — copied by value in `LapStore::offer()`, `offerTeam()`, `save()`, `LapImport`, `garage61ReadLap()` (`Garage61File.cpp:208`, builds a `Lap` without the recorder: its path stays empty). A path adds 64 KB per lap.
- `lapWrite()` / `lapRead()` — consumed by → `LapStore`, `lapSaveTo()`, tests. The smoke test writes `SGL1`/`SGL2` itself (`tests/smoke.ps1:918-934`), which must stay readable.
- `OptimumLap.h` `improveOptimum()` — consumed by → `LapStore::improve()` (`ReferenceLap.cpp:532`) and `offerTeam()` (597), tests.
- `IbtFile.h` `ibtReadLaps()` — consumed by → `LapImport.cpp:11` as `decltype( &ibtReadLaps )`, and line 36 puts `garage61ReadLap` in the same pointer. So **don't change its signature, add a default argument or an overload** (`&` becomes ambiguous or the types differ). Give the reader of all rows its own name, or share an internal function.
- `main.cpp:805-807` — `laps_tick`, `corners_tick`, `sessions_tick`. `side_tick( status )` goes after 805.
- `localRowData()` — consumed by → `laps_tick`, `corners_tick`, `sessions_tick`, `sendPacket`, `OverlaySlipAngleFrontRear.h:603`, `OverlayCornerList.h:60`, `OverlayCornerMarker.h:102`. Only a field is added.
- `tests/sim-pc.sh` — consumed by → `tests/check.sh` (list at line 9, needs no change), `installer/release.sh`, and the stand-in in `tests/check-test.sh`.

## Conventions

- **Naming**: files `PascalCase.h/.cpp`; runtime functions `module_verb()`; members `m_name`; file statics `g_name`; constants `UPPER_CASE`; variables of the overlays' logic in camelCase.
- **Style**: spaces inside parentheses, braces on their own line, no braces for a single statement, comments only for why. `#pragma once`. No abstraction for one use.
- **Imports**: relative quotes; system headers first.
- **Compiler**: C++14 except `Garage61File.cpp`. `ReferenceLap.h` says "Main thread only", `IbtFile` can run on any thread, so whatever `LapRecorder` calls may use no shared state.
- **Error handling**: `bool` returns, output left alone on failure, one `printf( "laps: ..." )` line in the log.
- **Files**: change the version in the magic with the layout, exact size check, every float finite, `saveFile()` for writing.
- **Project files**: no globbing. `SidePosition.h` (and a `.cpp`) go in `iron.vcxproj` (near 174 and 208), `iron.vcxproj.filters` (near 24 and 73) and `tests/telemetry-tests.vcxproj`.
- **Testing**: `CHECK()` in `tests/telemetry_tests.cpp`; a suite saves `g_failures` before it and prints `suite <name>: ok`. The acceptance check greps `suite side-estimate: ok` and `suite side-laps: ok`.
- **Git**: worktree and branch `ideation/reference-side` only. `CLAUDE.md` in the same commit (sections "Reference laps", "Import from .ibt files", the list of `sim-pc.sh` commands).

## Test strategy

- Loop: `tests/sim-pc.sh unit`. Then `tests/sim-pc.sh build`, `side`, and `smoke reference drivers corners`.
- `sim-pc.sh`: add `side` to the usage texts (lines 3 and 13) and to the case without arguments (line 18). `sim-pc.ps1`: `ValidateSet` (line 4) and the `switch` (241). The script's own last line is `PASS: side ` (266), after the tool's `PASS: side, 5 pairs, ...`; the acceptance grep is on `^PASS: side, `, so both can stay.
- Existing tests that needed changes: `test_lap_files`, `test_gear_files`, `test_preset_files`, `sameRow()`, `test_optimum_files`, `TestIbt`.

## Risks

1. **The smoke case `reference` breaks without `YawNorth` in `FakeSim`.** Done in phase 1 (constant 0). `SidePlan` stayed in phase 2.
2. **`alignPath()` is singular on a straight path.** `FakeSim` with a constant heading drives exactly such laps. Solved with a small diagonal.
3. **Half a bin.** `m_at[i]` is when the car passed the *start* of bin i, but the path is at the bin's *center*.
4. **Direction at the joins of an optimum.** Central differences across a join with a sideways jump give a wrong direction.
5. **All or nothing, in the file too.** Zeros, never NAN, for heading and path of a lap without a path, and of bins without a value.
6. **A NAN heading must not make a row unusable** in `IbtFile.cpp`: the lap stays, without a path.
7. **An optimum can lose its path for good.** Once a lap without a path wins a corner, the path is empty until the app starts again and drops the file. That is what the spec says; don't add a repair.
8. **An improved optimum keeps `laps_version()`.** `side_tick()` must also compare the lap's time. The pointer from `laps_reference()` is only good until the next `laps_tick()`, so copy the path, and only on a change.
9. **`side` depends on the recordings** on the Sim PC. A missing one is a failure, never skipped.
10. **100 s for `side`.** Read each recording once although it is used in several cases, then run cases in threads. Only the main thread should print.
11. **Marks and times in the tool.** Imported laps are `Unknown`, which `improveOptimum()` refuses; the tool marks copies as `Clean` and must keep `at` ascending and within `time` when it changes times.
12. **Decision log**: no contradiction found. The code has no live latitude or longitude, and `YawNorth` is live.

## Edge cases of phase 1

- Same `SessionTime` twice; time that goes back; a gap over 0.25 s; the first sample after the line; a sample exactly on the line (`makeLapPos()` gives just under 1).
- Heading over +-pi in `between()`, in the path and in the heading difference in degrees; NAN on one side stays NAN.
- A heading missing in one sample only: before, at and right after the line. It empties the path of the lap or laps that contain it, not of later ones.
- Pit road, leaving the car, another track or car, a new session, iRacing closed.
- No reference; a reference without a path; a reference that gets a path later.
- Active Reset below 5 m/s, to a spot never driven, and to one whose run had no known offset. History limited to an hour.
- Standing still: no direction, no measurement, no division by zero.
- Teammates at 20 Hz with gaps: several bins between two samples.
- An optimum of an older version is dropped with one log line, also when `setSession()` reads the session's files; best and saved laps without a path stay.
