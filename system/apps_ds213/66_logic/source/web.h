#pragma once
// The web page of the logic analyzer (system/web/la) through the WebUSB
// module of the OS (BIOS::WEB, app 2): the functions of webla.elf, now in
// logic.elf. The page sets up a capture with the registers of LAFPGA.BIN
// (LA::Setup / Param / Arm), reads the words (LA::Read), counts encoders
// (LA::Param(0x17), LA::Ptr(0x60..)) and plays its generator signals as
// runs (GEN::Upload / Play, common/wave.h: DMA2 channel 4, the half filled
// in its interrupt). While the page works the analyzer of the device stays
// idle (status "web"); a key gives it back.
//
// Included in main.cpp after the generator (GenOff, GenLevel, gGenTab).

#include "../../common/wave.h"

namespace Web
{
  bool gOwns = false;                   // the page did the last capture setup
  uint32_t gReads = 0;

  void Take()
  {
    if (!gOwns)
    {
      gOwns = true;
      eRun = Idle;
      Status(clrOk, "web");
    }
  }

  // ------------------------------------------------------------ analyzer
  int LaLoad() { return gLaVersion; }   // loaded at the start of logic.elf
  int LaRestore() { return 1; }         // logic.elf loads the oscilloscope image at its exit
  int LaSetup(int rate, int rangeA, int posA, int rangeB, int posB)
  {
    if (rate < 0 || rate >= Rates) return -1;
    Take();
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, (ADC::EResolution)(rangeA & 7), (posA & 255) * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, (ADC::EResolution)(rangeB & 7), (posB & 255) * 4);
    ADC::ConfigureTimebase(arrTime[rate]);
    return 0;
  }
  int LaParam(int addr, int value) { Take(); Fpga::SetParam((uint8_t)addr, (uint8_t)value); return 0; }
  int LaArm() { Take(); ADC::Restart(0); return 0; }
  int LaStatus() { return Fpga::Status(); }
  int LaPtr(int sel) { return ReadStable((uint8_t)sel); }
  int s_byte;
  uint32_t s_word;
  int LaRead(int skip, int n)
  {
    if (n < 0) n = 0;
    if (n > 4096) n = 4096;
    WEB::Print("{bulk:%d,bps:24}", n * 3);
    ADC::Get();                         // the output register: the previous word
    for (int i = 0; i < skip; i++)
      ADC::Get();
    s_byte = 0;
    bool ok = WEB::Bulk(n * 3, [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes; i++)
      {
        if (s_byte == 0)
        {
          uint32_t v = ADC::Get();
          s_word = ((v >> 16) & 3) << 16 | (v & 0xffff);
        }
        buf[i] = (uint8_t)(s_word >> (8 * s_byte));
        if (++s_byte == 3) s_byte = 0;
      }
    });
    gReads++;
    return ok ? 0 : -1;
  }

  // ------------------------------------------------------------ generator
  // the runs in the memory of the decoded frames (16 KB: 8192 runs; the
  // frames of the screen are decoded again when the device takes over), the
  // circular table in gGenTab (2 x 512 words)
  enum { Half = 512 };
  uint16_t* Runs() { return (uint16_t*)gFrames; }
  const int MaxRuns = (int)(sizeof(gFrames) / 2) < Wave::MaxRuns ? (int)(sizeof(gFrames) / 2) : Wave::MaxRuns;
  Wave::TStream st;
  volatile int gState = 0;              // 0 idle, 1 playing, 2 square, 3 waiting, 4 just ended
  volatile int gStopAfter = -1;
  volatile bool gUnder = false;
  uint32_t gStartAt = 0, gDiv = 0;
  enum : uint32_t { NVIC_ISER1 = 0xE000E104, NVIC_ICER1 = 0xE000E184, IrqBit = 1u << (59 - 32),
    HT = 1u << 14, TC = 1u << 13 };

  void StopDma()
  {
    Reg(NVIC_ICER1) = IrqBit;
    GenStopDma();
    Reg(DMA2_IFCR) = 0xF000;
  }
  int GenLevelW(int level)
  {
    StopDma();
    gSqOn = false; gFireAt = 0;
    GenLevel(level ? 1 : 0);
    gState = 0;
    return 0;
  }
  int GenStopW()
  {
    int level = gState == 1 || gState == 4 ? (int)((Reg(GPIOB_ODR) >> 6) & 1) : st.idle;
    return GenLevelW(level);
  }
  void Irq()
  {
    uint32_t isr = Reg(DMA2_ISR);
    if ((isr & HT) && (isr & TC)) gUnder = true;
    for (int h = 0; h < 2; h++)
    {
      uint32_t flag = h ? TC : HT;
      if (!(isr & flag)) continue;
      Reg(DMA2_IFCR) = flag;
      if (gStopAfter > 0 && --gStopAfter == 0)
      {
        StopDma();
        gState = 4;                     // the main loop gives PB6 back to the BIOS
        return;
      }
      st.Fill(gGenTab + h * Half, Half);
      if (st.end && gStopAfter < 0) gStopAfter = 2;
    }
  }
  void Start()
  {
    GenLevelW(st.idle);
    gStopAfter = -1;
    gUnder = false;
    st.Fill(gGenTab, Half);
    if (st.end) gStopAfter = 1;
    st.Fill(gGenTab + Half, Half);
    if (st.end && gStopAfter < 0) gStopAfter = 2;
    GenStart(2 * Half, gDiv, 0x20, st.idle, st.idle);
    // the half / complete interrupts of DMA2 channel 4
    OS::SetInterruptVector(OS::IDMA2_Channel4_5_IRQ, Irq);
    Reg(DMA2_IFCR) = 0xF000;
    Reg(DMA2_CCR4) |= 0x06;
    Reg(NVIC_ISER1) = IrqBit;
    gState = 1;
  }
  int GenUpload(int bytes)
  {
    if (bytes < 0 || bytes > MaxRuns * 2) return -1;
    if (gState == 1 || gState == 3) GenStopW();
    gVcdWorkOk = false;                 // gFrames are the runs now
    gFrameN = 0;
    WEB::Receive(Runs(), bytes);
    return bytes;
  }
  int GenSum() { return WEB::ReceiveSum(); }
  int GenPlay(int runs, int div, int cycles, int idle, int delayMs)
  {
    if (runs < 1 || runs > MaxRuns || div < Wave::MinDiv || cycles < 0) return -1;
    if (gState == 1 || gState == 3) GenStopW();
    st.Init(Runs(), runs, (uint32_t)cycles, idle ? 1 : 0);
    gDiv = (uint32_t)div;
    if (delayMs > 0) { gStartAt = SYS::GetTick() + (uint32_t)delayMs; gState = 3; return 0; }
    Start();
    return 0;
  }
  int GenSquareW(int psc, int arr, int ccr)
  {
    if (psc < 1 || psc > 65536 || arr < 4 || arr > 65536) return -1;
    StopDma();
    Reg(GPIOA_CRL) = (Reg(GPIOA_CRL) & ~(0xfu << 16)) | (0x4u << 16);
    Reg(DAC_CR) &= ~0x1fffu;
    DAC::SetMode(DAC::EMode::Square, nullptr, 0);
    DAC::SetFrequency(1000);
    DAC::SetDuty(50);
    Reg(TIM4_ARR) = arr - 1;
    Reg(TIM4_PSC) = psc - 1;
    Reg(TIM4_CCR1) = ccr;
    Reg(TIM4_EGR) = 1;
    gState = 2;
    return 0;
  }
  int GenState() { return (gState == 4 ? 0 : gState) | (gUnder ? 4 : 0) | (int)(st.done << 8); }

  const WEB::TProc arrProcs[] = {
    { "LA::Load", (uintptr_t)LaLoad }, { "LA::Restore", (uintptr_t)LaRestore },
    { "LA::Setup", (uintptr_t)LaSetup }, { "LA::Param", (uintptr_t)LaParam },
    { "LA::Arm", (uintptr_t)LaArm }, { "LA::Status", (uintptr_t)LaStatus },
    { "LA::Ptr", (uintptr_t)LaPtr }, { "LA::Read", (uintptr_t)LaRead },
    { "GEN::Upload", (uintptr_t)GenUpload }, { "GEN::Sum", (uintptr_t)GenSum },
    { "GEN::Play", (uintptr_t)GenPlay }, { "GEN::Square", (uintptr_t)GenSquareW },
    { "GEN::Level", (uintptr_t)GenLevelW }, { "GEN::Stop", (uintptr_t)GenStopW },
    { "GEN::State", (uintptr_t)GenState },
  };

  OS::TInterruptHandler gIsrDma = nullptr;
  void Begin()
  {
    gIsrDma = OS::GetInterruptVector(OS::IDMA2_Channel4_5_IRQ);
    WEB::Start(2, arrProcs, sizeof(arrProcs) / sizeof(arrProcs[0]));
  }
  // in the main loop
  void Loop()
  {
    if (gState == 3 && (int32_t)(SYS::GetTick() - gStartAt) >= 0) Start();
    if (gState == 4) GenLevelW(st.idle);
  }
  // a key of the device: the analyzer is the device's again
  void Release()
  {
    if (!gOwns) return;
    gOwns = false;
    if (!gVcdWorkOk && gHave) RunDecoder();
  }
  void End()
  {
    if (gState) GenLevelW(0);
    OS::SetInterruptVector(OS::IDMA2_Channel4_5_IRQ, gIsrDma);
    WEB::Stop();
  }
}
