# 66_logic: logic analyzer for the DS203 (LA104 OS)

Four channels with run length capture in the FPGA, after the logic analyzer
of Petteri Aimonen (essentialscrap.com/dsoquad/logic.html), which sampled in
software at 500 kHz. Here the FPGA writes a word only when a channel
changes, at the sample rate of the time base up to **72 MS/s**:

- 4095 changes per capture; a quiet line takes no space (one word covers
  up to 16384 samples, longer runs take more words)
- A and B (the ADC against a threshold) at 72 MS/s (LAFPGA 9.07): the ADC
  (AD9288-40, at most 40 MS/s per converter) runs at 36 MS/s. A and B on:
  36 MS/s each and the mean between two samples (an edge to 1/72 us, a
  pulse below about 30 ns can be missed). Only A or only B on, the trigger
  not on the other one: both converters on this input in turn, 72 MS/s
  (the analog switches U5 / U16 of the scope). The analog bandwidth is
  about 8 MHz. An older image captures only C and D at 72 MS/s: the item
  `ABCD` offers only CD, C, D, the setting comes back at the lower rates
- C and D are delayed by the latency of the ADC (9.07, 5 samples at 36 MS/s
  and below), so edges of A / B and C / D have the same time
- **channels on** (item `ABCD`, FPGA image 9.02): 1 to 4 channels; a
  channel that is off takes no words, so all 4095 words hold the changes
  of the channels that are on (with 1 channel of 4 equally busy ones about
  4 times the time)
- channels **A, B**: the analog inputs against a threshold (hysteresis about
  0.1 V), **C, D**: the digital inputs
- trigger on a rising or falling edge of any channel, or none; pretrigger
  10 .. 90 % of the words; the trigger is accepted when the pretrigger
  words are written or after 0.2 s (quiet lines)
- single or repeated capture, stop at any time (the words up to then)
- zoom down to 8 columns per sample, scroll, cursors X1 / X2 with dX and
  1/dX (after every capture X1 is on the first edge, X2 on the last one:
  dX is the length of the activity; F3 on Zoom or F4 on X1 / X2 shows just
  that part), jump to the next edge; **the data between X1 and X2 stretched to
  the whole screen** (any zoom factor, not only powers of 2)
- **VCD** files (GTKWave, PulseView: `LA000.VCD` ..) and screenshots
  (`LA000.BMP` ..)
- **protocol decoders** (as in the oscilloscope): UART, LIN, I2C, SPI,
  1-Wire, CAN, WS2812, NEC IR, PS/2, pulse width, edge counter, quadrature
  encoder, USB (low / full speed) on any lanes; the frames under the waveform, a list of them, CSV
  files (`LA000.CSV` ..)
- **generator** on the Wave Out connector (3.3 V logic): single pulse of a
  set width (a reset), square wave, burst of pulses, test signals for the
  decoders (UART, LIN, CAN, 1-Wire, NEC IR, WS2812, pulses), also fired with
  every capture
- **protocol trigger**: a condition on the decoded frames (value / mask,
  I2C write or read address, SPI command, CAN ID, error, NACK, pulse
  width ...), followed by a value, n-th occurrence; captures again until
  it matches

## Files

- `66logic3.elf` (build: `./build_ds203.sh`)
- `LAFPGA.BIN`, the FPGA image (`tools/fpga/ds203_hw26x_LAFPGA`, sources in
  `system/fpga_ds203/la`), in the root of the disk. The application loads it
  into the FPGA at the start and loads the oscilloscope image back from the
  flash at the exit (F2). It is never written to the flash. If the device is
  switched off while the logic analyzer runs, the oscilloscope image is
  there again at the next power up anyway.
- `MINICAL.CFG` of the oscilloscope / MiniCal (optional): the calibration
  used for the thresholds of A and B.

Needs the STM32F103VE (512 KB flash, 64 KB RAM) of the DS203 HW 2.6x / 2.7x:
code at 0x08066000 (80 KB, then 8 KB for the compiled translation), the
capture (16 KB) in the RAM at 0x2000C000.

## Gated counters (item `Enc`, LAFPGA.BIN 9.06)

Two pulse counters X and Y and a gate G in the FPGA
(`fpga_ds203/la/GateCnt.v`), counted at the sample rate without the
capture. A short pulse on G opens a window, the next pulse closes it
(mode `start / stop`); in the mode `continuous` every pulse closes the
window and opens the next one (e.g. G = the index Z of an encoder: one
window per turn). In the window the edges of X and Y are counted (rising,
falling or both). At the close the two counts, the samples of the window
and its number are latched. F3 / F4 on `Enc` opens the page:

- settings in two columns (Up / Down: the setting, Left / Right: change):
  the lanes of X, Y and G (any of A, B with their thresholds, C, D), the
  edge of G that is the pulse, the mode, the count (`edges` or
  `quadrature`), the edges of X and of Y, the sample rate, the glitch
  filter (a change counts when it stayed for that many samples + 1)
- `quadrature` (9.06): X = A, Y = B of an encoder; X counts the steps
  with their sign (+ A leads B, 4 per line), so a shaft that changes its
  direction between the start and the stop pulse gives the net movement
  (edges count every edge whatever the direction); Y counts the errors
  (A and B changed in one sample: more filter or a faster rate)
- the list: one row per closed window, the newest at the bottom
  (number, X, Y, time); up to 1024 rows in the memory of the decoded
  frames (decoded again at the exit)
- the window now: open / closed, X, Y and the time so far; the number of
  windows, and how many closed between two readings of the page (`not in
  the list`: only the last one of them is known)
- F1 clears, F3 saves the list as GATEnnn.CSV (window, x, y, samples,
  time_us), F2 back

For the lines per turn of an encoder: X = A, Y = B, G = Z, `quadrature`,
`continuous`: X / 4 per window is the lines per turn, also turned by hand
back and forth (the net movement; a whole turn back gives a negative
value).

Without 9.06 (or for a picture of the signals): a capture with only the
lanes of A and Z on takes 2 words per line and 2 per turn, so 4095 words
hold a turn of about 2000 lines; the decoder Encoder shows the steps per
turn. The oscilloscope (miniosc, Decode Encoder) counts A = C, B = D on
the pins of FPGA 2.64+ without a sample rate limit and shows the steps
per turn too.

## Screen and keys

```
Logic 24.0MS/s  C rise  1834 ch 1.20ms           [STOP]
   -500us      0s        500us      1.00ms              time from the trigger
  [######|      |#################]                    zoom bar: the whole capture, the shown part
A  ___|^^^^|______|^^^^^^|___
B  ...
C  ...                                                 T (red), X1, X2 dashed
D  ...
X1 0s  X2 41.7us  dX 41.7us 24.0kHz
24.0MS/s C rise Pre 25% A 1.40V B 1.40V Sgl ABCD      settings
View Zoom X1 X2 UART List BMP             status        view
```

The zoom bar under the ruler is the whole capture over the width of the
plot (gray) with the part on the screen (black), as in the oscilloscope; it
has a row of 1 pixel per lane with its edges in the color of the lane, and
the trigger (red), X1 and X2.

| Key | |
|---|---|
| Up / Down | menu item |
| Left / Right | change the item; View: scroll, Zoom: zoom out / in, X1 / X2: move (held: faster) |
| F1 | run / stop |
| F2 | exit |
| F3 | Enc: the encoder page; X1 / X2: next edge of any channel; **Zoom: the data between X1 and X2 on the whole screen, again: the whole capture**; Dec: decoder setup; List: list of the frames; otherwise the whole capture |
| F4 | save VCD; BMP: screenshot; Dec / List: the list of the frames; **X1 / X2: X1 .. X2 on the whole screen / the whole capture**; **VCD: Left / Right chooses the whole capture (`VCD`), only the fragment between the cursors (`VCD:X`, chosen by itself when X1 .. X2 is on the whole screen) or `Open`; F4 saves it / lists the `*.VCD` files (Up / Down, F4 opens, F2 back)** |

Settings: sample rate 72 MS/s .. 30 S/s (right: faster), trigger, pretrigger,
thresholds of A and B (-0.5 .. 30 V; 1, 2 or 5 V/div is chosen for the
threshold), single (Sgl) / repeat (Rep), channels on (ABCD, ACD, BCD, ABC,
ABD, CD, AB, AC, AD, BC, BD, C, D, A, B; a channel that is off is hidden
and the other lanes share its height, a decoded lane then shows a higher
waveform with the frames right below it; a trigger on a hidden channel
still works).

The settings of the decoder and of the generator are checked at the start
and on every setup page; a value out of range (a damaged LOGICDEC.CFG /
LOGICGEN.CFG) gets its default (status `settings repaired`). The status
`stack overflow!` means that the stack came down to the variables of the
application (please report it with what was done).

## Protocol decoders

The item **Dec** (row 2, shows the protocol): Left / Right chooses the
protocol; **F3** opens the setup page: Up / Down item, Left / Right change,
F1 the digit of a value, F2 / F3 / F4 back. The setup is kept in
`LOGICDEC.CFG` (written only when it changes). Every capture is decoded
right away; a change of the setup decodes the capture again.

**Cam switch** (command apparatus of a single crank press, inductive
sensors with 24 V outputs through 10:1 probes, 1 = metal in front of the
sensor): the angles of the edges come from the time, the shaft taken at a
constant speed within a revolution. The reference edge (once per
revolution, default S2 on 244 deg) cuts the capture into revolutions; a
revolution counts when its period is within 15 % of the median and no gap
between two edges is much longer than in the diagram (single strokes with a
stop are not counted: continuous strokes, 2 revolutions at least, e.g. 1.5
MS/s gives about 10 s). Each edge is matched to the nearest nominal edge of
its sensor and direction (30 deg at most). The angle of the reference edge
is corrected by the calibration (Calibration: Right takes the fit of the
capture, Left 0) or fitted to all edges every capture (Ref. angle). The
summary frames: per nominal edge the mean deviation (`ADJUST` beyond the
tolerance), per interval of metal the shift of the slot and the change of
its length. The default diagram: S1 244..42, 133..226; S2 244..226; S3
40..247; S4 251..163 deg (SQ1, SQ2, SQ13, SQ14 of the press).

The measured diagram as the reference of later measurements: `Measured`
(Right) puts the measured angles of the capture into the diagram; `File`
Left saves the diagram to `CAMnnn.TXT`, Right loads the file chosen in
`Diagram file` (Left / Right through the CAM*.TXT of the disk). The file is
text, one interval of metal per line: `S1 244.0 42.0` (sensor, on, off
deg), and `tol 2.0`; the page la/ writes and reads the same (Measured →
diagram, Save, Load).

**GPS NMEA** (the UART of a GPS receiver, 8N1, the baud rate as UART, auto
by default; most receivers send 9600 Bd, u-blox up to 115200): RX from the
receiver (TX pin of the module), TX to it (commands) and PPS (the pulse
per second), TX and PPS optional. Every NMEA 0183 sentence
`$ttsss,...*hh<CR><LF>` (GP / GN / GL / GA / BD talkers) gives a head
frame `$GPRMC` (short `RMC`), the frames of its known fields and the
checksum frame (`*6F ok` / `*6E bad, computed 6F`; a bad checksum, a cut or
a garbled character marks the head `broken` / `!`). The fields: RMC time,
status A / V, latitude, longitude, speed in knots, course, date; GGA time,
position, quality, satellites in use, HDOP, altitude; GSA fix 1 / 2 / 3, the
count of satellites in use, PDOP / HDOP / VDOP; GSV message i / n,
satellites in view, per satellite PRN, elevation, azimuth, SNR (`-` when it
is not tracked); GLL position, time, status; VTG course, speed in knots and
km/h; ZDA time, date. Other sentences show the head and the checksum. No fix
(status V, quality 0, fix 1) is pink with `!` / `no fix`. A UBX frame
(`B5 62`, binary u-blox) is one frame `UBX 01-07 length 92` with its
checksum checked. PPS: a point at each pulse (rising edge; falling when
inverted) with the period and the delay to the next sentence of RX. The
status line: baud rate, UTC of the last good sentence with a time, fix
(A / V of RMC or 1..3 of GSA), satellites in use, bad sentences, PPS → the
next sentence. The values of a sentence go to the status only when its
checksum is good. LOGICDEC.CFG of the previous logic.elf (LDC4) keeps its
settings (the GPS ones default, LDC5); older ones are reset.

The other settings (sample rate, trigger, pretrigger, thresholds A / B,
channels on, repeat, the gated counters) are kept in `LOGIC.CFG`: read at
the start, written at the exit when they changed (also the changes made by
the web page, and the decoder changed by the page goes to `LOGICDEC.CFG`).

Every signal of a protocol is put on any lane: A, B (the analog inputs
against their thresholds), C, D; optional ones can be "-".

| Protocol | Signals (default) | Settings | Status line |
|---|---|---|---|
| UART | RX (C), TX (D), each optional | baud rate (auto, 300 .. 4 M), 5 .. 9 bits, parity, 1 / 2 stop bits, polarity | baud rate |
| LIN | Bus (C) | baud rate (auto, 2400 .. 19200), polarity; break, sync, PID with parity check, checksum classic / enhanced | baud rate |
| I2C | SCL (C), SDA (D) | 7 bit address, R / W, ACK / NACK, start / repeated start / stop | |
| SPI | CLK (C), MOSI (D), MISO (A), CS (B); MOSI, MISO, CS optional | mode 0 .. 3, 4 .. 32 bits, MSB / LSB first; the first word after CS is marked (command) | |
| 1-Wire | DQ (C) | reset, presence, bytes; ROM and function commands by name | |
| CAN | RX (C) | bit rate (auto, 10 k .. 1 M), polarity; standard / extended ID, RTR, DLC, data, CRC check, ACK, stuff errors | bit rate |
| WS2812 | DIN (C) | GRB / RGB; LED number and color (the frame in that color) | |
| NEC IR | IR (C) | polarity (receiver: idle high); leader, address (also 16 bit), command with inverse check, repeat | |
| PS/2 | CLK (C), DATA (D) | device to host, parity and stop check | |
| Pulse | In (C) | high or low pulses: width, period, frequency, duty cycle | mean frequency, duty cycle |
| Counter | In (C) | rising, falling or both edges, numbered | number of edges |
| Encoder | A (C), B (D), Z (optional) | x4 / x2 / x1, direction, Z polarity: runs of steps, Z with the steps per revolution, A / B errors | steps, per revolution (`?` one only, `*` missed Z corrected, common/quadrev.h), duty of A / B, phase of B against A (medians of the periods), speed; the whole note in the title of List |
| USB | D+ (C), D- (D) | speed auto / full 12 Mbit/s / low 1.5 Mbit/s; PID, address.endpoint of tokens, SOF frame number, data, CRC5 / CRC16, handshakes, the setup request (type, name, value, index, length), reset, keep-alive, errors | bit rate, FS / LS |
| Cam switch | S1 (A), S2 (B), S3 (C), S4 (D), any optional | the diagram of a cam switch (command apparatus) of a crank press: per sensor up to 3 intervals of metal (on .. off deg), tolerance, reference edge, its correction (calibrated or fit every capture), polarity: the angle of every edge, every revolution, per nominal edge the mean deviation and spread, per interval the shift and the change of length | revolutions, period, edges out of the tolerance, largest deviation |
| GPS NMEA | RX (C), TX, PPS (optional) | baud rate (auto, 8N1), polarity: NMEA sentences (RMC, GGA, GSA, GSV, GLL, VTG, ZDA by field; others head and checksum), checksum check, UBX frames, PPS period and delay | baud rate, UTC, fix, satellites, bad sentences, PPS delay |

All protocols with values: hex, decimal or ASCII (Format).

### USB

After the USB analyzer of Petteri Aimonen for the DSO Quad
(github.com/PetteriAimonen/dso-quad-usb-analyzer): there an FPGA image
decoded the packets at 72 MHz, here the decoder runs on the captured
changes of the lines (the code is shared with the oscilloscope:
`../common/usbdecode.h`, host test `../common/test/usb_test.cpp`).

- Connect D+ to C and D- to D (C and D work at 72 MS/s; 3.3 V lines, C / D
  take at most 5 V) and the ground. Full speed: **72 MS/s** (6 samples per
  bit; 36 MS/s works with 3, less is `rate too low`); low speed: 12 MS/s or
  more.
- Speed auto: the idle state of the lines (J: D+ high = full speed, D-
  high = low speed) and the length of the bits; `D+/D-?` when they look
  swapped (it is decoded anyway).
- Frames: the PID (the box covers SYNC and PID; `PID!` when its check
  nibble is wrong), `A5.1` address 5 endpoint 1 of IN / OUT / SETUP / PING,
  `F1234` the frame number of SOF, data bytes, `CRC` / `CRC!` (CRC5 of
  tokens, CRC16 of data), ACK / NAK / STALL / NYET. The 8 data bytes after
  SETUP are the request: `IN std dev`, `GET_DESCRIPTOR`, `DEVICE 0`,
  `I:0409`, `L:18` (standard, HID, CDC and mass storage names). `RESET`:
  SE0 of 2.5 us or more (the list shows its length), `EOP`: keep-alive of
  low speed. Errors: `SYNC!`, `STUFF!` (7 ones), `LEN!` (wrong length for
  the PID), `BITS!` (incomplete byte before EOP), `EOP!` (no EOP), `SE1!`.
- A capture of 4095 changes at 72 MS/s holds a few hundred bytes of full
  speed traffic (an idle bus takes no space: SOF packets 1 ms apart fit).
  For one transfer use the protocol trigger, e.g. "setup request" 0x06
  (GET_DESCRIPTOR) or "PID" 0xD (SETUP) then next 0x000 (address 0).
- The trigger edge while waiting for the protocol trigger is the start of
  a packet on D+: falling (full speed, auto), rising (low speed: set the
  speed to low).

- A decoded lane shows the waveform in its upper half and the frames below
  it: a box from the first to the last bit with the text inside when it
  fits (zoom in for more text). Address / ID / PID orange, start / break /
  leader / Z green, stop / CRC / checksum yellow, NACK pink with `~`,
  errors red with `!`. The role of every lane is written under its letter
  (RX, TX, CK, MO, MI, CS, CL, DA, QA ...).
- Automatic baud / bit rate: the shortest runs of the line, refined with
  all runs up to 10 bits, rounded to a standard rate within 5 %. At least
  3 samples per bit are needed (status `rate too low`); 8 or more
  are better.
- **List** (F3 on the item List): the frames with the time from the
  trigger, lane, role and the full text (ACK, errors, commands by name),
  starting at X1. Up / Down, Left / Right a page; **F1 puts X1 on the
  start of the selected frame, F3 X2 on its end** (marks X1 / X2 at the
  right); F4 writes `LA000.CSV` (time in ns from the trigger, lane, role,
  frame); F2 back. Back with both set: the frames from X1 to X2 fill the
  screen; with one set: the view is centered on it.
- At most 1024 frames per capture (status `1024 frames max`).
- Status `lanes: F3 on Dec`: a signal the protocol needs has no lane (or
  two signals share one); `trigger: F3 on Dec`: Trig is Decoder, but the
  decoder is off or its trigger condition is off.
- Host test of every decoder and trigger condition: `test/test_decode.cpp`
  (`g++ -std=c++17 -I../source test_decode.cpp && ./a.out`).

## Protocol trigger

The trigger item (row 1) has the choice **Decoder**; the condition is set on
the setup page of the decoder, part "Trigger":

| Protocol | Conditions |
|---|---|
| UART | data, RX data, TX data (value / mask), break, error (framing, parity) |
| LIN | PID (6 bit id / mask), data, break, error (sync, parity, checksum) |
| I2C | write address, read address, address R/W (value / mask), data, NACK, start |
| SPI | MOSI word, MISO word, command (the first MOSI word after CS), word cut by CS |
| 1-Wire | reset, ROM command, function command, data, error |
| CAN | ID (11 / 29 bit, value / mask), data, error (CRC, ACK, stuffing) |
| WS2812 | color (0xRRGGBB / mask), LED number, error |
| NEC IR | address, command, repeat, error |
| PS/2 | data (scan code), error |
| Pulse | width > t, width < t, period > t (t in us) |
| Counter | edge number n |
| Encoder | index Z, A / B error |
| GPS NMEA | sentence (its 3 letters as hex: RMC = 524D43, GGA = 474741, GSV = 475356; the page takes the letters), no fix (RMC / GLL status V, GGA quality 0, GSA fix 1), PPS, error (checksum, broken sentence, UBX checksum) |
| USB | PID (4 bits / mask), token address (address \| endpoint << 7 / mask: 0x7F for the address only), setup request (bRequest / mask), data, reset, error (CRC, PID, stuffing, length ...) |

- **Value / Mask**: the bits of the mask are compared (mask 0x7F with an
  I2C address, 0xF0 for a group of values ...).
- **Then next =**: the next frame of the same lane must have this value:
  "I2C write address 0x50, then 0x20" triggers on a write to register 0x20,
  "SPI command 0x03 then 0x00" on a read from address 0x00.., "CAN ID
  0x7DF then 8" on the DLC.
- **Occurrence**: the n-th matching frame of the capture (1 .. 99).

How it works: the FPGA stores the changes of the lines, the decoder runs
on the stored capture. With Trig = Decoder the capture starts at the first
activity of the main signal of the protocol (UART start bit, I2C SDA fall,
SPI CS fall or the first clock edge, CAN SOF ...) with 10 % before it.
After the capture the frames are searched; on a match the trigger mark
(time 0), X1 and the view go to the frame (X2 at its end); without a
match the analyzer captures again (status `no match #n`) until it
matches or F1 stops it. Repeat: after a match it waits for the next one.
The matching frame must be inside one capture (4095 changes), so the
sample rate should not be much higher than needed (8 .. 20 samples per
bit).

## Generator (Wave Out)

The item **Gen** (row 2) uses the Wave Out connector of the DS203 as a logic
output: PB6 of the MCU, 3.3 V push-pull (tied to the DAC pin on the board,
the DAC is switched off). Connect Wave Out to the input of the circuit and,
to see the signal, to a lane (C or D directly; A / B with their threshold).

Left / Right on Gen chooses the mode, **F3** opens its setup page (as the
decoder: Up / Down, Left / Right, F1 the digit of a number; the line at the
bottom says what will be generated), **F4** fires (square: on / off).
The setup is kept in `LOGICGEN.CFG`.

| Mode | Settings | Output |
|---|---|---|
| single pulse | width 1 us .. 59 s (in us), active high or low | the level changes at once, back after the width (TIM7, exact to 1/72 us); e.g. the reset of a circuit |
| square wave | frequency 1 Hz .. 18 MHz, duty 1 .. 99 % | TIM4 PWM, runs until F4 again or another mode; the real frequency is shown |
| burst | 1 .. 1000 pulses, frequency, duty, polarity | n pulses, then idle (tests of counters, the Counter / Pulse decoders) |
| test of the decoder | the protocol and settings of the decoder (Dec); the interface settings (baud / bit rate, bits, parity, stop bits, polarity) are also on the page of the generator: the same values | one frame or message: UART (text "Hello DS203!" or the 4 bytes of Value, bits, parity, stop, polarity and baud rate of the decoder; auto: 115200), LIN (break, sync, PID = Value & 3F, 2 data bytes from Value, enhanced checksum), CAN (ID = Value, 29 bit when > 7FF, 4 data bytes, CRC, stuffing, ACK; auto: 125 k), 1-Wire (reset, presence, Skip ROM, function command = Value), NEC IR (address, command from Value), WS2812 (1 .. 14 LEDs: 7 test colors or Value 0xRRGGBB for all, color order of the decoder), Pulse / Counter (burst), GPS (an RMC sentence with its checksum, 8N1, the baud rate of the decoder; auto: 9600) |

| VCD playback (`Play`) | File: the next / previous `*.VCD` of the root (Left / Right); Channel: the variable of the file; Sweep: the time scale; Pauses: short / as in file; Run: single / cyclic; Repeats: cycles of a cyclic run, 0 = endless | one signal of a VCD file (this application, GTKWave, PulseView; scalar variables, any `$timescale`) on Wave Out; **F4** plays, any key stops (see below) |

**VCD playback.** The setup page shows the number of edges and the length
of the cycle (`412 edges 1.20ms`); `cut` when the file has more edges than
fit (about 3900 per channel: the rest is not played). **Pauses** `short`
(default): a capture keeps the idle time before the first edge and after the
last one (2 ms of edges in a capture of 2 s), it is cut to a tenth of the time
between the first and the last edge (at least 40 samples, 10 us at x1); `as in
file`: the cycle lasts from the first time stamp of the file to the last one. The playback is exact to the sample of 250 ns (the DMA writes at
most 4 MS/s): the edges are rounded to the nearest sample, two edges in one
sample cancel (a pulse shorter than 250 ns is lost; the setup line does not
warn about it). **Sweep** is the time scale: `x10 slower` stretches the time of
the file ten times (a capture of 24 MS/s needs at least `x6`, the next
`x10`), `x10 faster` compresses it. Up to 1073 s of the replay time fit
(`too long: faster sweep`). Run `single` plays the file once and holds the
last level, `cyclic` repeats it without a gap (Repeats 0: until a key is
pressed). While playing the screen is not updated (the table of the DMA must
be filled in time) and the decoded frames are decoded again afterwards; if the
playback is too slow for it the status says `underrun`. The memory of the
decoded frames holds the edges while the setup page is open.

The line at the bottom of the generator page shows what will be generated
and, when the sample rate of the analyzer is too low to see it, the rate
needed (`rate>=922kS/s`: 8 samples per bit, per period of a burst, per
pulse width). Set the baud / bit rate of the decoder (not auto) to the
rate of the test signal for a sure decoding.

**With capture: on** fires the shot after every start of a capture (F1,
Repeat, the retries of the protocol trigger) as soon as the trigger is
armed, so a trigger on the edge of the generated signal catches it: a
self test of the decoders and of the protocol trigger without any other
device. The title shows `+Gen` then.

Protocols with two or more lines (I2C, SPI, PS/2, encoder, USB) cannot be
generated with one output.

**WS2812** is made as in the LED strip tester (`apps_featured/test63_ws2812`):
every bit is 3 slots of a stream, 1 = `110`, 0 = `100` (there SPI bytes
from a table, bit-banged with the interrupts off at 444 ns per slot). Here
the slots are the DMA table at 2.4 MHz: 0.417 us per slot, T0H 0.42 us,
T1H 0.83 us, 1.25 us per bit (800 kbit/s), timed by TIM7, so the CPU and
the interrupts keep running. 72 slots per LED: at most 14 LEDs. The line
is low before the frame (the idle level: a reset for a strip that was
quiet 50 us) and after it (latch). Test colors at 1/4 brightness: red,
green, blue, yellow, cyan, magenta, white, again from the 8th LED. Wave Out
can drive the DIN of a strip directly (3.3 V; most WS2812B take it, a 5 V
strip may need a level shifter) and lane C at the same time; the analyzer
at 9 MS/s or more shows the colors (`rate>=6.40MS/s` on the setup page). One shot is a table of at most 1024 levels written by
DMA2 to GPIOB_BSRR at a TIM7 rate; the samples per bit are chosen so that
the bit rate is exact or the error is the smallest (shown on the setup
page). Host test: `test/test_gen.cpp` decodes every generated test signal
with the decoders of the analyzer.

## Notes

- C and D are the logic inputs of the DS203 (about 1.6 V threshold); their
  protection is weak: keep them below 5 V. A and B take up to 80 V (x1).
- The time resolution is one sample; an edge is seen one sample after it
  happens (the trigger time is corrected for it).
- VCD time unit is 1 ps (exact: the sample is div / 72 us), the trigger time
  is written as a comment.
- An opened VCD file is shown as a capture: up to 4 scalar variables (named
  A .. D on those lanes, the others on the free lanes), at 72 MS/s or slower
  for files longer than 3.7 s (28 bits of samples), at most 4096 changes,
  the trigger from the comment of this application. When the edges cover less
  than a tenth of the file, X1 .. X2 (first and last edge) is shown.

## Language

`LANG.CFG` with `UK` on the disk and `LANG/UK/LOGIC.TXT`: Ukrainian texts
(see `../lang/README.md`; the OS must be the one with UTF-8 text). Values
keep the international units (S/s, Hz, s, V); protocol names, roles and the
decoded frames stay as they are.

## Brightness, volume, sleep

The settings of the System tab of the oscilloscope (`SYSTEM.CFG`) are used:
brightness and volume at the start; sleep of the display: no key and no
capture with changes for that time switch the backlight off, any key
switches it on (that key does nothing else).

## Web page

logic.elf is also the device of the web logic analyzer (`system/web`, page
`la/`, before in webla.elf): at its start it opens the WebUSB link of the
OS (`BIOS::WEB`, needs the OS of patch 0101 or newer), the USB disk of SYS
is away while logic.elf runs and comes back at its exit. Open
`http://localhost:8203/` (`system/web/serve.py`) in Chrome or Edge: the page
of the running program is shown. Functions (`source/web.h`): `LA::Load`
(the version of LAFPGA.BIN, loaded by logic.elf), `LA::Setup / Param / Arm
/ Status / Ptr / Read`, `GEN::Upload / Sum / Play / Square / Level / Stop /
State` (the runs of the generator in the memory of the decoded frames, the
table of the DMA in `gGenTab`, `common/wave.h`). While the page captures
the status line of the device shows `web` and the analyzer of the device is
idle; a key gives it back (the frames of the screen are decoded again).
Host test of the run stream: `test/test_wave.cpp`.
