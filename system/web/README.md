# system/web: one site for the programs of the DS203

The usual programs of the DS203 have a web page; there are no separate
web programs any more (webusb.elf, webla.elf are gone). The WebUSB link is
a module of the OS (`BIOS::WEB`, `system/os_host/source/web`, needs the OS
of patch 0101 or newer): a program opens it at its start, the USB disk of
SYS is away while it runs and comes back at its exit.

```
https://kuzma30.github.io/LA104/   in Chrome or Edge (GitHub Pages), or locally:
serve.sh                 (Windows: serve.bat; Python 3), then
http://localhost:8203/   in Chrome or Edge
```

WebUSB needs https or localhost; the site is static (HTML, JS, wasm, the
zip of the sigrok decoders), so GitHub Pages serves it as it is.

## GitHub Pages

`.github/workflows/web.yml` publishes this folder on every push to master
that changes `system/web` (and by hand: Actions, "web pages", Run
workflow): it runs the tests of the pages, copies Pyodide into
`la/sigrok/pyodide` (`get_pyodide.sh`, so the sigrok decoders do not need
the CDN) and deploys the folder. Once: repository Settings, Pages, Source:
**GitHub Actions**. The site is then `https://<owner>.github.io/<repo>/`,
for this fork https://kuzma30.github.io/LA104/. All links are relative, so
the pages work in that subfolder. The browser asks again for the device on
the new address (a permission per site). GitHub Pages lets browsers cache
the files for 10 minutes; the pages load their scripts with `?v=<version>`,
so a new version comes with the new page.

The start page waits for the device. The first time press **Connect** and
choose the DS203 (1209:db42); later a device allowed before is taken without
a click. It asks `SYS::App()` and opens the page of the program that runs;
when the program ends (the device goes away) the page goes back to the
start page, which opens the page of the next program. Every page also
connects by itself when it is opened directly.

| program on the DS203 | app | page | what the page does |
|---|---|---|---|
| miniosc.elf | 1 | `osc/` | the bench oscilloscope page (page v4 of webusb.elf): front panel, CH1..CH4, triggers, cursors, measurements, decoders, math, references, mask, FFT, peak detection, the generator with the PID regulator; its settings go into miniosc, whose screen shows the signals and the menus (`osc/README.md`) |
| logic.elf | 2 | `la/` | logic analyzer, protocol decoders (those of logic.elf and, only on the page, those of sigrok in Python: more protocols and the chip decoders over I2C, SPI, UART, 1-Wire, USB in the menu Decode, `la/sigrok/README.md`), protocol generator, encoder counters (`LAFPGA.BIN` loaded by logic.elf) |
| freq.elf | 3 | `fra/` | frequency response: the items of the device, sweep / calibration, gain and phase, cursor, CSV |
| ftime.elf | 4 | `ftime/` | frequency over time: the items, run / stop, one capture or clear the log, the curve with the cursor, CSV |
| dmm.elf | 5 | `dmm/` | multimeter: the reading, min / max / mean, all values of the input, the trend of the device, hold, rel, the settings, CSV |
| fpgatest.elf | 6 | `fpgatest/` | the FPGA tester: the groups that fit the wiring of the probes (Wave Out on one or several channels, found by itself with Detect) as a series, once, N times or until stopped; passes, failures and the range of every number over the runs, report, CSV |
| minical.elf | 7 | `cal/` | the calibration (MINICAL.CFG): the table of zero and gain of all ranges, live voltages, Wave Out, a copy of the file; the guided calibration in steps with the wiring drawn (Wave Out with a voltmeter, zero, gain on the test voltage of Wave Out, 5 and 10 V/div on an external voltage, check and save), every step can be skipped |

The device keeps its own screen and keys in every program: what is changed
on the device shows on the page (the settings are read again about once a
second) and the other way round.

## Linux, Windows

- Linux: the COMM interface is vendor specific, `cdc_acm` does not take the
  device; Chrome needs access to the device file, e.g.
  `/etc/udev/rules.d/70-ds203-webusb.rules`:
  `SUBSYSTEM=="usb", ATTR{idVendor}=="1209", ATTR{idProduct}=="db42", MODE="0666"`.
- Windows 8.1 / 10 / 11: the OS of 2026-12-10 and newer answers the
  Microsoft OS 2.0 descriptors, Windows binds WinUSB by itself (no driver to
  install), Chrome / Edge list the device "DS203 (LA104 OS)". Older OS: a
  WinUSB driver for 1209:db42 with Zadig (https://zadig.akeo.ie/). If the
  device was plugged in before with the old OS and still has no driver:
  Device Manager, the device, Uninstall device (with its driver), plug in
  again.
- The OS gives https://kuzma30.github.io/LA104/ as the WebUSB landing page
  (OS of 2026-12-15; built with `-D WEBUSB_LOCAL`: http://localhost:8203/).
  Chrome shows a notification with it when the device is plugged in while
  Chrome runs and the page is not in the active tab. No notification on
  Linux: usually the udev rule above is missing (Chrome cannot read the
  address); see also `chrome://device-log`. The page can always be opened by
  hand.

## Protocol

Text commands `NS::Func(args);` one at a time (at most 63 bytes), answer
`{ret:N}`; bulk answers `{bulk:N,bps:24}`, N bytes, `{ret:0}`. Arguments:
up to 6 integers (decimal, negative, 0x hex) or "strings".

- OS (all programs): `SYS::App()` (1 osc, 2 la, 3 fra, 4 ftime, 5 dmm, 6 fpgatest, 7 minical),
  `SYS::Web()` (version 1), `MEM::Read32 / Write32`, `MEM::GetBufferSize()`
  (2048: the page checks that the answers are in step), `CAL::Load()`
  (MINICAL.CFG in the RAM, its address).
- miniosc.elf: the commands of webusb.elf v3 (`OSC::ConfigureInput(ch,
  coupling, V/div, offset)`, `OSC::Timebase(i)`, `OSC::ConfigureTrigger(time,
  level, type, source, mode)`, `OSC::Enable / Restart / Ready`,
  `OSC::Transfer(begin, n)` (3 bytes per sample), `OSC::SetPeak`, `GEN::*`,
  `MEM::GetBufferPtr / Write / Mask32`) put into the settings of miniosc;
  `OSC::Get(id) / Set(id, v)` the settings of the device (0..4 CH1 on,
  coupling, V/div, probe, position; 5..9 CH2; 10, 11 CH3, CH4 on; 12 time
  base, 13 shift; 14..19 trigger mode, type, source, state, level, time;
  20 buffer 0 Full / 1 Screen / 2 Peak),
  `OSC::Key(key)`, `OSC::Auto()` (see `apps_ds213/58_gabmini/source/OscWeb.cpp`).
- logic.elf: `LA::Load / Restore / Setup / Param / Arm / Status / Ptr / Read`,
  `GEN::Upload / Sum / Play / Square / Level / Stop / State` (see
  `apps_ds213/66_logic/source/web.h`); the settings of the device:
  `LA::Get(id) / Set(id, v)` (0 a hash of all, 1 rate, 2 channels, 3
  pretrigger, 4 / 5 thresholds, 6 trigger, 7 repeat, 8 gated counters),
  `LA::DecSize / DecRead` (the decoder, bytes of `Dec::TCfg`), `LA::DecWrite(n)`,
  the bytes, `GEN::Sum`, `LA::DecApply`. The page takes the settings of the
  device when it connects (the first decoder of the page = the decoder of the
  device), sends its changes and reads the device again when the hash
  changes (its keys).
- freq.elf: `FRA::Get(id) / Set(id, v)`, `FRA::Run(cal)`, `FRA::Stop()`,
  `FRA::Read()` (6 floats per point).
- ftime.elf: `FT::Get(id) / Set(id, v)`, `FT::Run(on)`, `FT::Clear()`,
  `FT::Read(from, n)` (floats in Hz).
- dmm.elf: `DMM::Get(id) / Set(id, v)`, `DMM::Meas()` (16 floats: the
  values, the valid functions, min / max / mean / count, the value shown),
  `DMM::Read(from, n)` (the trend, floats, NaN: none), `DMM::Clear()`.
- fpgatest.elf: `FPT::Run(group)` (0..7: A-C, A-D, A-A, A-B, B, T-A, T-B,
  P-A; answers at once, -1: a group runs), `FPT::Get(id)` (0 FPGA version, 1
  running, 2 group, 3 results, 4 passed, 5 failed, 6 groups finished, 7
  stopped), `FPT::Result(i)` (bulk: a byte 0 info / 1 ok / 2 fail, the text),
  `FPT::Detect()` (bits 0..3: Wave Out on CH_A..CH_D, bit 4: CH_B through the
  RC of group B), `FPT::Stop()`. While a group runs a command is answered
  between two measurements only (up to about 2 s later). The series is made
  by the page (`FptSeries` in fpgatest.js).
- minical.elf: `MCAL::Get()` (the calibration as the file, 384 bytes, its
  address: read with `MEM::Read32`), `MCAL::Apply()` (after `MEM::Write32`
  there; 0: not valid), `MCAL::Save()`, `MCAL::Load()`, `MCAL::Dac(code)`
  (-1: off), `MCAL::Meas(range, position, settle)` ("mean1,mean2,min1,max1,
  min2,max2", the means in 1/2048). The page does the arithmetic
  (`cal/cal.js`, compared with `calib.h` by `cal/test/test_cal.js`;
  `cal/test/sim.js` is a simulated device).

## Files

```
index.html, start.js     the start page
common/link.js           UsbLink: commands, bulk answers, raw upload
common/route.js          SYS::App -> page, connect without a click, back on loss
common/ui.js, site.css   the common part of the start page, fra, ftime, dmm, fpgatest
osc/                     the oscilloscope page (osc/README.md, osc/wasm: decoder.wasm from 58_gabmini)
fra/ ftime/ dmm/ fpgatest/   the pages (data in fra.js / ftime.js / dmm.js / fpgatest.js, DOM in page.js)
la/                      the logic analyzer page (la/wasm: la_decoder.wasm from 66_logic decode.h)
la/sigrok/               the sigrok decoders (GPL-3.0-or-later): decoders.zip, decoders.json, the Pyodide worker
serve.py / .sh / .bat    http://localhost:8203/ without caching
```

## Tests

```
node test/test_pages.js        fra / ftime / dmm / fpgatest data, routing, the link with a simulated program
node osc/test/test_usb.js      (and test_dsp, test_gen, test_decoder) the oscilloscope page
node la/test/test_la.js        the logic analyzer page against the C++ of the device
node la/test/test_usb.js       RPC, bulk, upload of the generator
node la/test/test_srd.js       the sigrok decoders (whole runs with the npm package pyodide)
la/sigrok/build.sh             decoders.zip, decoders.json from libsigrokdecode, test_srd.py
la/sigrok/get_pyodide.sh       Pyodide in la/sigrok/pyodide (the page without the internet)
g++ -O2 -o /tmp/r la/test/ref_la.cpp && /tmp/r > la/test/ref_la.txt
la/wasm/build.sh               la/la_decoder.wasm (clang, wasm-ld)
```

Not tested on a DS203 yet.
