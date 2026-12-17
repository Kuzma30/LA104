# 69_dmm: multimeter for the DS203 (LA104 OS)

`dmm.elf` at 0x08020000 (22 KB; its translation at 0x08025800, 2 KB). The
region is shared with the FPGA tester (0x08022000): switching between the two
flashes the one started; `minical.elf` keeps 0x0801C000..0x0801FFFF.

- **Inputs**: CH A, CH B analog (the probes of the oscilloscope, the
  calibration of `MINICAL.CFG`, probe x1 / x10), CH C, CH D digital.
- **Functions**: DC V (mean), AC V (RMS of the AC part), True RMS, Vpp,
  frequency, period, duty. All values of the input are shown in a table
  under the reading.
- **A reading**: one capture of 4096 samples (the first 200 skipped). The
  sample rate is searched from 72 MS/s down before the first reading and when
  the signal changes (the first rate with 3 rising edges: no aliasing), then
  it follows the signal (16..64 samples per period, the duty 8 times more; a
  capture of at most 0.27 s from 20 Hz, 0.68 s below). Mean and RMS over the
  whole periods between the first and the last edge; no edges (DC): 0.27 s.
- **Auto range**: V/div and the position follow the signal (the mean in the
  middle of the scale, as 67_freq); a clipped capture while the range still
  goes up gives no reading; clipped at 10 V/div (or a fixed range): OL.
- **Resolution**: volts with 4 digits of the full scale of the range (5
  divisions): 1 mV at 1 V/div; the frequency with the digits the edges
  resolve (1/20 sample analog, 1/2 sample digital, over the whole periods).
- **Hold** (F1), **Rel** (item: Right the reference, Left off), min / max /
  mean of the readings (F3 clears them and the trend).
- **Trend / log**: a point every step (0.5..60 s), 2000 points (full: the
  older half dropped), F4 `DMMnnn.CSV` (`t_s;A_DC_V`, `_rel` with Rel).
- **Trend off** (item): the trend hidden, the reading in digits twice as
  high over the whole width, the statistics and the table in rows under it;
  the log goes on (F4).
- **Settings**: `DMM.CFG` (magic `DMM1`), written at the exit when changed.
- **Language**: `LANG/UK/DMM.TXT` (common/lang.h).
- **Web page** (app 5, `system/web/dmm`): `DMM::Get / Set(id, v)` (0 source, 1
  function, 2 range -1 auto, 3 AC, 4 probe x10, 5 rel, 6 log step, 7 hold;
  read only 8 points, 9 range now, 10 readings, 11 log t0, 12 reference
  (float bits), 13 rate, 14 trend shown), `DMM::Meas()` (16 floats), `DMM::Read(from, n)`,
  `DMM::Clear()`.

DC and AC are shown as symbols (the font of the OS has none: own glyphs 16 x
14 as two characters "\x01\x02" DC, "\x03\x04" AC in the texts, `PrintX`;
large over the unit of the reading, AC over DC for true RMS), on the web page
as U+2393 and U+223F.

Screen without flicker: nothing is cleared before it is drawn again; a text
field is printed with its background and only when it changed, the big
digits redraw the changed digits (all segments, the off ones in black), the
trend is written column by column into the LCD (`LCD::BufferWrite`). The
renderer counts it (`FLICKER=1`: pixels written with two colors in one
reading: 85..410, before 4900).

Keys: Up / Down item, Left / Right change, F1 hold, F3 clear, F4 CSV, F2 exit.

Build: `./build_ds203.sh` -> `build/69dmm3.elf` (copy as `dmm.elf`).
Tests: `g++ -O2 -o /tmp/t test/test_dmm.cpp && /tmp/t` (the numbers of a
capture on synthetic signals). Renderer of the screen on the PC:
`test/render/build.sh`, `./host <disk dir> <script> <out prefix>` (the BIOS
on the PC: the glyphs of the OS, synthetic signals, keys from a script; the
figures s133, s134 of the manual).
