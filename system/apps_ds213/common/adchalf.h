#pragma once
// The ADC of the DS203 (AD9288-40) takes 40 MS/s per channel. At 72 MS/s (time
// bases 100 and 200 ns/div) it gave wrong samples: needles next to steep edges.
// FPGA 2.71 (register 0x1A, system/fpga_ds203/scope/AdcHalf.v) runs it at 36 MS/s
// there and puts the mean between two samples. Written after
// ADC::ConfigureTrigger (the trigger mode clears the register) and before
// ADC::Restart. Older FPGA: nothing is written.

#if defined(_ARM) && defined(DS203)
#include "../58_gabmini/source/Oscilloscope/Meas/FpgaRegs.h"

namespace AdcHalf
{
  // bit 0: half rate, bit 1: CH3 / CH4 delayed by the latency of the ADC
  inline void Set(bool fast)
  {
    using namespace Fpga;
    Fpga::Set(Reg::GpioC, PinCd, false);
    Fpga::Set(Reg::GpioC, PinHl, false);
    uint16_t status = BusRead();                // version in bits 15..6
    Fpga::Set(Reg::GpioC, PinHl, true);
    int version = status >> 6;
    if (version >= 271 && version < 900)        // 9xx: logic analyzer
      SetParam(0x1A, fast ? 3 : 2);
  }
}
#else
namespace AdcHalf { inline void Set(bool) {} }
#endif
