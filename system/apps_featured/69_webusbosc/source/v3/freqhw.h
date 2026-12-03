// LA104 fork (DS203): the measurement FreqHW of the oscilloscope (gabmini
// MeasCore) for page v4: the edge counters of the FPGA (CH3 / CH4 on 2.62+,
// the comparators of CH1 / CH2 on 2.66+) read from the main loop, reciprocal
// counting: whole periods between two edges / the time between them; the
// gate ends after 1 s with 4 periods, else after 3 s with one period; no edge
// for 5 s gives 0 Hz.
//
// OSC::FreqHw(src, thr, hys): asks for src (0..3), the threshold and the
// hysteresis of the comparator (raw ADC values, CH1 / CH2) and returns the
// last frequency: mHz below 2 MHz, 2e9 + kHz above, -1 no value yet, -2 the
// FPGA has no such counter. A source not asked for 3 s stops.
// An older webusb.elf answers 0 to the first call (this one -1 or -2).

namespace FHW
{
  struct TGate { bool armed; uint32_t c0, t0, cEnd, tEnd, cPrev, tPrev; };
  TGate arrGate[4];
  uint32_t arrStart[4], arrAsked[4];
  int32_t arrValue[4] = {-1, -1, -1, -1};
  uint8_t arrThr[2], arrHys[2];
  int nLevel = -1;

  int Level()
  {
    if (nLevel < 0)
      nLevel = SCREEN::FpgaRead(0x1A) == 0xC0D6 ? 2 : SCREEN::FpgaRead(0x18) == 0xC0D2 ? 1 : 0;
    return nLevel;
  }

  uint32_t Counter(int s)
  {
    static const uint8_t arrSel[4] = {0x40, 0x42, 0x10, 0x14};
    uint32_t lo = SCREEN::FpgaRead(arrSel[s]);     // latches the whole value
    uint32_t hi = SCREEN::FpgaRead(arrSel[s] + 1);
    return Fpga::Gray2Bin((hi << 16) | lo);
  }

  int Get(int s, int thr, int hys)
  {
    if (s < 0 || s > 3)
      return -2;
    if (Level() < (s < 2 ? 2 : 1))
      return -2;
    if (s < 2 && (thr != arrThr[s] || hys != arrHys[s]))
    {
      arrThr[s] = thr;
      arrHys[s] = hys;
      SCREEN::FpgaSet(0x10 + 2 * s, thr);
      SCREEN::FpgaSet(0x11 + 2 * s, hys);
    }
    arrAsked[s] = BIOS::SYS::GetTick();
    return arrValue[s];
  }

  void Tick()
  {
    uint32_t now = BIOS::SYS::GetTick();
    for (int s = 0; s < 4; s++)
    {
      TGate& g = arrGate[s];
      if (!arrAsked[s] || now - arrAsked[s] > 3000)
      {
        arrStart[s] = 0;
        arrValue[s] = -1;
        continue;
      }
      uint32_t n = Counter(s);
      if (!arrStart[s])
      {
        arrStart[s] = now;
        g.armed = false;
        g.cPrev = n;
        g.tPrev = now;
        continue;
      }
      // CH1 / CH2 count both edges: a period is 2 counts
      uint32_t per = s < 2 ? 2 : 1;
      if (n != g.cPrev)
      {
        uint32_t tEdge = g.tPrev + (now - g.tPrev) / 2;
        if (!g.armed)
        {
          g.armed = true;
          g.c0 = g.cEnd = n;
          g.t0 = g.tEnd = tEdge;
        } else if ((n - g.c0) % per == 0)
        {
          g.cEnd = n;
          g.tEnd = tEdge;
        }
      }
      g.cPrev = n;
      g.tPrev = now;
      uint32_t periods = g.armed ? (g.cEnd - g.c0) / per : 0;
      uint32_t span = g.tEnd - g.t0;
      uint32_t wait = now - (g.armed ? g.t0 : arrStart[s]);
      if (periods > 0 && span > 0 && ((span >= 1000 && periods >= 4) || wait >= 3000))
      {
        // mHz = periods * 1e6 / span (ms), kHz above 2 MHz; 32 bit only
        uint32_t q = periods / span, r = periods % span;
        uint32_t hz = q * 1000 + r * 1000 / span;
        if (hz < 2000000)
          arrValue[s] = hz * 1000 + (r * 1000 % span) * 1000 / span;
        else
          arrValue[s] = 2000000000 + hz / 1000;
        g.c0 = g.cEnd;
        g.t0 = g.tEnd;
      } else if (wait >= 5000 && periods == 0)
      {
        arrValue[s] = 0;
        g.armed = false;
        arrStart[s] = now;
      }
    }
  }
}
