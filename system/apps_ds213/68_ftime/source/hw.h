#pragma once
// The edge counters of the DS203 FPGA (2.62+: CH3 / CH4 rising edges, 2.66+:
// CH1 / CH2 comparators, both edges) and a clock for dating them (the
// cycle counter of the Cortex-M3, 72 MHz). Counted in the FPGA all the time,
// exact up to half of its sample clock (36 MHz here: 18 MHz).
// On the PC (renderer of the manual) the functions come from host.cpp.

#include <stdint.h>

namespace Hw
{
  // 0: no counters, 1: CH3 / CH4 (2.62..2.64), 2: also CH1 / CH2 (2.66+)
  int Level();
  // the raw 32-bit counter of a source (CH1..CH4 = 0..3)
  uint32_t Count(int src);
  // CH1 / CH2: the comparator threshold and hysteresis (ADC steps)
  void SetThreshold(int src, uint8_t thr, uint8_t hys);
  // cycles of 72 MHz (32 bits, wraps after 59.6 s)
  uint32_t Cycles();
  // edges of one period counted (CH1 / CH2: both edges)
  inline int EdgesPerPeriod(int src) { return src < 2 ? 2 : 1; }
}

#if defined(_ARM)
#include "../../58_gabmini/source/Oscilloscope/Meas/FpgaRegs.h"

namespace Hw
{
  inline volatile uint32_t& R(uint32_t a) { return *(volatile uint32_t*)a; }

  inline int Level()
  {
    static int level = -1;
    if (level < 0)
    {
      Fpga::Init();
      if (Fpga::Read(0x1B) == 0xC0D8 || Fpga::Read(0x1A) == 0xC0D6)
        level = 2;
      else if (Fpga::Read(0x18) == 0xC0D2)
        level = 1;
      else
        level = 0;
      // the cycle counter: trace enable (DEMCR), CYCCNTENA (DWT_CTRL)
      R(0xE000EDFC) |= 1u << 24;
      R(0xE0001000) |= 1;
    }
    return level;
  }

  inline uint32_t Count(int src)
  {
    static const uint8_t sel[4] = { 0x40, 0x42, 0x10, 0x14 };
    uint32_t lo = Fpga::Read(sel[src]);         // latches the whole value
    uint32_t hi = Fpga::Read(sel[src] + 1);
    return Fpga::Gray2Bin((hi << 16) | lo);
  }

  inline void SetThreshold(int src, uint8_t thr, uint8_t hys)
  {
    Fpga::SetParam(0x10 + 2 * src, thr);
    Fpga::SetParam(0x11 + 2 * src, hys);
  }

  inline uint32_t Cycles() { return R(0xE0001004); }
}
#endif
