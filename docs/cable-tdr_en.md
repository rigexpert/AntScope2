# Cable TDR in AntScope2

The **Cable TDR** tab shows what happens along a cable: where it ends, whether the end is open,
shorted or loaded, where joints and faults are, and what the velocity factor (VF) of the cable is.
The calculation is the one of the Cable TDR screen of AntScope for Android and iOS: on the same
sweeps the three programs give the same result.

## The tab

- The tab is right after Smith. **F1–F7** switch to the visible tabs in turn, so Cable TDR is
  usually **F7**.
- While the tab is open, the right column shows the Cable TDR panel instead of the frequencies,
  Single / Continuous, presets and the measurements table. Export, Import and Data from AA are off;
  Print prints the TDR chart.
- A TDR measurement **does not change** the range, the points and the measurements table of the
  SWR tabs. A continuous SWR sweep stops when Cable TDR is opened; a TDR measurement stops when the
  tab is left.
- The old **TDR** tab is hidden. To bring it back: close AntScope2, set `fl_TDRv1_off=false` in the
  `[General]` section of `%LOCALAPPDATA%\AntScope2\AntScope2.ini`, start it again.

## What to set

| Field | Meaning |
|---|---|
| **Length** | Approximate physical length of the cable (m or ft, as in Settings). It chooses the frequency grid: a distance range of 1.25 × length, at least length + 3 m. |
| **unknown** | The length is not known: a coarse pass looks for the end over the longest range of the analyzer, then a fine pass is made for the length found. The length found is put into the field, so the next measurement can be fine at once. |
| **Cable** | “own” (Z0 50 Ω, VF entered or found), four ideal cables 50 / 75 / 25 / 37.5 Ω, then the cables of the list in Settings (Z0 and VF are filled in). |
| **VF** | Velocity factor. All distances depend on it. |
| **Quality** | Fast — up to 256 points, Normal — up to 512, Fine — up to 1000. More points take longer. |

The **Plan** line shows the distance range, the resolution, the number of points and the
approximate time before measuring (the time per point is learned for each analyzer model). When
the analyzer cannot give more points in its frequency band, the plan says so (“Resolution is
limited by the analyzer frequency” or “As in Fast mode…”): a higher quality adds nothing then. For
a very short cable on a narrow-band analyzer the plan extends the range to keep at least 16 points.

The resolution depends on the frequency band of the analyzer, not on the quality: the higher its
upper frequency, the closer the events it can tell apart.

## Measuring

**Measure** (or **F9**). While measuring the button turns into **Stop**, with the points received
and the time left below it; the previous result is drawn in grey until the new one appears.

A measurement is a sweep for the plan and a short measurement at the lowest frequency of the
analyzer (100 kHz) that refines the level at zero frequency. For a cable that turns out not to be
50 Ω the program repeats the sweep with a longer range (2.2 × length) by itself, so that the echo
of the end does not fall onto the cable.

## Result

| End type | Meaning |
|---|---|
| **OPEN** | open end: the step response jumps up |
| **SHORT** | shorted end: the step jumps down |
| **load** | weak steady reflection: a resistive load other than 50 Ω |
| **complex: C, L or antenna** | the level after the end is not steady, or the cable resonates: a capacitance, an inductance, an antenna |

- **Cable end / Reflection** — distance (with the VF entered), type, Γ (the step of the step
  response: +1 open, −1 short) and the length **in air** (distance / VF). “Cable end” is shown for
  OPEN and SHORT, “Reflection” for the others.
- **Earlier reflection** — a clear change of the level before the end: a joint, a connector, a
  fault, the feed point of an antenna.
- **“The end is closer than … m”** — the cable is shorter than the analyzer resolves at this range.
- **“No clear reflection”** — the end is matched (a 50 Ω load) or the loss is too high.

**Distances are measured from the analyzer connector.** OSL calibration is not applied on this tab
(as in AntScope for Android and iOS): an adapter or a jumper between the analyzer and the cable is
part of the length measured.

## Chart

- **Impulse response** (blue) — the reflection at each point; **step response** (green) — the
  reflection accumulated, from −1 to +1; **|Z|** (red, right axis) — the impedance along the cable,
  up to 6 × Z0.
- The cable end is marked with a red dashed line, an earlier reflection with an orange one.
- Without a result the chart is empty, with its axes over the planned range.

**Cursor:** click or drag on the chart with the left button; ← / → move it by one point, with
Shift by 10. Below the chart: distance, length in air, time, impulse and step response and |Z| at
the cursor. After a measurement the cursor is at the cable end.

**Zoom:** mouse wheel — on the distance axis around the mouse pointer; double click — the whole
range.

## Find VF

A cable of known length with an **open or shorted** end (OPEN / SHORT) is needed.

1. Measure the cable.
2. Find VF → enter its real length.
3. Apply: the cable becomes “own” with the new VF, and the same sweep is recalculated without
   measuring again.

## Comparison

**Keep** puts the current sweep aside: it stays on the chart as a dashed step response (purple,
orange, teal — up to three). This compares “before / after” a repair, two cables, or one cable from
both ends. The kept sweeps are recalculated with the current VF and cut at the range of the current
result. A fourth one replaces the oldest. **Clear** removes them all.

## Files

**Save** writes the sweep as `.asd` (`TDR-yyyyMMdd-hhmmss.asd`). Such a file opens:

- here, on the Cable TDR tab, with the same result;
- in AntScope for Android and iOS;
- on the SWR tabs of AntScope2 — as an ordinary measurement.

**Open** opens an `.asd` from AntScope2, Android or iOS. Without a result the file becomes the
result (with the VF saved in it). With a result the program asks whether to show the file as the
result or to add it to the comparison.

## Printing

**Print** (in the bottom row of buttons) opens the usual print window with the TDR chart: the
curves, |Z| on the right axis, the kept sweeps, the same distance range as on the screen. The result
goes into the comment under the chart (it can be edited). From there: print, PDF or PNG.

## Good to know

- **The reference plane is the analyzer connector**; OSL calibration is not taken into account.
- **|Z| is always calculated against the 50 Ω of the analyzer.** The system impedance of Settings
  does not affect this tab (on the old TDR tab it changed only the |Z| curve, which was then wrong
  for a cable other than 50 Ω).
- **An “own” cable is taken as 50 Ω.** For a cable of another Z0 choose it from the list or the
  ideal cable of that Z0: the measurement then takes one pass and the |Z| axis is wider. Otherwise
  the program still finds the mismatch and repeats the sweep — the distances are the same.
- **Short cables on narrow-band analyzers** have a limited resolution: events closer than a few tens
  of centimetres merge.
- The settings of the tab are kept in `AntScope2.ini`, section `[CableTdr]`.
