# 68_ftime: frequency over time for the DS203 (LA104 OS)

A plot of the frequency of one input (CH1, CH2 analog; CH3, CH4 digital)
against the time; `ftime.elf` at 0x08026000 (after the FPGA test, below the FPGA
bitstream of SYS at 0x0802C000).

- **Capture**: one capture of 4096 samples (the first 200 skipped), span
  54 us .. 130 s, cut into windows of the step (100 ns .. 10 s, at least
  one sample). Two or more rising edges in a window: the whole periods
  between the first and the last; fewer: the period around the middle.
- **Log**: one frequency every step (0.1 s .. 10 min): captures at a rate
  that follows the signal (16..64 samples per period, a capture at most
  80 % of the step and 20 s), more of them during half of the step, the
  mean of all whole periods; a buffer of 4000 points: the longest record
  is 4000 * step (shown as Max), it stops when full. A log not saved
  needs the key twice (within 3 s) to be lost: F1 new log, F3 clear, a new
  step or mode. As a chart recorder:
  the axis is the whole record, each point appears at once.
- Zoom: all, fit (the recorded points), x2, x4 ... (at least 8 points), the
  window around the cursor; Move (x2 and more): the window by 1/10 of the
  screen, the cursor keeps its place on the screen
  (it follows the last point of a log); a bar above the plot shows the
  axis, the recorded part, the window and the cursor.
- Log method FPGA (default): the edge counters of the FPGA of this fork
  (CH3 / CH4: 2.62+, CH1 / CH2: 2.66+, `source/hw.h`), counting at 36 MS/s;
  at each step boundary the next edge is dated by the 72 MHz cycle counter
  (DWT) between two counter reads; the frequency = whole periods between
  dated edges. The first step (and one without edges) uses the ADC: V/div
  and the comparator threshold of CH1 / CH2. ADC: captures (above). "ADC!":
  FPGA chosen, no counters for the input.
- Edges: analog with the threshold in the middle of min..max, hysteresis
  1/8, the time interpolated; digital between the samples.
- V/div: Auto (from 1 V/div: lower when the signal < 40 ADC steps, higher
  when all samples are at one end) or fixed 50 mV .. 10 V; in the title.
- Keys: Up / Down item, Left / Right change (Cursor: the points), F1 run /
  stop, F3 one capture / clear the log, F4 `FTnnn.CSV` (`t_s;f_Hz`), F2 exit.
- `source/ftime.h`: edges, windows, mean, axis scale; host test
  `test/test_ftime.cpp` (sine with noise, chirp, digital, short windows).
- Renderer of the manual: `manual/render/ftime` (host BIOS with a synthetic
  ADC).

Build: `./build_ds203.sh` -> `build/68ftime3.elf` (copy as `ftime.elf`).

Web page (`system/web`, page `ftime/`, needs the OS of patch 0101 or
newer): the curve of the device in the browser, the items and Run / Clear:
`FT::Get(id) / Set(id, value)` (0 mode, 1 source, 2 AC, 3 V/div -1 auto, 4
span, 5 step, 6 method; 7 run, 8 points, 9 range, 10 capture step, 11
span, 12 log step as float bits, 13 log age in ms), `FT::Run(on)`,
`FT::Clear()`, `FT::Read(from, n)` (the points, floats in Hz). A change of
the page that loses a log is asked on the page, not on the device.
