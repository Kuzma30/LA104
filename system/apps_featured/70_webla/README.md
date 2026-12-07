# 70_webla: logic analyzer and digital generator of the DS203 in the browser

`webla.elf` turns the DS203 into a WebUSB device (1209:db42, as
`webusb.elf`) that gives the page `web/` the logic analyzer FPGA image of
`66_logic` (`LAFPGA.BIN`, run length capture up to 72 MS/s) and the Wave Out
connector as a digital output. The page does the work: the capture settings,
the waveform, the protocol decoders, the protocol generator.

```
web/serve.sh            (Windows: serve.bat; Python 3), then
http://localhost:8204/  in Chrome or Edge, Connect
```

Without a device: **Demo** (I2C on A / B, UART on C, a PWM or the signal of
the generator on D).

## On the DS203

- `LAFPGA.BIN` in the root of the disk (the same file as for `logic.elf`),
  `webla.elf` started from the shell. The program loads the image into the
  FPGA when the page connects and loads the oscilloscope image back at the
  exit (Esc) or when the page disconnects.
- `MINICAL.CFG` (optional): the calibration for the thresholds of A and B.
- The screen shows the state: image, captures read, generator.
- Flash 0x08064100..0x08067FFF, the region of `webusb.elf` (the OS writes
  an application into the flash only when it differs: switching between
  the two rewrites 16 KB), RAM 0x20004400.. and 8 KB at 0x2000C000 (the DMA
  table). Needs the STM32F103VE (512 KB / 64 KB).

## Logic analyzer

- Lanes **A, B** (analog inputs against a threshold, hysteresis about
  0.1 V, the threshold in volts), **C, D** (digital inputs). 72 MS/s: only C
  and D (as `logic.elf`).
- Sample rate 72 MS/s .. 30 S/s (72 MHz / divider). The FPGA writes a word
  only when a lane changes: 4095 changes per capture, a quiet line takes no
  space; lanes that are off take no words (LAFPGA 9.02).
- Trigger: none or a rising / falling edge of A..D, pretrigger 10..90 %,
  accepted after the pretrigger words or 0.2 s of a quiet line.
- **Protocol trigger**: a condition of a decoder (UART data, I2C address,
  SPI command, CAN ID, NEC command, pulse width ...; value / mask,
  occurrence, then the next frame): captures again until it matches, the
  frame in the middle of the screen.
- Run (repeat) / Single / Stop (the words written up to then).
- Waveform: ruler from the trigger, the whole capture with the shown part,
  zoom to 1/16 sample, cursors X1 / X2 (snap to edges) with ΔX and 1/ΔX,
  frequency and duty of every lane, jump to the next / previous edge.
- **Decoders** (any number, each with its own lanes): UART, LIN, I2C, SPI,
  1-Wire, CAN, WS2812, NEC IR, PS/2, pulse width, edge counter, quadrature
  encoder, USB low / full speed. `la_decoder.wasm` is `66_logic decode.h`
  (the decoders of `logic.elf`) built by `web/wasm/build.sh`: the same
  frames as on the device. The frames under the lanes, a list (click:
  show it), CSV.
- Files: VCD (all or X1..X2, for PulseView / GTKWave / `logic.elf`), CSV,
  PNG; a VCD file opened as a capture (up to 4 one bit signals).

## Encoder (menu Enc., LAFPGA.BIN 9.03)

The lines per turn of an incremental encoder: the FPGA counts the pulses of
A and B between two index pulses Z at the sample rate (no capture, any
number of lines, many turns). Lanes of A, B, Z (any of A..D), the edge of Z,
the sample rate; shown: lines per turn (min .. max), B, x4 steps,
direction, turn time and rpm, the position now, A/B errors, a verdict.
At least 4 samples per x4 step. Without 9.03: a capture with only A and Z
on holds about 2000 lines per turn.

## Generator (Wave Out, 3.3 V, one line)

Signals: **UART** (5..9 bits, parity, 1 / 1.5 / 2 stop bits, inverted,
text with \r \n \xNN or hex bytes, gap), **DMX512**, **LIN** (break, sync,
PID with parity, classic / enhanced checksum), **CAN** 2.0A / 2.0B (bit
stuffing, CRC15, ACK slot, remote frames), **1-Wire** (reset, simulated
presence, write slots), **NEC IR** (8 / 16 bit address, repeat codes, as a
receiver output or with the 38 kHz carrier for an IR LED), **WS2812**
(GRB / RGB), **Manchester** (IEEE 802.3 / G. E. Thomas, preamble),
**pulses** (width, period, count, polarity), **square wave** (TIM4, up to
18 MHz), **bits / levels** (`0110…` at a bit time or `1:10u 0:5u …`) and a
**captured lane** (X1..X2) played back. Repeat n times or endless, a gap
between the repetitions, sent with every capture (loopback tests).

Every signal is decoded back by the decoders of the device before it is
sent (the preview shows the frames, ✓ when the values are the expected
ones). I2C, SPI, PS/2 need more than the one output of the DS203.

How it runs: the page sends the signal as runs (16 bit: level, 1..32767
ticks of 72 MHz / div, div >= 18, so 250 ns resolution at most; up to 8192
runs per sequence) with `GEN::Upload` (raw bytes, checked by a sum); DMA2
channel 4 writes a circular table of 2 x 1024 GPIOB_BSRR words paced by
TIM7, the interrupt of the channel fills the half just played (`wave.h`).
The tick is chosen so that the bit time is a whole number of ticks where
possible; else the edges are rounded (the error does not add up).

## RPC of webla.elf

`LA::Load()`, `LA::Restore()`, `LA::Setup(rate, rangeA, posA, rangeB, posB)`,
`LA::Param(addr, value)`, `LA::Arm()`, `LA::Status()`, `LA::Ptr(sel)`,
`LA::Read(skip, n)` (bulk, 3 bytes per word; LA::Param(0x17) and LA::Ptr(0x60..0x6D): the encoder counters), `CAL::Load()`,
`GEN::Upload(bytes)`, `GEN::Sum()`, `GEN::Play(runs, div, cycles, idle, delayMs)`,
`GEN::Square(psc, arr, ccr)`, `GEN::Level(l)`, `GEN::Stop()`, `GEN::State()`,
`MEM::Read32 / Write32 / Read / GetBufferSize`. The capture registers are those
of `66_logic` StartCapture (see `web/js/la.js` plan()).

## Build and tests

```
./build_ds203.sh                 build/webla.elf
web/wasm/build.sh                web/la_decoder.wasm (clang, wasm-ld)
g++ -O2 -o /tmp/t test/test_wave.cpp && /tmp/t        the run stream of the DMA
g++ -O2 -o /tmp/r test/ref_la.cpp && /tmp/r > web/test/ref_la.txt
node web/test/test_la.js         page against the C++ (thresholds, square,
                                 words), all generators decoded back, demo,
                                 a capture through a fake device
node web/test/test_usb.js        RPC, bulk, upload
```

Not tested on a DS203 yet.
