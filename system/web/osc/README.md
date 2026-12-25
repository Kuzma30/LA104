# Oscilloscope page (osc/): miniosc.elf in the browser

The bench oscilloscope page (page v4 of webusb.elf, now with miniosc.elf).
Open the site (`../serve.sh`, http://localhost:8203/) and start miniosc.elf:
the page of the oscilloscope is shown (`../README.md`). **Demo** shows test
signals without a device.

The page sends the commands of webusb.elf v3 (`OSC::ConfigureInput`,
`OSC::ConfigureTrigger` with the mode as a 5th argument, `OSC::Timebase`
with the index of the time base instead of the float of
`OSC::ConfigureTimebase`, `Ready`, `Transfer`, `Restart`, `SetPeak`, the
generator with `GEN::*` and `MEM::*`); miniosc.elf
(`apps_ds213/58_gabmini/source/OscWeb.cpp`) puts them into its settings.

## What it does

- Looks like a bench oscilloscope (Rigol style), one window without page
  scroll bars: the screen in a bezel (status bar, plot, channel bar,
  measurements, the menu of the pressed key on the right of the screen) and the
  front panel: menu keys, RUN / STOP, SINGLE, AUTO SET (key A), VERTICAL
  (CH1-CH4, MATH keys: on / select / off; POSITION and SCALE knobs of the
  selected channel), HORIZONTAL (POSITION, SCALE), TRIGGER (LEVEL, mode, FORCE),
  WAVE OUT (FREQUENCY 1-2-5, AMPLITUDE, output on / off). Knobs: mouse wheel or
  drag; a click is the push (to the middle, 50 %, the menu...). In a narrow
  window the front panel goes under the screen.
- AUTO SET: the auto setup in a few captures. V/div and position of CH1 / CH2
  from the widest V/div down (clipping goes up again), one channel about 3/4 of
  the height, two channels 3/8 each (CH1 above CH2, above CH3 / CH4); then the
  time base for about 3 periods of the first channel with a signal, measured
  again at the new time base (without edges the time base is swept); the
  trigger on that channel, rising edge, AUTO, level at the middle.
- CH1, CH2 (analog) and CH3, CH4 (digital, from the bits of every sample), each
  can be hidden (the channel keys or badges, keys 1-4).
- The DS203 stays an oscilloscope: miniosc.elf takes the settings of the
  page into its own settings, so its screen shows the signals, the menus
  and the values set by the page; RUN / STOP of the page runs and stops the
  device. A setting changed with the keys of the device (channels, V/div,
  coupling, probe, position, time base, trigger, run / stop) comes to the
  page within a second (`OSC::Get`). The samples on the page are those of
  the acquisitions of miniosc.
- Buffer **Full** (4050 samples), **Screen** (450 samples, one screen as
  Buf Scr of the device: quicker captures at slow time bases) or **Peak**: the peak detection of FPGA 2.68
  (5 us/div and slower, as gabmini Buf:Peak): the ADC runs at up to 36 MS/s,
  every sample is the minimum and maximum of the fast samples, CH1 / CH2 are
  drawn as bands (2047 pairs, no CH3 / CH4). Sets Buf Peak of the
  device (`OSC::SetPeak`); with an older FPGA the page says so and works as Full.
- An overview bar of the whole buffer: drag, mouse wheel zoom,
  double click: 10 divisions as on the device.
- Trigger: Auto, Normal, Single, free run; the 8 types of the FPGA (edges,
  levels, pulse shorter / longer than T); sources CH1..CH4; drag the level marker.
  At 2 us/div and faster the edge is aligned in the samples (as gabmini).
- Cursors X1/X2, Y1/Y2 with dt, 1/dt, dV.
- Measurements (up to 12): Vpp, Vmax, Vmin, Vavg, Vrms, frequency, period, duty,
  widths, rise, fall, delay, phase, count; screen or whole buffer; FreqHW is
  not in miniosc.elf (shown as "not here"; the oscilloscope of the device
  has it). A plot of a measurement against
  time: the values of every period of this capture (frequency, period,
  duty, widths, voltages) or one value per capture accumulated; Clear,
  statistics, CSV.
- Protocol decoders of the device: `decoder.wasm` is `58_gabmini`
  `DecoderCore.cpp` built for the browser (UART, LIN, I2C, SPI, 1-Wire, CAN,
  WS2812, NEC, PS/2, Pulse, Counter, Encoder, USB), band under the plot, list,
  copy, CSV. A plot of the decoded values against time: Pulse (frequency,
  duty, width, period), Counter (rate, count), Encoder (position, speed),
  the data values of the other decoders; this capture or accumulated over
  the captures, statistics, CSV; a click moves the view to that time.
- Math as on the device: A, B, C from CH1, CH2, R1..R4, K; 13 operators;
  F(A) = FIR filter from a `FILTER.TXT` of the device format.
- References R1..R4 (stored in the browser, CSV out and in).
- Mask test: Reset, Collect, Expand, Blur, pass / fail counters, beep / stop.
- X-Y and Y-X (menu X-Y, key X; the mode is one with Disp / Mode of the device,
  both ways): all samples of the capture or those of the T-Y screen, lines or
  dots, fading or kept persistence, cursors in volts on both axes, the
  frequencies, the phase of Y after X and the ratio of the amplitudes. The
  zeros are dragged on the left and below.
- FFT (Hann, rectangle, Blackman, flat top) with the fundamental, H2..H9 in dBc
  and THD.
- Generator (Wave Out): one with that of the device, both ways (its keys show
  on the page within a second; before 0158 the page set the registers). As
  on the device (`js/gen.js` is gabmini
  CoreGenerator, tested against it): DC, sine HQ / LQ, triangle, sawtooth,
  square (duty), cardiac, noise and triangle of the DAC hardware, a custom wave
  (drawn, from a wave, from a period of CH1, CSV); amplitude, offset, the
  timer plan with DDS; AM / FM exact in the buffer, slower AM / FM and the
  sweep (linear / log) by the page (about 25 steps/s; the slow software AM
  is not in miniosc.elf); the PID regulator (CH1 measured, Wave Out a DC level) with
  a simulation. Off = DC 0 V; the page does not touch Wave Out before the
  output is switched on.
- Calibration: `MINICAL.CFG` of the device (MiniCal, Tools / Zero of the
  oscilloscope) is read at connect (`CAL::Load` of the OS): the zero and
  the gain of every V/div and the Wave Out volts are the same as in the
  oscilloscope. Without the file the values of
  page v3 with Auto zero and gain in Setup.
- CSV of the capture, PNG of the plot, settings export, Ukrainian and English.

## Files

    index.html, css/, js/        the page (one version: `ver` in js/*.js, `?v=` in index.html)
    decoder.wasm                 wasm/build.sh (clang, wasm-ld, no libc)
    test/                        node test/test_dsp.js, test_decoder.js, test_usb.js, test_gen.js
                                 (gen_ref.txt: CoreGenerator.cpp on the PC, gen_ref/;
                                 cal_ref.txt: calib.h of 65_minical, cal_ref/)
