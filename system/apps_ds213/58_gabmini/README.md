# gabmini (miniosc.elf): oscilloscope + generator for the DS203 / DS213

Keys: F1 run / stop, F2 back, F3 automatic setup (oscilloscope tabs), F4 enter.
F2 on the Input menu: the full screen (T-Y, FFT, X-Y); F2 held for a second:
exit, from any window. A short F2 on the tool bar does nothing (it used to
close the application).

## Full screen

F2 (short) with the focus on an item of the Input menu hides the toolbar, the
menu and the references and draws the signal on the whole screen: it is not
a scaled picture, the columns are the samples (one pixel per sample, 320
columns: the 10 divisions of 30 and a part) and the 240 rows are 8 divisions
of 30. The cursors, the trigger mark, the math and the decoded data are in it.
The active channel (CH1 / CH2 that is on; the channel of the focused item at
the start) with its V/div and the time per division are in the top left
corner (the picture does not write over it, so it does not flicker), STOP /
TRIG in the top right one. The markers of the 0 V levels of the channels,
of the math and of the trigger level (as the references left of the graph
in the menus) are in the first columns of the picture, the trigger position
is the triangle at the top.

| Key | |
|---|---|
| F1 | run / stop, as always |
| F3 | automatic setup, as in the menus |
| F4 | the other channel that is on (FFT: the spectrum of the other channel) |
| `-` / `+` | time per division, shorter / longer |
| `<` / `>` | V/div of the active channel, smaller / larger |
| F2 | back to the menu (the same item is focused) |
| F2 held for 1 s | exit the application (from the menus as well) |

Whether F2 is still held is read from the key mask of the OS (its timer
interrupt scans the keys), not from the timing of the key repeats: the long
press works also when the program is busy (FFT, slow time bases), and two
short presses are two presses. The repeats of a held F2 are ignored.

FFT and X-Y have the full screen as well: FFT on 320 x 240 (32 columns per
division, the frequency per division at the bottom), X-Y in a square of
240 x 240 with the label of the channel. (Before, F2 on the Input menu
with FFT or X-Y on moved the focus from the menu to the tool bar.) The
persistence history of T-Y (the phosphor) is kept for 300 x 200 and is off
in the full screen.

## Slow time bases: no old samples with new settings

A new time base, V/div or position while the acquisition runs clears the
picture: the stored samples were taken with the old settings (stopped,
they are converted to the new ones). Auto without a trigger shows the
buffer before the FPGA filled it; the write pointer of the FPGA is not
reset by a restart, so the old reading from address 0 mixed new samples
with older ones, also with samples of the previous time base or V/div. At
time bases of 500 us/div and slower the restart reads the FIFO up to the
write pointer (status Empty), the reading starts with the first new sample,
and a copy stops where the FPGA is (Empty in the status of the word): the
screen is drawn from the left as the samples come, the rest of the screen
keeps the previous sweep only when it was taken with the same settings.

## Oscilloscope tabs

- **Input**: channels, time base (up to 1 s/div), window, trigger (F3 on
  the trigger item changes its source), Buf: Full (4096 samples), Scr (one
  screen, frames come much faster at slow time bases) or Peak (peak
  detection, see below). Trigger modes:
  Auto (triggered, without a trigger the screen is updated anyway after a
  timeout), Norm (only triggered), Single (one capture, then stop), Scan
  (no trigger; at 50 ms/div and slower a roll display), None (no trigger
  condition, every full buffer is shown: free running). Norm / Single show
  TRIG (green) or WAIT (yellow) at the top right of the graph. Channel list (Enter on CH1 /
  CH2): coupling, V/div, probe, position, Beam (trace width 1..3 px, like
  the focus of an analog scope), color.
- **Peak detection** (Input, Buf:Peak; needs FPGA 2.68, 5 us/div and
  slower): the ADC samples at 36 MHz (100 ms/div 18 MHz, 200 ms 9 MHz,
  500 ms 3.6 MHz, 1 s 1.8 MHz) and the FPGA keeps the minimum and the maximum of
  every period of the time base. CH1 / CH2 are drawn as the band between
  them, so spikes and glitches shorter than a sample are seen, and noise
  shows its real width. 2048 samples per capture. Vmax / Vmin / Vpp come
  from the ends of the bands, the other measurements, cursors, FFT and CSV
  use the middle of the band. CH3 / CH4 are not captured in this mode. The
  pulse triggers count the fast samples (32 bit times in the FPGA). "Buf:Pk*":
  selected but not possible here (faster time base, roll mode of Scan,
  older FPGA), the buffer is Full then.
- **V/div and position while stopped**: a new V/div or position of CH1 /
  CH2 shows the stored samples at that V/div and position (the ADC values
  are converted with the calibration of both settings): the trace grows,
  shrinks and moves as it would with a new capture; values outside the
  range stored by the capture stay at its limits.
- **Time base while stopped** (F1 stop, Single): a new time base shows
  the stored samples at that time base (horizontal zoom around the trigger
  position): faster stretches them (CH1 / CH2 interpolated), slower
  compresses them (the part outside the stored samples stays empty). The
  cursors, measurements, FFT, CSV and the decoded frames follow; the
  decoders keep the rate the samples were taken at. The next capture uses
  the new time base.
- **Cursor**: X1 / X2 / Y1 / Y2, dX and dY. Units follow the time base
  (ns, us, ms, s). Y1 / Y2 in mode A follow the signal at X1 / X2.
- **Disp**: T-Y or X-Y (Lissajous), Dots / Lines / Fill (the area between
  the trace and its 0 V level), averaging, Persist No / Yes / Phosph, grid.
- **Decode**: UART, SPI, I2C, CAN, LIN, 1-Wire, WS2812, NEC, PS/2, pulses,
  pulse counter, quadrature encoder (FPGA), USB ... With Counter and with
  Encoder on the hardware counter the item List becomes Reset (the counted
  value back to 0).
- **Encoder** (common/quadrev.h): the steps per revolution from the positions
  of the Z that were seen, a short Z missed at a slow sampling is found from
  a distance of 2, 3 .. revolutions (`P4000*`), standing / rocking at the
  index and noise on Z are ignored, `P..?` until two revolutions agree; the
  position in the revolution is the position since Z modulo the revolution.
  Duty of A and B and phase of B against A: medians over the periods of the
  buffer (pauses, uneven speed). Format is hidden, the info has 6 lines.
- **Encoder, Z mode Gate / Gate cont.** (FPGA 2.69, as the gated counters of
  logic.elf with LAFPGA 9.06): a short pulse on Z starts a window, the next
  one stops it (Gate cont.: every pulse stops a window and starts the next
  one). The FPGA keeps the window between the last two pulses: the signed
  steps (the net movement also when the shaft turned back), the errors and
  the samples; miniosc reads it every 20 ms. Info: total, `W` steps of the
  last window, `t` its time, `N` windows (`*`: some lost, two pulses within
  20 ms), `o` the open window, `AB!` errors of the last window (a faster
  time base is needed). List: the last 32 windows (number, steps, time,
  errors) and the open one; < clears (also the total), > writes
  GATEnnn.CSV (window, steps_x4, seconds, errors). Counted at the sample
  rate of the time base; the time of a window is right when the time base
  was not changed in it. FPGA 2.68 or older: `FPGA2.69` in the info.
- **USB decoder** (low speed 1.5 Mbit/s, full speed 12 Mbit/s, after the
  USB analyzer of Petteri Aimonen for the DSO Quad,
  github.com/PetteriAimonen/dso-quad-usb-analyzer; there the FPGA decoded
  the packets, here the decoder works on the captured samples, the code is
  shared with the logic analyzer: `../common/usbdecode.h`). D+ on CH3, D- on
  CH4 by default (any two inputs; CH1 / CH2 get the automatic threshold).
  Setup: Speed Auto (the idle state and the length of the bits) / Full /
  Low. Shown: the PID (the box covers SYNC and PID), address.endpoint of
  tokens (`A5.1`), frame number of SOF (`F1234`), data bytes, CRC5 / CRC16
  (`CRC!` when wrong), handshakes; the 8 bytes after SETUP as the request
  (`IN std dev`, `GET_DESCRIPTOR`, `DEVICE 0`, `I:0409`, `L:18`), reset (SE0
  of 2.5 us or more), keep-alive / lone EOP, errors (bad SYNC, bit
  stuffing, wrong length, incomplete byte, no EOP, `D+/D-?` when the lines
  look swapped). Info: the bit rate and FS / LS. At least 3 samples per
  bit: full speed needs 36 or 72 MS/s (200 ns/div = 72 MS/s, 6 samples per
  bit), low speed 6 MS/s or more (12 .. 24 MS/s is better, its edges are
  slow); 4096 samples at 72 MS/s are 57 us (about 80 bytes of full speed
  traffic). Connect the inputs with short ground leads; C / D take at most
  5 V, USB lines are 3.3 V.
- **Meas**: four automatic measurements and statistics.
  Up / Down selects M1..M4 or Stat, Left / Right the type, F4 the source.
  Types: Vpp, Vmax, Vmin, Vavg, Vrms (CH1 / CH2), Freq, Period, Duty,
  Wid+ / Wid- (also CH3 / CH4), Rise / Fall (10..90 %), Delay and Phase
  (CH1 -> CH2), FreqHW (edge counters of the FPGA 2.66+: CH3 / CH4 exact up
  to 6 MHz, CH1 / CH2 up to half the sampling rate; whole periods between
  two edges in 1 s or more, 3 s below 4 Hz). The values
  come from the whole sample buffer. Stat: Left / Right on / off, F4
  reset; shows count, min, max, mean of the selected measurement.
- **Tools**:
  - FFT: spectrum of CH1 or CH2 (1024 samples from the screen start, 256
    with Buf:Scr; Hann window, bins to fs/2, 10 dB grid, 0 dB = full scale
    sine), peak frequency and level interpolated between the bins, the bin
    width ("bin") shown. Harmonics H2..H9 of the peak: numbers above their
    bars, list with the level relative to the fundamental (dBc) and the THD
    (floor about 0.2 %, quantization of the 8 bit ADC). Cursors X1 / X2 of
    the Cursor tab are frequency lines: frequency and level of each, the
    difference (Hz, dB) on the graph and in the Cursor tab
  - R1..R4: one reference per channel (CH1..CH4), darker color of the
    channel; F4 stores the whole buffer (4096 samples), Left / Right shows /
    hides it. Analog raw ADC with the scale in volts (shown at the V/div and
    position of the channel now, scaled in time at another time base),
    digital one bit per sample drawn as a logic trace; 9 KB RAM in all;
    operands of Math
  - Save: Left / Right CSV / BMP, F4 saves
  - Save CSV (WAVnnn.CSV: sample, CH1 V, CH2 V, CH3, CH4) and Save BMP
    (SCRnnn.BMP, the screen, 16 bit) on the disk of the device
  - Zero cal: zero of CH1 and CH2 for every V/div. Disconnect the probes
    (or short them to ground), F4, F4 again to confirm. For each range the
    ADC value of 0 V is measured at three positions (DC coupling, mean of
    60 ms); the result is stored in MINICAL.CFG and loaded at start, the
    gains in the file stay. Afterwards the channel markers on the left show
    the real 0 V and the voltages (cursors, measurements, math, CSV) are
    relative to it. Zero and gain of every range can be edited by hand
    with the separate application 65_minical (same file).

## Generator

Tabs Wave (waveform, frequency, amplitude, offset / level, duty), Mod
(AM, FM, sweep), Edit (custom wave: Copy CH1 = one period of the captured
CH1, Normalize, Invert, Edit point by point, Save / Load of the custom wave
in GENWAVE.DAT on the disk, the label shows the result), PID.

F3 automatic setup: V/div and position of CH1 / CH2 (the signal takes 4..6
divisions in the middle), time base for 2.5..6 periods, rising edge
trigger in the middle of the larger signal (Auto). It measures with the
whole buffer of single samples whatever Buf is (Buf:Scr gave a screen of
samples, less than a period of a slow signal; Buf:Peak pairs); signals
down to about 2 Hz, below 20 Hz a few seconds.

Settings are kept in MINIOSC.CFG (format 8; formats 6 and 7 load, older
files are ignored once).

## Web page

On the DS203 (OS of patch 0101 or newer) miniosc.elf opens the WebUSB link
of the OS at its start (`source/OscWeb.cpp`). The web page (`system/web`,
page `osc/`, `http://localhost:8203/`) is the bench oscilloscope page of
webusb.elf (page v4) with all its tools; its settings (inputs, time base,
trigger, run / stop, Buf Peak, the generator) go into the settings of
miniosc, so the screen of the device shows the signals and the menus as
set by the page, and the page reads the samples of the acquisitions of
miniosc. What is changed with the keys of the device comes to the page
within a second. The USB disk of SYS is away while miniosc.elf runs and
comes back at its exit.

## Build

`./build_ds203.sh` (or `build_ds213.sh`), needs `arm-none-eabi-gcc` and
`system/os_library/build/libbios_ds203.so`. Memory on the DS203
(`source/app_ds203.lds`), needs the STM32F103VE (512 KB flash, 64 KB RAM) of
HW 2.6x / 2.7x:
- **Math** (after gabonator/DS203): operator of three operands A, B, C:
  A, A+B+C, A-B+C, B-A+C, A*B+C, A*B*C, A/B+C, min(A,B)+C, max(A,B)+C,
  A>B+C, A<B+C (1 V when true), F(A)+C, F(A)/B+C; operands CH1, CH2,
  R1..R4, the constant K (volts, F4 changes the step 0.01 / 0.1 / 1 V);
  V/d scale. F(A): FIR filter from FILTER.TXT (# comments, the count
  1..255, then the coefficients -128..127 with decimals, newest sample
  first, not normalized; F4 on "FIR F4" loads it, a sample derivation
  filter 1, -1 is written when missing). Coefficients Q8, the ring of raw
  samples in .bss_hi.
- **Mask** (after gabonator/DS203): pass / fail test of CH1 or CH2 against
  an envelope (low / high per screen column, 0..255 graph units, .bss_hi).
  Reset (F4: the trace now), Coll (collect: every capture widens it),
  Exp (+-1 unit), Blur (widest / narrowest of the neighbours), Action
  None / Beep / Beep+Stop / Stop, Show, Pass / Fail counters (F4 clears).
  Every complete capture is tested (MainWnd), not in roll mode and not in
  the full screen (300 columns).

- code at 0x08040000, 144 KB (then 16 KB for the translation), above the factory data at 0x0802C000..0x0803FFFF
  (FPGA bitstream, calibration; the loader refuses to write there)
- RAM 0x20004400, 0x6200 bytes, the stack of the OS below it
- the sample buffer (12 KB) in the section `.bss_hi` at 0x2000C000, RAM the OS
  does not use (it ends at 0x2000B800); the loader zeroes it like `.bss`

## Language

`LANG.CFG` with `UK` on the disk and `LANG/UK/OSC.TXT`: Ukrainian texts (see
`../lang/README.md`; needs the OS with UTF-8 text). All texts drawn through
`UI::Print` / `UI::Printf` (Framework/UiText.h) and the labels of the OS
controls (gui/Controls.h, `GUI_TEXT`) are translated as whole strings.
Values keep the international units; protocol names and decoded frames stay
as they are. Flash: the program up to 144 KB at 0x08040000, the compiled
translation 16 KB at 0x08064000.

## Trigger

The edge trigger of the FPGA has a hysteresis of 12 ADC steps (about half a
division at 25 steps / div): the level must be at least that far from the
top and the bottom of the signal, otherwise the trigger fires anywhere on
the flat part and the trace moves. After a triggered capture the crossing of
the level nearest to the trigger position (at most 24 samples away) is moved
to the trigger position, so the trace does not jitter at the fastest time
bases (the FPGA mark moves by some samples at 72 MS/s).

## Battery

An icon left of the first item of the toolbar shows the battery, read every
5 s: 4 segments from 3.40 V (empty, a red line) to 4.10 V (full); green 3-4
segments, yellow 2, red 0-1. The voltage comes from PC2 (divider 1:2) with
ADC1, channel 12, against the internal reference 1.20 V (common/battery.h); the SYS attribute
V_BATTERY gives nothing under this OS. The System tab shows the voltage.
The reference is calibrated on one device (1.224 V: 4.12 V measured, 4.04 V
shown with 1.20 V). Above 4.35 V the node is fed by the charger (USB): the
icon is full and cyan with a plug, the System tab shows "4.6V USB".

## System

Tab `System` (after Mask; Stack: the stack never used since the start,
main.cpp fills the RAM between .got and the stack with a pattern; `common/system.h`, the logic analyzer uses the
same settings):

- Language: EN or a directory of `LANG/` (`LANG.CFG`); the texts change at
  once (the acquisition starts again)
- Bright: `SYS` (the level the SYS set at power up) or 10..100 % of the
  backlight
- Volume: Off or 10..100 % of the beeper (a test beep at a change)
- Sleep: Off, 1, 2, 5, 10, 30 minutes (default 5): when no key was pressed
  and no signal was seen for that time, the backlight is switched off; any
  key switches it on again and does nothing else. A signal is CH1 / CH2 (on)
  varying by more than half a division or CH3 / CH4 (on) changing (checked
  every acquisition and every 2 s); the acquisition, the generator and the
  PID keep running.

Bright, Volume and Sleep are kept in `SYSTEM.CFG` (`sleep=5`, `bright=60`,
`volume=50`).
