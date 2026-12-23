// FPGA 2.67 .. 2.71 tester for the DS203: edge counters of CH_A..CH_D and the
// quadrature decoders, with the signal of Wave Out.
//
// Pages (Left / Right):
//   Tests  automatic tests, groups with their own wiring (A-C, A-D, A-A,
//          A-B: edge counters of one channel, B: quadrature, T-A, T-B:
//          triggers of the oscilloscope, P-A: peak detection of 2.68;
//          Up / Down chooses the group, F1
//          runs it)
//   Edges  the eight edge counters live, rates, generator (Up / Down),
//          F3 clears the counters, F4 measures the thresholds of CH_A/CH_B
//   Quad   both quadrature decoders live, control presets (Up / Down),
//          F3 sets the zero of the display, F4 measures the thresholds
// F2 leaves the application.
//
// The groups can also be run from the web page (system/web/fpgatest, WebUSB
// of the OS, app 6): FPT::Run, Get, Result, Detect, Stop (see WebRun)

#include <library.h>
#include "fpga.h"

using namespace BIOS;

namespace
{
  const uint16_t clrBack = RGB565(101010);
  const uint16_t clrTitle = RGB565(4040b0);
  const uint16_t clrText = RGB565(ffffff);
  const uint16_t clrDim = RGB565(a0a0a0);
  const uint16_t clrOk = RGB565(40ff40);
  const uint16_t clrFail = RGB565(ff4040);
  const uint16_t clrWarn = RGB565(ffff40);
  const int RowH = 14;

  enum class EPage { Tests, Edges, Quad, Total };
  EPage page = EPage::Tests;

  // ------------------------------------------------------------ drawing
  void Line(int row, uint16_t clr, const char* format, ...)
  {
    char buf[64];
    va_list args;
    va_start(args, format);
    vsprintf(buf, format, args);
    va_end(args);
    int y = 18 + row * RowH;
    int x = 4 + LCD::Print(4, y, clr, clrBack, buf);   // Print returns the width
    if (x < LCD::Width)
      LCD::Bar(x, y, LCD::Width, y + RowH, clrBack);
  }

  void ClearBody()
  {
    LCD::Bar(0, 16, LCD::Width, LCD::Height, clrBack);
  }

  void Title()
  {
    const char* names[] = {"Tests", "Edges", "Quad"};
    LCD::Bar(0, 0, LCD::Width, 16, clrTitle);
    int x = 4 + LCD::Print(4, 1, clrText, clrTitle, "FPGA 2.67-2.71 test");   // Print returns the width
    x += 16;
    for (int i = 0; i < (int)EPage::Total; i++)
    {
      bool sel = i == (int)page;
      x += LCD::Print(x, 1, sel ? RGB565(000000) : clrDim, sel ? clrText : clrTitle, names[i]);
      x += 8;
    }
    LCD::Print(LCD::Width - 8 * 9, 1, clrDim, clrTitle, "F2: exit");
  }

  // ------------------------------------------------------------ ADC / MCI
  // sampling clock MCI = 72 MHz / timer of the time base: 500 ns/div 36 MHz,
  // 5 us/div 6 MHz, 10 us/div 3 MHz
  void Sampling(float timePerDiv)
  {
    ADC::Enable(true);
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
    ADC::ConfigureTimebase(timePerDiv);
    ADC::Restart(0);
  }

  void AdcFast()
  {
    // sampling clock MCI 3 MHz for the decoder in MCI
    ADC::Enable(true);
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
    ADC::ConfigureTimebase(10e-6f);
    ADC::Restart(0);
  }

  struct TThresholds
  {
    bool valid{false}, validA{false}, validB{false};
    int minA, maxA, minB, maxB;
    uint8_t thrA{128}, hysA{8}, thrB{128}, hysB{8};
  } thresholds;

  // inputs at 1 V/div, the square of Wave Out running: levels of CH_A and CH_B
  bool MeasureThresholds()
  {
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, ADC::EResolution::_1V, 40 * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, ADC::EResolution::_1V, 40 * 4);
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
    ADC::ConfigureTimebase(1e-3f);       // 30 kS/s: 4096 samples hold 136 periods of 1 kHz
    SYS::DelayMs(50);
    ADC::Restart(0);
    uint32_t t0 = SYS::GetTick();
    while (ADC::GetState() != ADC::EState::Full && SYS::GetTick() - t0 < 1000)
      SYS::DelayMs(10);

    int minA = 255, maxA = 0, minB = 255, maxB = 0;
    for (int i = 0; i < ADC::NumSamples; i++)
    {
      ADC::TSample s;
      s.value = ADC::Get();
      if (i < 16)
        continue;   // first samples of the FIFO
      minA = min(minA, (int)s.CH1); maxA = max(maxA, (int)s.CH1);
      minB = min(minB, (int)s.CH2); maxB = max(maxB, (int)s.CH2);
    }
    thresholds.minA = minA; thresholds.maxA = maxA;
    thresholds.minB = minB; thresholds.maxB = maxB;
    thresholds.validA = maxA - minA >= 20;
    thresholds.validB = maxB - minB >= 20;
    thresholds.valid = thresholds.validA && thresholds.validB;
    // a channel without a signal gets a threshold above its range: no edges
    thresholds.thrA = thresholds.validA ? (minA + maxA) / 2 : 250;
    thresholds.hysA = thresholds.validA ? max(2, (maxA - minA) / 8) : 4;
    thresholds.thrB = thresholds.validB ? (minB + maxB) / 2 : 250;
    thresholds.hysB = thresholds.validB ? max(2, (maxB - minB) / 8) : 4;
    Fpga::SetThresholds(thresholds.thrA, thresholds.hysA, thresholds.thrB, thresholds.hysB);
    AdcFast();
    return thresholds.valid;
  }

  // ------------------------------------------------------------ tests
  struct TResult
  {
    char text[52];
    int state;      // 0 info, 1 ok, 2 fail
  };
  TResult results[11];   // rows 3..13 of the page
  int resultCount = 0;
  int passed = 0, failed = 0;

  // The web page: commands are taken between the measurements only (when a
  // result is ready and before every step of a group), never inside one
  bool running = false, stopRun = false;
  bool Stopped()
  {
    WEB::Poll();
    return stopRun;
  }

  void Result(int state, const char* format, ...)
  {
    if (resultCount >= (int)COUNT(results))
      return;
    TResult& r = results[resultCount++];
    va_list args;
    va_start(args, format);
    vsprintf(r.text, format, args);
    va_end(args);
    r.state = state;
    if (state == 1) passed++;
    if (state == 2) failed++;
    WEB::Poll();
  }

  void Check(bool ok, const char* format, ...)
  {
    if (resultCount >= (int)COUNT(results))
      return;
    TResult& r = results[resultCount++];
    char buf[48];
    va_list args;
    va_start(args, format);
    vsprintf(buf, format, args);
    va_end(args);
    strcpy(r.text, ok ? "OK   " : "FAIL ");
    strcat(r.text, buf);
    r.state = ok ? 1 : 2;
    if (ok) passed++; else failed++;
    WEB::Poll();
  }

  uint32_t Diff(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

  void TestIdentity()
  {
    uint16_t status = Fpga::Status();
    int ver = status >> 6;
    Check(ver >= 267 && ver <= 271, "version %d (status %04x)", ver, status);
    uint16_t id1 = Fpga::Read(0x18), id2 = Fpga::Read(0x19), id3 = Fpga::Read(0x1A);
    uint16_t id4 = ver >= 268 ? Fpga::Read(0x1B) : 0xC0D8;
    uint16_t id5 = ver >= 269 ? Fpga::Read(0x1C) : 0xC0DA;   // 2.69: windows between two Z
    Check(id1 == 0xC0D2 && id2 == 0xC0D4 && id3 == 0xC0D6 && id4 == 0xC0D8 && id5 == 0xC0DA,
          "ID %04x %04x %04x %04x %04x", id1, id2, id3, id4, id5);
  }

  // groups A-C / A-D: Wave Out -> CH_C or CH_D (one connection)
  void TestEdges(int ch)
  {
    const char name = ch == 0 ? 'C' : 'D';
    const int r = 2 * ch, f = 2 * ch + 1;   // rising / falling counter of the channel
    Wave::Low();
    SYS::DelayMs(5);

    Fpga::ClearEdges();
    uint32_t e[4];
    for (int i = 0; i < 4; i++) e[i] = Fpga::Edges(i);
    Check((e[0] | e[1] | e[2] | e[3]) == 0, "clear: %u %u %u %u", e[0], e[1], e[2], e[3]);

    // exact number of pulses
    const uint32_t n = 100000;
    Wave::Pulses(n);
    SYS::DelayMs(2);
    for (int i = 0; i < 4; i++) e[i] = Fpga::Edges(i);
    if (e[r] == 0 && e[f] == 0)
    {
      Result(2, "FAIL no edges: Wave Out -> CH_%c?", name);
      return;
    }
    Check(e[r] == n && e[f] == n, "%c %u pulses: %u/%u", name, n, e[r], e[f]);

    // square bursts: rising = falling, count = f * t. 12 MHz only informs: the
    // output stage of Wave Out does not pass it (DS203 HW 2.7: 0 edges at
    // 12 MHz, exact at 6 MHz), a failure there is not one of the FPGA.
    static const uint32_t freqs[] = {1000, 100000, 1000000, 6000000, 9000000, 12000000};
    for (uint32_t freq : freqs)
    {
      if (Stopped())
        return;
      Fpga::ClearEdges();
      uint32_t real = Wave::Square(freq);
      uint32_t t0 = SYS::GetTick();
      SYS::DelayMs(500);
      uint32_t t1 = SYS::GetTick();
      Wave::Low();
      SYS::DelayMs(2);
      uint32_t up = Fpga::Edges(r), down = Fpga::Edges(f);
      uint32_t expect = (uint32_t)((uint64_t)real * (t1 - t0) / 1000);
      uint32_t tol = expect / 200 + 3;      // 0.5 %: start / stop by the ms tick
      bool ok = up == down && Diff(up, expect) <= tol;
      uint32_t fk = real >= 1000000 ? real / 1000000 : real / 1000;
      if (freq == 12000000)
        Result(0, "info %c %u%s: %u/%u (%u)", name, fk, real >= 1000000 ? "M" : "k", up, down, expect);
      else
        Check(ok, "%c %u%s: %u/%u (%u)", name, fk, real >= 1000000 ? "M" : "k", up, down, expect);
    }

    if (Stopped())
      return;

    // reading while counting: the Gray code latch gives no jumps
    Fpga::ClearEdges();
    Wave::Square(6000000);
    uint32_t first = Fpga::Edges(r);
    uint32_t prev = first, bad = 0, maxStep = 0;
    for (int i = 0; i < 2000; i++)
    {
      uint32_t v = Fpga::Edges(i & 1 ? f : r);
      if ((i & 1) == 0)
      {
        uint32_t step = v - prev;
        if (v < prev || step > 50000) bad++;
        maxStep = max(maxStep, step);
        prev = v;
      }
    }
    Wave::Low();
    // the counter has to run (~6 counts per us), never go back, never jump
    Check(bad == 0 && prev - first > 1000, "%c read at 6 MHz: %u bad, step %u", name, bad, maxStep);
  }

  // square bursts of 0.5 s, rising = falling = f * t (0.5 % + 3: the ms tick)
  void Burst(char name, int r, int f, uint32_t freq, bool info, const char* note = "")
  {
    if (Stopped())
      return;
    Fpga::ClearEdges();
    uint32_t real = Wave::Square(freq);
    uint32_t t0 = SYS::GetTick();
    SYS::DelayMs(500);
    uint32_t t1 = SYS::GetTick();
    Wave::Low();
    SYS::DelayMs(2);
    uint32_t up = Fpga::Edges(r), down = Fpga::Edges(f);
    uint32_t expect = (uint32_t)((uint64_t)real * (t1 - t0) / 1000);
    uint32_t tol = expect / 200 + 3;
    bool ok = up == down && Diff(up, expect) <= tol;
    uint32_t fk = real >= 1000000 ? real / 1000000 : real / 1000;
    const char* unit = real >= 1000000 ? "M" : "k";
    if (info)
      Result(0, "info %c %u%s%s: %u/%u (%u)", name, fk, unit, note, up, down, expect);
    else
      Check(ok, "%c %u%s%s: %u/%u (%u)", name, fk, unit, note, up, down, expect);
  }

  // groups A-A / A-B: Wave Out -> CH_A or CH_B (one connection). The FPGA
  // counts the edges of the comparator in the sampling clock: exact up to
  // half the sampling rate, the thresholds come from the ADC levels.
  void TestEdgesAnalog(int ch)
  {
    const char name = ch == 0 ? 'A' : 'B', other = ch == 0 ? 'B' : 'A';
    const int r = 4 + 2 * ch, f = r + 1, ro = 4 + 2 * (1 - ch);
    Wave::Low();
    Wave::Square(1000);
    MeasureThresholds();           // the other channel gets a threshold above its range
    Wave::Low();
    bool levels = ch == 0 ? thresholds.validA : thresholds.validB;
    // Wave Out on both channels at once: the other one counts too
    bool both = thresholds.valid;
    if (ch == 0)
      Check(levels, "levels A %d..%d, thr %d/%d", thresholds.minA, thresholds.maxA, thresholds.thrA, thresholds.hysA);
    else
      Check(levels, "levels B %d..%d, thr %d/%d", thresholds.minB, thresholds.maxB, thresholds.thrB, thresholds.hysB);
    if (!levels)
    {
      Result(0, "     Wave Out -> CH_%c?", name);
      return;
    }

    Sampling(500e-9f);             // MCI 36 MHz
    SYS::DelayMs(5);
    Fpga::ClearEdges();
    SYS::DelayMs(1);
    uint32_t c0 = Fpga::Edges(r) + Fpga::Edges(f);

    // exact number of pulses (about 1 MHz, short high level), from a clear
    const uint32_t n = 100000;
    Wave::Pulses(n);
    SYS::DelayMs(2);
    uint32_t e0 = Fpga::Edges(r), e1 = Fpga::Edges(f);
    if (e0 == 0 && e1 == 0)
    {
      Result(2, "FAIL no edges: Wave Out -> CH_%c?", name);
      return;
    }
    Check(c0 == 0 && e0 == n && e1 == n, "%c clear %u, %u pulses: %u/%u", name, c0, n, e0, e1);

    // sampled at 36 MHz; 6 MHz informs only (analog bandwidth of the input)
    static const uint32_t freqs[] = {1000000, 3000000};
    for (uint32_t freq : freqs)
      Burst(name, r, f, freq, false);
    Burst(name, r, f, 6000000, true);
    uint32_t q = Fpga::Edges(ro) + Fpga::Edges(ro + 1);
    if (both)
      Result(0, "info CH_%c has the signal too: %u edges", other, q);
    else
      Check(q == 0, "CH_%c without signal: %u edges", other, q);

    // half the sampling rate: MCI 6 MHz, 2 MHz is exact, 4 MHz is above fs/2
    Sampling(5e-6f);
    SYS::DelayMs(5);
    Burst(name, r, f, 2000000, false, " fs6M");
    Burst(name, r, f, 4000000, true, " fs6M");

    if (Stopped())
      return;

    // reading while counting: no jumps
    Sampling(500e-9f);
    SYS::DelayMs(5);
    Fpga::ClearEdges();
    Wave::Square(1000000);
    uint32_t first = Fpga::Edges(r);
    uint32_t prev = first, bad = 0, maxStep = 0;
    for (int i = 0; i < 2000; i++)
    {
      uint32_t v = Fpga::Edges(i & 1 ? f : r);
      if ((i & 1) == 0)
      {
        uint32_t step = v - prev;
        if (v < prev || step > 10000) bad++;
        maxStep = max(maxStep, step);
        prev = v;
      }
    }
    Wave::Low();
    Check(bad == 0 && prev - first > 100, "%c read at 1 MHz: %u bad, step %u", name, bad, maxStep);
  }

  // group B: Wave Out -> CH_A, CH_C; Wave Out -> 10k -> CH_B, CH_D, 33n to GND
  void TestQuadrature()
  {
    Wave::Low();
    Fpga::SetParam(0x0F, Fpga::QuadCtrlDefault);
    Wave::Square(1000);
    bool levels = MeasureThresholds();
    Wave::Low();
    Check(levels, "levels A %d..%d B %d..%d", thresholds.minA, thresholds.maxA, thresholds.minB, thresholds.maxB);
    if (!levels)
    {
      Result(0, "     CH_A, CH_B: wiring of group B?");
      return;
    }

    for (int dir = 0; dir < 2 && !Stopped(); dir++)
    {
      // A = CH_A, B = CH_B (delayed: forward), then swapped; Z = CH_C
      uint8_t ctrl = dir == 0 ? Fpga::QuadCtrl(0, 1, 2, true, false) : Fpga::QuadCtrl(1, 0, 2, true, false);
      Fpga::SetParam(0x0F, ctrl);
      SYS::DelayMs(20);
      Fpga::ClearEdges();
      Fpga::Sync s0 = Fpga::ReadSync();
      Fpga::Quad q0 = Fpga::ReadQuad(0x20);

      Wave::Square(1000);
      SYS::DelayMs(1000);
      Wave::Low();
      SYS::DelayMs(20);        // B (RC) settles low: both decoders end in phase 0

      uint32_t n = Fpga::Edges(0);
      Fpga::Sync s1 = Fpga::ReadSync();
      Fpga::Quad q1 = Fpga::ReadQuad(0x20);
      int32_t dSync = Fpga::Sign24(s1.pos - s0.pos);
      int32_t dPins = Fpga::Sign24(q1.pos - q0.pos);
      uint32_t dErr = (s1.err - s0.err) & 0xff;
      uint32_t dZ = (s1.z - s0.z) & 0xffff;
      int32_t expect = (dir == 0 ? 4 : -4) * (int32_t)n;

      if (n < 900)
      {
        Result(2, "FAIL CH_C: %u edges (Wave Out -> CH_C?)", n);
        continue;
      }
      Check(dSync == expect && dErr == 0, "MCI %s: %d (4x%u), err %u", dir ? "B,A" : "A,B", dSync, n, dErr);
      Check(dZ == n, "MCI Z on CH_C: %u", dZ);
      if (dir == 0)
        Check(dPins == 4 * (int32_t)n, "pins C,D: %d (4x%u)", dPins, n);
    }
    Fpga::SetParam(0x0F, Fpga::QuadCtrlDefault);
  }

  int testGroup = 0;
  bool testsRun = false;

  void DrawTests()
  {
    const char* groups[] = {"A-C", "A-D", "A-A", "A-B", "B", "T-A", "T-B", "P-A"};
    const char chs[] = {'C', 'D', 'A', 'B'};
    Line(0, clrText, "Group %s (Up/Down), F1 runs it", groups[testGroup]);
    if (testGroup < 4)
    {
      Line(1, clrDim, "A: edge counters of CH_%c. Wiring:", chs[testGroup]);
      Line(2, clrDim, "   Wave Out -> CH_%c", chs[testGroup]);
    }
    else if (testGroup == 4)
    {
      Line(1, clrDim, "B: quadrature. Wave Out -> CH_A, CH_C;");
      Line(2, clrDim, "   Wave Out -10k- CH_B, CH_D, 33n to GND");
    }
    else if (testGroup == 7)
    {
      Line(1, clrDim, "P: peak detection, 32 bit pulse trigger");
      Line(2, clrDim, "   (FPGA 2.68). Wave Out -> CH_A");
    }
    else
    {
      Line(1, clrDim, "T: triggers on CH_%c, 7 sampling rates.", testGroup == 5 ? 'A' : 'B');
      Line(2, clrDim, "   Wave Out -> CH_%c", testGroup == 5 ? 'A' : 'B');
    }
    if (!testsRun)
    {
      for (int i = 3; i < 15; i++)
        Line(i, clrBack, "");
      return;
    }
    for (int i = 0; i < 11; i++)
    {
      if (i < resultCount)
        Line(3 + i, results[i].state == 1 ? clrOk : results[i].state == 2 ? clrFail : clrText, "%s", results[i].text);
      else
        Line(3 + i, clrBack, "");
    }
    Line(14, failed ? clrFail : clrOk, "passed %d, failed %d", passed, failed);
  }

  // ------------------------------------------------------------ triggers
  // groups T-A / T-B: Wave Out -> CH_A or CH_B (one connection). The
  // trigger of the oscilloscope (Signal.v / AddrCtrl.v of the original):
  // register 0x00 mode (bit 4..3 channel, 2..0 type, 0x20 unconditional;
  // writing it sets depth 4095, 150 samples before the trigger, delay 1),
  // 0x01 level, 0x02 / 0x03 time (samples) of the pulse modes. ClrW
  // (ADC::Restart) starts an acquisition, status bit 5 Start (trigger
  // found), bit 3 Full. The edges use the level +-12 (hysteresis).
  enum { StatusReady = 0x04, StatusFull = 0x08, StatusStart = 0x20 };

  struct TTrigCase
  {
    uint8_t type;     // mode bits 2..0
    int tt;           // pulse time: 1 = half the half period, 3 = 1.5 half periods
    bool fires;       // expected
    bool rising;      // the signal after the trigger point is high
    const char* name;
  };

  // square 50 %: a level lasts H samples
  const TTrigCase trigCases[12] = {
    {1, 0, true,  true,  "rise"}, {0, 0, true,  false, "fall"},
    {3, 0, true,  true,  "hi"},   {2, 0, true,  false, "lo"},
    {4, 3, true,  true,  "0<T"},  {4, 1, false, true,  "0<t"},
    {5, 1, true,  true,  "0>t"},  {5, 3, false, true,  "0>T"},
    {6, 3, true,  false, "1<T"},  {6, 1, false, false, "1<t"},
    {7, 1, true,  false, "1>t"},  {7, 3, false, false, "1>T"},
  };

  struct TRate { float timePerDiv; uint32_t fs; const char* name; };
  // MCI = 72 MHz / (psc + 1) / (arr + 1) of ADC::ConfigureTimebase
  const TRate trigRates[7] = {
    {200e-6f, 150000, "150k"}, {10e-6f, 3000000, "3M"}, {5e-6f, 6000000, "6M"},
    {2e-6f, 14400000, "14M"}, {1e-6f, 24000000, "24M"}, {500e-9f, 36000000, "36M"},
    {200e-9f, 72000000, "72M"}};

  uint8_t trigBuf[600];      // samples of the trigger channel from the FIFO start

  // Unconditional (0x20): the start address is taken right at the restart,
  // not after the 150 samples before the trigger, so the 151 samples (pairs)
  // read first are from the previous acquisition (another rate, another
  // mode). The measurements of unconditional captures start after them.
  enum { StaleSamples = 151 };

  // one acquisition; true when the FIFO got full (trigger found)
  bool TrigAcquire(int ch, uint8_t mode, uint8_t level, uint16_t tt, uint32_t fs,
                   bool bios = false, uint16_t* status = nullptr)
  {
    if (bios)
      ADC::ConfigureTrigger(tt, level * 4, (ADC::ETriggerType)(mode & 7), (ADC::EInput)((mode >> 3) & 3));
    else
    {
      Fpga::SetParam(0x02, tt & 0xff);
      Fpga::SetParam(0x03, tt >> 8);
      Fpga::SetParam(0x01, level);
      Fpga::SetParam(0x00, mode);
    }
    // 2.71: the ADC at 36 MS/s, means between (cleared by the trigger mode)
    if ((Fpga::Status() >> 6) >= 271)
      Fpga::SetParam(0x1A, fs > 40000000 ? 3 : 2);
    ADC::Restart(0);
    // 4096 samples three times, at least 50 ms
    uint32_t timeout = 50 + (uint32_t)(3ULL * 4096 * 1000 / fs);
    uint32_t t0 = SYS::GetTick();
    uint16_t st = Fpga::Status();
    while (!(st & StatusFull) && SYS::GetTick() - t0 < timeout)
      st = Fpga::Status();
    if (status)
      *status = st;
    if (!(st & StatusFull))
      return false;
    for (int i = 0; i < (int)COUNT(trigBuf); i++)
    {
      ADC::TSample smp;
      smp.value = ADC::Get();
      trigBuf[i] = ch == 0 ? smp.CH1 : smp.CH2;
    }
    return true;
  }

  // half period in samples of the captured square (crossings of the level)
  int TrigHalfPeriod(uint8_t level, int hys)
  {
    int first = -1, last = -1, n = 0;
    bool high = trigBuf[StaleSamples + 4] > level;
    for (int i = StaleSamples + 5; i < (int)COUNT(trigBuf); i++)
    {
      bool h = high ? trigBuf[i] > level - hys : trigBuf[i] > level + hys;
      if (h != high)
      {
        high = h;
        if (first < 0) first = i; else n++;
        last = i;
      }
    }
    return n > 0 ? (last - first + n / 2) / n : 0;
  }

  // needles: one or two samples away from both neighbours in the same
  // direction by more than a quarter of the swing (a level lasts 100 samples)
  int TrigNeedles(int lo, int hi)
  {
    int band = (hi - lo) / 4, n = 0;
    for (int i = StaleSamples + 1; i + 2 < (int)COUNT(trigBuf); i++)
      for (int w = 1; w <= 2; w++)
      {
        int a = trigBuf[i - 1], b = trigBuf[i + w], x = trigBuf[i], y = trigBuf[i + w - 1];
        if ((x > a + band && y > a + band && x > b + band && y > b + band) ||
            (x < a - band && y < a - band && x < b - band && y < b - band))
        {
          n++;
          i += w;
          break;
        }
      }
    return n;
  }

  // the crossing of the level nearest to sample 150 (the trigger point)
  int TrigPoint(uint8_t level)
  {
    for (int d = 0; d < 60; d++)
      for (int sgn = -1; sgn <= 1; sgn += 2)
      {
        int i = 150 + sgn * d;
        if (i < 1 || i >= (int)COUNT(trigBuf))
          continue;
        if ((trigBuf[i - 1] > level) != (trigBuf[i] > level))
          return i;
      }
    return -1;
  }

  void TestTriggers(int ch)
  {
    const char name = ch == 0 ? 'A' : 'B';
    const uint8_t chMode = ch << 3;
    Wave::Low();
    Wave::Square(1000);
    MeasureThresholds();
    int lo = ch == 0 ? thresholds.minA : thresholds.minB;
    int hi = ch == 0 ? thresholds.maxA : thresholds.maxB;
    uint8_t level = (lo + hi) / 2;
    bool swing = hi - lo >= 40;     // the trigger needs level +-12
    if (!swing)
    {
      Check(false, "levels %c %d..%d, trigger level %d", name, lo, hi, level);
      Result(0, "     Wave Out -> CH_%c? (40 needed)", name);
      return;
    }

    // without a signal an edge trigger must not fire
    Wave::Low();
    ADC::ConfigureTimebase(10e-6f);
    SYS::DelayMs(5);
    uint16_t st;
    bool fired = TrigAcquire(ch, chMode | 1, level, 0, 3000000, false, &st);
    Check(!fired, "%c %d..%d, level %d, quiet: %s", name, lo, hi, level,
          fired ? "fired" : "no trig");

    for (const TRate& rate : trigRates)
    {
      if (Stopped())
        break;
      ADC::ConfigureTimebase(rate.timePerDiv);
      uint32_t freq = Wave::Square(rate.fs / 200);   // a level lasts 100 samples
      SYS::DelayMs(5);

      // unconditional: the real half period (and sampling rate)
      int half = 0;
      if (TrigAcquire(ch, 0x20, level, 0, rate.fs))
        half = TrigHalfPeriod(level, 12);
      uint32_t fsReal = (uint32_t)((uint64_t)freq * 2 * half);
      if (half < 8)
      {
        Result(2, "FAIL %s: no square, half %d", rate.name, half);
        continue;
      }

      int ok = 0, pos = -1;
      char bad[40] = "";
      for (const TTrigCase& c : trigCases)
      {
        uint16_t tt = c.tt ? (uint16_t)(half * c.tt / 2) : 0;
        bool f = TrigAcquire(ch, chMode | c.type, level, tt, rate.fs);
        bool good = f == c.fires;
        if (good && f)
        {
          // around the trigger point: before low, after high (rising)
          int p = TrigPoint(level);
          bool dir = p > 0 && p - half / 4 >= 0 && p + half / 4 < (int)COUNT(trigBuf) &&
                     (trigBuf[p + half / 4] > level) == c.rising &&
                     (trigBuf[p - half / 4] > level) != c.rising &&
                     p >= 150 - half / 4 && p <= 150 + half / 4;
          good = dir;
          if (c.type == 1)
            pos = p;
        }
        if (good)
          ok++;
        else if (strlen(bad) + strlen(c.name) + 1 < sizeof(bad))
        {
          strcat(bad, " ");
          strcat(bad, c.name);
        }
      }
      // the ADC beyond its 40 MS/s (before 2.71) gives single wrong samples
      // (in the same line: the page has 11)
      int wrong = -1;
      if (rate.fs == 72000000 && TrigAcquire(ch, 0x20, level, 0, rate.fs))
        wrong = TrigNeedles(lo, hi);
      Wave::Low();
      if (ok == (int)COUNT(trigCases) && wrong >= 0)
        Check(wrong == 0 || (Fpga::Status() >> 6) < 271, "%s: 12/12, fs %u.%uM, at %d, wrong %d", rate.name,
              fsReal / 1000000, fsReal / 100000 % 10, pos, wrong);
      else if (ok == (int)COUNT(trigCases))
        Check(true, "%s: 12/12, fs %u.%uM, at %d", rate.name,
              fsReal / 1000000, fsReal / 100000 % 10, pos);
      else
        Check(false, "%s: %d/12%s", rate.name, ok, bad);
    }

    if (Stopped())
    {
      ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
      return;
    }

    // the path of the oscilloscope app: BIOS::ADC::ConfigureTrigger (SYS)
    ADC::ConfigureTimebase(10e-6f);
    Wave::Square(15000);
    SYS::DelayMs(5);
    fired = TrigAcquire(ch, chMode | 1, level, 0, 3000000, true, &st);
    int p = fired ? TrigPoint(level) : -1;
    bool dir = p >= 125 && p <= 175 && trigBuf[p + 25] > level && trigBuf[p - 25] <= level;
    Check(fired && dir, "BIOS trigger rise 3M: %s at %d",
          fired ? "fired" : "no", p);
    Wave::Low();
    ADC::ConfigureTrigger(0, 0, ADC::ETriggerType::None, ADC::EInput::CH1);
  }

  // ------------------------------------------------------------ peak (2.68)
  // group P-A: Wave Out -> CH_A. Peak detection (registers 0x0A / 0x0B =
  // K - 1): the ADC at 36 MHz, K = 1200 samples give one pair (min, max),
  // a pair every 33 us (1 ms/div). A 1 MHz square is seen in every pair
  // with its whole swing; without a signal the band is narrow. Then the
  // pulse trigger with a time above 16 bits (0x0C / 0x0D).
  void Fast36()
  {
    *(volatile uint32_t*)0x40012C28 = 0;      // TIM1_PSC
    *(volatile uint32_t*)0x40012C2C = 1;      // TIM1_ARR: 36 MHz
    *(volatile uint32_t*)0x40012C34 = 1;      // TIM1_CCR1
    *(volatile uint32_t*)0x40012C24 = 0;
  }

  // one peak capture: pairs of CH_A into trigBuf (min) / trigMax
  uint8_t trigMax[200];
  int PeakAcquire(int k, int& badMarks)
  {
    Fpga::SetParam(0x01, 128);
    Fpga::SetParam(0x00, 0x20);               // unconditional (clears 0x0A..0x0D)
    Fpga::SetParam(0x0A, (k - 1) & 0xff);
    Fpga::SetParam(0x0B, (k - 1) >> 8);
    ADC::Restart(0);
    uint32_t t0 = SYS::GetTick();
    while (!(Fpga::Status() & StatusFull) && SYS::GetTick() - t0 < 500);
    if (!(Fpga::Status() & StatusFull))
      return 0;
    badMarks = 0;
    ADC::Get();                               // the old read pointer
    for (int i = 0; i < 2 * StaleSamples; i++)
      ADC::Get();                             // pairs of the previous acquisition
    for (int i = 0; i < (int)COUNT(trigMax); i++)
    {
      uint32_t lo = ADC::Get(), hi = ADC::Get();
      if (((lo >> 16) & 3) != 0 || ((hi >> 16) & 3) != 1)
        badMarks++;
      trigBuf[i] = lo & 0xff;
      trigMax[i] = hi & 0xff;
    }
    return COUNT(trigMax);
  }

  void TestPeak()
  {
    if ((Fpga::Status() >> 6) < 268)
    {
      Check(false, "peak detection needs FPGA 2.68");
      return;
    }
    Wave::Square(1000);
    MeasureThresholds();
    int lo = thresholds.minA, hi = thresholds.maxA;
    if (hi - lo < 40)
    {
      Check(false, "levels A %d..%d", lo, hi);
      Result(0, "     Wave Out -> CH_A? (40 needed)");
      return;
    }
    int swing = hi - lo;

    // 1 MHz square: every pair has (almost) the whole swing
    ADC::ConfigureTimebase(1e-3f);
    Fast36();
    Wave::Square(1000000);
    SYS::DelayMs(5);
    int bad = 0, full = 0;
    int n = PeakAcquire(1200, bad);
    for (int i = 4; i < n; i++)
      if (trigMax[i] - trigBuf[i] >= swing * 3 / 4)
        full++;
    Check(n > 0 && bad == 0 && full >= (n - 4) * 95 / 100,
          "1 MHz: %d/%d pairs full swing, marks %d", full, n - 4, bad);

    // no signal: narrow band
    Wave::Low();
    SYS::DelayMs(5);
    int narrow = 0;
    n = PeakAcquire(1200, bad);
    for (int i = 4; i < n; i++)
      if (trigMax[i] - trigBuf[i] <= 10)
        narrow++;
    Check(n > 0 && bad == 0 && narrow >= (n - 4) * 95 / 100,
          "low: %d/%d pairs narrow, marks %d", narrow, n - 4, bad);

    // off again with the trigger mode: CH3 / CH4 bits back, no pairs
    Fpga::SetParam(0x00, 0x20);
    ADC::Restart(0);
    SYS::DelayMs(5);
    uint16_t st = Fpga::Status();
    Check(st & StatusFull, "peak off after the trigger mode (status %04x)", st);

    // pulse trigger "0 > t" with 32 bit times: 200 Hz square at 36 MHz,
    // a low level lasts 90000 samples
    uint8_t level = (lo + hi) / 2;
    Fast36();
    Wave::Square(200);
    SYS::DelayMs(20);
    bool f1 = false, f2 = true;
    for (int pass = 0; pass < 2; pass++)
    {
      uint32_t t = pass == 0 ? 60000 : 120000;   // 120000: 54464 in 16 bits
      Fpga::SetParam(0x02, t & 0xff);
      Fpga::SetParam(0x03, (t >> 8) & 0xff);
      Fpga::SetParam(0x01, level);
      Fpga::SetParam(0x00, 0x05);                 // CH_A pulse 0 > Tt
      Fpga::SetParam(0x0C, (t >> 16) & 0xff);
      Fpga::SetParam(0x0D, t >> 24);
      ADC::Restart(0);
      uint32_t t0 = SYS::GetTick();
      while (!(Fpga::Status() & StatusFull) && SYS::GetTick() - t0 < 100);
      bool f = Fpga::Status() & StatusFull;
      if (pass == 0) f1 = f; else f2 = f;
    }
    Check(f1 && !f2, "pulse 0 > 60000: %s, > 120000: %s", f1 ? "fired" : "no", f2 ? "fired" : "no");
    Wave::Low();
    Fpga::SetParam(0x00, 0x20);
  }

  void RunTests()
  {
    running = true;
    stopRun = false;
    resultCount = 0;
    passed = failed = 0;
    testsRun = true;
    for (int i = 3; i < 15; i++)
      Line(i, clrBack, "");
    Line(3, clrWarn, "running...");
    TestIdentity();
    if (testGroup < 2)
      TestEdges(testGroup);
    else if (testGroup < 4)
      TestEdgesAnalog(testGroup - 2);
    else if (testGroup == 4)
      TestQuadrature();
    else if (testGroup < 7)
      TestTriggers(testGroup - 5);
    else
      TestPeak();
    AdcFast();
    Fpga::SetThresholds(thresholds.thrA, thresholds.hysA, thresholds.thrB, thresholds.hysB);
    running = false;
  }

  // ------------------------------------------------------------ edges page
  struct TGenPreset { uint32_t freq; const char* name; };
  const TGenPreset genPresets[] = {
    {0, "off"}, {1, "1 Hz"}, {10, "10 Hz"}, {100, "100 Hz"}, {1000, "1 kHz"}, {10000, "10 kHz"},
    {100000, "100 kHz"}, {1000000, "1 MHz"}, {6000000, "6 MHz"}, {12000000, "12 MHz"}};
  int genPreset = 0;
  uint32_t genReal = 0;

  void SetGenerator()
  {
    if (genPresets[genPreset].freq == 0)
    {
      Wave::Low();
      genReal = 0;
    } else
      genReal = Wave::Square(genPresets[genPreset].freq);
  }

  uint32_t lastEdges[8];
  uint32_t lastTick = 0;
  uint32_t rates[8];

  void DrawEdges(bool force)
  {
    uint32_t now = SYS::GetTick();
    uint32_t e[8];
    for (int i = 0; i < 8; i++) e[i] = Fpga::Edges(i);
    if (now - lastTick >= 1000 || force)
    {
      uint32_t dt = now - lastTick;
      for (int i = 0; i < 8; i++)
      {
        rates[i] = (force || dt == 0) ? 0 : (uint32_t)((uint64_t)(e[i] - lastEdges[i]) * 1000 / dt);
        lastEdges[i] = e[i];
      }
      lastTick = now;
    }
    const char* names[] = {"C rising ", "C falling", "D rising ", "D falling",
                           "A rising ", "A falling", "B rising ", "B falling"};
    Line(0, clrText, "Generator (Up/Down): %s  %u Hz", genPresets[genPreset].name, genReal);
    Line(1, clrDim, "Wave Out -> any CH, F3 clears, F4 thr A/B");
    Line(2, clrDim, "A/B: 3 MS/s, thr A %d/%d B %d/%d", thresholds.thrA, thresholds.hysA, thresholds.thrB, thresholds.hysB);
    Line(3, clrDim, "counter        count        per second");
    for (int i = 0; i < 8; i++)
      Line(4 + i, clrText, "%s  %10u  %10u", names[i], e[i], rates[i]);
    Line(12, clrDim, "rising - falling: C %d  D %d", (int)(e[0] - e[1]), (int)(e[2] - e[3]));
    Line(13, clrDim, "rising - falling: A %d  B %d", (int)(e[4] - e[5]), (int)(e[6] - e[7]));
  }

  // ------------------------------------------------------------ quad page
  struct TCtrlPreset { uint8_t ctrl; const char* name; };
  const TCtrlPreset ctrlPresets[] = {
    {0x0E, "A=C B=D, Z off"},
    {0x4E, "A=C B=D, Z=CH_A"},
    {0xCE, "A=C B=D, Z=CH_A low"},
    {0x5E, "A=C B=D, Z=CH_B"},
    {0x64, "A=CH_A B=CH_B, Z=CH_C"},
    {0x61, "A=CH_B B=CH_A, Z=CH_C"},
    {0x04, "A=CH_A B=CH_B, Z off"},
  };
  int ctrlPreset = 0;
  int32_t zeroPins = 0, zeroSync = 0;

  void DrawQuad()
  {
    Fpga::Quad q = Fpga::ReadQuad(0x20);
    Fpga::Quad qz = Fpga::ReadQuad(0x28);
    uint32_t zc = Fpga::ZCount();
    Fpga::Sync s = Fpga::ReadSync();

    Line(0, clrText, "Control (Up/Down): %s", ctrlPresets[ctrlPreset].name);
    Line(1, clrDim, "F3 zero, F4 thresholds (needs 1 kHz on A/B)");
    Line(2, clrDim, "thr A %d/%d B %d/%d", thresholds.thrA, thresholds.hysA, thresholds.thrB, thresholds.hysB);
    Line(4, clrWarn, "pins (A=CH_C, B=CH_D)");
    Line(5, clrText, " position   %9d", Fpga::Sign24(q.pos - zeroPins));
    if ((Fpga::Status() >> 6) >= 269)
    {
      // 2.69: no pins at Z; the window between the last two Z (decoder in MCI)
      Fpga::Win w = Fpga::ReadWin();
      Line(6, clrText, " window     %9d   Z count %u", w.steps, w.z);
      Line(7, clrText, " samples %u  since Z %u  err %u", w.between, w.since, w.errors);
    } else
    {
      Line(6, clrText, " at last Z  %9d   Z count %u", Fpga::Sign24(qz.pos - zeroPins), zc);
      Line(7, clrText, " in turn    %9d", Fpga::Sign24(q.pos - qz.pos));
    }
    Line(8, clrDim, " AR %u AF %u BR %u BF %u", q.part[0], q.part[1], q.part[2], q.part[3]);
    Line(10, clrWarn, "decoder in MCI (control above)");
    Line(11, clrText, " position   %9d   errors %u", Fpga::Sign24(s.pos - zeroSync), s.err);
    Line(12, clrText, " at last Z  %9d   Z count %u", Fpga::Sign24(s.atZ - zeroSync), s.z);
    Line(13, clrText, " in turn    %9d", Fpga::Sign24(s.pos - s.atZ));
  }

  // ------------------------------------------------------------ app
  void Redraw()
  {
    Title();
    ClearBody();
    switch (page)
    {
      case EPage::Tests: DrawTests(); break;
      case EPage::Edges: DrawEdges(true); break;
      case EPage::Quad: DrawQuad(); break;
      default: break;
    }
  }

  void OnKey(KEY::EKey key)
  {
    switch (key)
    {
      case KEY::Left:
        page = (EPage)(((int)page + (int)EPage::Total - 1) % (int)EPage::Total);
        Redraw();
        return;
      case KEY::Right:
        page = (EPage)(((int)page + 1) % (int)EPage::Total);
        Redraw();
        return;
      default:
        break;
    }

    switch (page)
    {
      case EPage::Tests:
        if (key == KEY::Up || key == KEY::Down)
        {
          testGroup = (testGroup + (key == KEY::Up ? 1 : 7)) % 8;   // A-C, A-D, A-A, A-B, B, T-A, T-B, P-A
          testsRun = false;
        }
        if (key == KEY::F1)
          RunTests();
        DrawTests();
        break;
      case EPage::Edges:
        if (key == KEY::Up && genPreset < (int)COUNT(genPresets) - 1) genPreset++;
        if (key == KEY::Down && genPreset > 0) genPreset--;
        if (key == KEY::Up || key == KEY::Down) SetGenerator();
        if (key == KEY::F3) Fpga::ClearEdges();
        if (key == KEY::F4)
        {
          // levels of the square of Wave Out at 1 kHz, then the generator as it was
          Wave::Square(1000);
          MeasureThresholds();
          SetGenerator();
        }
        DrawEdges(true);
        break;
      case EPage::Quad:
        if (key == KEY::Up && ctrlPreset < (int)COUNT(ctrlPresets) - 1) ctrlPreset++;
        if (key == KEY::Down && ctrlPreset > 0) ctrlPreset--;
        if (key == KEY::Up || key == KEY::Down)
          Fpga::SetParam(0x0F, ctrlPresets[ctrlPreset].ctrl);
        if (key == KEY::F3)
        {
          zeroPins = Fpga::ReadQuad(0x20).pos;
          zeroSync = Fpga::ReadSync().pos;
        }
        if (key == KEY::F4)
          MeasureThresholds();
        DrawQuad();
        break;
      default:
        break;
    }
  }

  // ------------------------------------------------------------ web page
  // FPT::Run(group)  runs a group (0..7: the order of the page Tests); it is
  //                  started from the main loop, the answer comes at once:
  //                  0, or -1 while a group runs
  // FPT::Get(id)     0 FPGA version, 1 a group runs (or will), 2 group,
  //                  3 results, 4 passed, 5 failed, 6 groups finished,
  //                  7 the last one was stopped
  // FPT::Result(i)   bulk: the state (0 info, 1 ok, 2 fail), the text
  // FPT::Detect()    where Wave Out is connected: bits 0..3 CH_A..CH_D, bit 4
  //                  CH_B smaller than CH_A (the RC of group B); -1: running
  // FPT::Stop()      ends the running group before its next step
  int webGroup = -1, finished = 0;

  int WebRun(int group)
  {
    if (running || webGroup >= 0 || group < 0 || group > 7)
      return -1;
    webGroup = group;
    return 0;
  }

  int WebGet(int id)
  {
    switch (id)
    {
      case 0: return Fpga::Status() >> 6;
      case 1: return running || webGroup >= 0;
      case 2: return testGroup;
      case 3: return testsRun ? resultCount : 0;
      case 4: return passed;
      case 5: return failed;
      case 6: return finished;
      case 7: return stopRun;
    }
    return -1;
  }

  int webResult, webPos;
  int WebResult(int i)
  {
    int n = 0;
    if (i >= 0 && i < resultCount)
      n = 1 + strlen(results[i].text);
    WEB::Print("{bulk:%d,bps:24}", n);
    webResult = i;
    webPos = 0;
    return WEB::Bulk(n, [](uint8_t* buf, int bytes)
    {
      const TResult& r = results[webResult];
      for (int k = 0; k < bytes; k++, webPos++)
        buf[k] = webPos ? r.text[webPos - 1] : r.state;
    }) ? 0 : -1;
  }

  int WebDetect()
  {
    if (running || webGroup >= 0)
      return -1;
    Wave::Square(1000);
    MeasureThresholds();
    Fpga::ClearEdges();
    SYS::DelayMs(50);
    uint32_t c = Fpga::Edges(0), d = Fpga::Edges(2);
    Wave::Low();
    int swingA = thresholds.maxA - thresholds.minA, swingB = thresholds.maxB - thresholds.minB;
    int mask = (thresholds.validA ? 1 : 0) | (thresholds.validB ? 2 : 0) | (c >= 40 ? 4 : 0) | (d >= 40 ? 8 : 0);
    if (thresholds.valid && swingB * 100 < swingA * 85)
      mask |= 16;
    return mask;
  }

  int WebStop()
  {
    webGroup = -1;
    if (running)
      stopRun = true;
    return 0;
  }

  const WEB::TProc arrWeb[] = {
    { "FPT::Run", (uintptr_t)WebRun }, { "FPT::Get", (uintptr_t)WebGet },
    { "FPT::Result", (uintptr_t)WebResult }, { "FPT::Detect", (uintptr_t)WebDetect },
    { "FPT::Stop", (uintptr_t)WebStop },
  };
}

#ifdef _ARM
__attribute__((__section__(".entry")))
#endif
int _main(void)
{
  LCD::Clear(clrBack);
  DAC::SetMode(DAC::EMode::LogicLow, nullptr, 0);   // releases PA4 (DAC), Wave Out low
  Fpga::Init();
  Wave::Low();
  // inputs as used by the threshold measurement (F4, group B)
  ADC::Enable(true);
  ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, ADC::EResolution::_1V, 40 * 4);
  ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, ADC::EResolution::_1V, 40 * 4);
  AdcFast();
  Fpga::SetParam(0x0F, Fpga::QuadCtrlDefault);
  Fpga::SetThresholds(thresholds.thrA, thresholds.hysA, thresholds.thrB, thresholds.hysB);

  Redraw();
  WEB::Start(6, arrWeb, COUNT(arrWeb));
  uint32_t lastDraw = 0;
  while (true)
  {
    WEB::Poll();
    if (webGroup >= 0)
    {
      testGroup = webGroup;
      testsRun = false;
      page = EPage::Tests;
      Redraw();
      running = true;
      webGroup = -1;
      RunTests();
      finished++;
      DrawTests();
      // a key pressed meanwhile: only F2 (exit, also in the middle of a series)
      if (KEY::GetKey() == KEY::Escape)
        break;
    }
    KEY::EKey key = KEY::GetKey();
    if (key == KEY::Escape)
      break;
    if (key != KEY::None)
      OnKey(key);

    uint32_t now = SYS::GetTick();
    if (now - lastDraw >= 200)
    {
      lastDraw = now;
      if (page == EPage::Edges) DrawEdges(false);
      if (page == EPage::Quad) DrawQuad();
    }
  }

  WEB::Stop();
  Wave::Low();
  Fpga::SetParam(0x0F, Fpga::QuadCtrlDefault);
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in ");
  BIOS::DBG::Print(file);
  BIOS::DBG::Print(" [%d]: %s\n", line, cond);
  while (1);
}
