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
    SetMux(0);
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, (ADC::EResolution)(rangeA & 7), (posA & 255) * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, (ADC::EResolution)(rangeB & 7), (posB & 255) * 4);
    ADC::ConfigureTimebase(arrTime[rate]);
    return 0;
  }
  // 0x1A (A, B at 72 MS/s): the analog switches too, bit 3: both converters on B
  int LaParam(int addr, int value)
  {
    Take();
    if (addr == 0x1A) SetFast((uint8_t)value);
    else Fpga::SetParam((uint8_t)addr, (uint8_t)value);
    return 0;
  }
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

  // ------------------------------------------------------------ settings
  // The page takes the settings of the device when it connects and sends
  // its changes back (the screen of the device shows them, LOGIC.CFG and
  // LOGICDEC.CFG keep them):
  //   LA::Get(id) / LA::Set(id, value): 0 a hash of all settings (the page
  //   reads the others again when it changes: keys of the device), 1 sample
  //   rate (index of arrTime, as LA::Setup), 2 channels on (mask: 1 C, 2 D,
  //   4 A, 8 B; one of arrLanes), 3 pretrigger %, 4 / 5 threshold A / B mV,
  //   6 trigger (0 none, 1 + 2 * lane + falling, 9 the protocol trigger of
  //   the decoder), 7 repeat, 8 gated counters (bits 1..0 X, 3..2 Y, 5..4 G,
  //   6 G falling, 7 continuous, 9..8 X edges, 11..10 Y edges, 12
  //   quadrature, 23..16 filter), 9 (read) 1: LA::Param(0x1A) sets the analog
  //   switches (A, B at 72 MS/s with LAFPGA 9.07)
  //   LA::DecSize() sizeof(Dec::TCfg), LA::DecRead() the decoder as bytes
  //   (bulk), LA::DecWrite(bytes) then the bytes (as GEN::Upload)
  bool gRedraw = false;                 // the main loop draws the screen again
  uint32_t Hash(const uint8_t* p, int n, uint32_t h)
  {
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
  }
  int Get(int id)
  {
    switch (id)
    {
      case 0:
      {
        TMainCfg c;
        GetMain(c);
        uint32_t h = Hash((const uint8_t*)&c, sizeof(c), 2166136261u);
        h = Hash((const uint8_t*)&dc, sizeof(dc), h);
        return (int)(h & 0x7fffffff);
      }
      case 1: return nRate;
      case 2: return arrLanes[nLanes];
      case 3: return arrPre[nPre];
      case 4: return thrMv[0];
      case 5: return thrMv[1];
      case 6: return nTrig;
      case 7: return bRepeat ? 1 : 0;
      case 8: return gcLane[0] | (gcLane[1] << 2) | (gcLane[2] << 4) | (gcFall ? 0x40 : 0) | (gcCont ? 0x80 : 0) |
        (gcEdge[0] << 8) | (gcEdge[1] << 10) | (gcQuad ? 0x1000 : 0) | (gcFlt << 16);
      case 9: return gLaVersion >= LaVersionFast ? 1 : 0;
    }
    return -1;
  }
  int Set(int id, int v)
  {
    TMainCfg c;
    GetMain(c);
    switch (id)
    {
      case 1: c.rate = (int8_t)v; break;
      case 2:
      {
        for (int i = 0; i < LaneSets; i++)
          if (arrLanes[i] == v) c.lanes = (int8_t)i;
        break;
      }
      case 3:
      {
        // the nearest of arrPre
        int best = 0;
        for (int i = 1; i < 5; i++)
          if (abs(arrPre[i] - v) < abs(arrPre[best] - v)) best = i;
        c.pre = (int8_t)best;
        break;
      }
      case 4: case 5: c.thr[id - 4] = v < -500 ? -500 : v > 30000 ? 30000 : v; break;
      case 6: c.trig = (int8_t)v; break;
      case 7: c.repeat = v != 0; break;
      case 8:
        c.gcLane[0] = v & 3; c.gcLane[1] = (v >> 2) & 3; c.gcLane[2] = (v >> 4) & 3;
        c.gcFall = (v >> 6) & 1; c.gcCont = (v >> 7) & 1;
        c.gcEdge[0] = (v >> 8) & 3; c.gcEdge[1] = (v >> 10) & 3; c.gcQuad = (v >> 12) & 1;
        c.gcFlt = (uint8_t)((v >> 16) & 255);
        break;
      default: return -1;
    }
    SetMain(c);
    gRedraw = true;
    return Get(id);
  }
  int DecSize() { return (int)sizeof(Dec::TCfg); }
  int DecRead()
  {
    WEB::Print("{bulk:%d,bps:8}", (int)sizeof(dc));
    s_byte = 0;
    bool ok = WEB::Bulk(sizeof(dc), [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes; i++)
        buf[i] = ((const uint8_t*)&dc)[s_byte++];
    });
    return ok ? 0 : -1;
  }
  Dec::TCfg gDecIn;
  int DecWrite(int bytes)
  {
    if (bytes != (int)sizeof(Dec::TCfg)) return -1;
    WEB::Receive(&gDecIn, bytes);
    return bytes;
  }
  // after the bytes: valid, the decoder of the device
  int DecApply()
  {
    if (gDecIn.magic != Dec::CfgMagic || gDecIn.proto < 0 || gDecIn.proto >= Dec::Protos) return -1;
    dc = gDecIn;
    Sanitize();
    if (nTrig == TrigDec && !DecTrigOn()) nTrig = 0;
    gRedraw = true;
    return 0;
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
    { "LA::Get", (uintptr_t)Get }, { "LA::Set", (uintptr_t)Set },
    { "LA::DecSize", (uintptr_t)DecSize }, { "LA::DecRead", (uintptr_t)DecRead },
    { "LA::DecWrite", (uintptr_t)DecWrite }, { "LA::DecApply", (uintptr_t)DecApply },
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
