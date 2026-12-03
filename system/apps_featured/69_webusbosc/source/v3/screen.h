// LA104 fork (DS203): the screen of the device while a page (v4) is
// connected: the settings sent by the page (CH1, CH2, time base, trigger,
// peak detection) and the number of captures; the signal itself is on the
// computer. Page v3 draws its own screen with LCD:: commands: then this one
// stops. Peak detection (FPGA 2.68): OSC::SetPeak (as gabmini
// CoreOscilloscope). Software AM of the generator: GEN::Am.

namespace SCREEN
{
  enum { YT = 100 };
  bool bDirty = false, bRemote = false, bLayout = false;
  int arrCouple[2] = {0, 0}, arrRes[2] = {4, 4}, nTime = 9, nTrigType = 1, nTrigSrc = 0, nPeak = 0;
  uint32_t nFrames = 0, nShown = 0;

  const char* const textRes[] = {"50mV", "100mV", "200mV", "500mV", "1V", "2V", "5V", "10V"};
  const char* const textTime[] = {"100ns", "200ns", "500ns", "1us", "2us", "5us", "10us", "20us", "50us",
    "100us", "200us", "500us", "1ms", "2ms", "5ms", "10ms", "20ms", "50ms", "100ms", "200ms", "500ms", "1s"};
  const char* const textTrig[] = {"fall", "rise", "low", "high", "<T0", ">T0", "<T1", ">T1", "none"};

  void DrawText()
  {
    BIOS::LCD::Bar(CRect(0, YT, BIOS::LCD::Width, YT + 64), RGB565(202020));
    int x = 20;
    x += BIOS::LCD::Printf(x, YT + 4, RGB565(ffff00), RGBTRANS, "CH1 %s %s   ", arrCouple[0] ? "AC" : "DC", textRes[arrRes[0] & 7]);
    BIOS::LCD::Printf(x, YT + 4, RGB565(00ffff), RGBTRANS, "CH2 %s %s", arrCouple[1] ? "AC" : "DC", textRes[arrRes[1] & 7]);
    x = 20;
    x += BIOS::LCD::Printf(x, YT + 24, RGB565(ffffff), RGBTRANS, "%s/div   Trig %s CH%d   ", textTime[nTime], textTrig[nTrigType <= 8 ? nTrigType : 8], nTrigSrc + 1);
    if (nPeak)
      BIOS::LCD::Printf(x, YT + 24, RGB565(ff9040), RGBTRANS, "Peak x%d", nPeak);
    BIOS::LCD::Printf(20, YT + 44, RGB565(808080), RGBTRANS, "Captures %d", nFrames);
  }

  void Changed()
  {
    bDirty = true;
  }

  // the main loop: the text when changed, the count once a second
  void Loop()
  {
    if (bRemote || !bDirty)
    {
      if (bRemote || !bLayout || nShown == nFrames)
        return;
      EVERY(1000)
      {
        nShown = nFrames;
        DrawText();
      }
      return;
    }
    if (!bLayout)
    {
      bLayout = true;
      BIOS::LCD::Bar(CRect(0, 14, BIOS::LCD::Width, BIOS::LCD::Height - 14), RGB565(202020));
    }
    bDirty = false;
    nShown = nFrames;
    DrawText();
  }

  // ---------------------------------------------------------------- generator
  // software AM (page v4): MEMORY::buffer holds the wave at full amplitude,
  // the DMA plays this buffer: offset + (wave - offset) * env / 65536
  uint16_t arrAm[1024];
  uint32_t GenAm(int env, int offset, int n)
  {
    const uint16_t* src = (const uint16_t*)MEMORY::GetBufferPtr();
    if (n > 1024) n = 1024;
    for (int i = 0; i < n; i++)
    {
      int v = offset + (((int)src[i] - offset) * env >> 16);
      arrAm[i] = v < 0 ? 0 : v > 0xfff ? 0xfff : v;
    }
    return (uint32_t)arrAm;
  }

  // ---------------------------------------------------------------- FPGA
  // the register access of the oscilloscope (gabmini Meas/FpgaRegs.h, the
  // timing and the line states SYS expects)
  static inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }
  __attribute__((noinline)) static void FpgaSet(uint8_t a, uint8_t v) { Fpga::Init(); Fpga::SetParam(a, v); }
  __attribute__((noinline)) static uint16_t FpgaRead(uint8_t sel) { Fpga::Init(); return Fpga::Read(sel); }

  // OSC::SetPeak(K, P, T): peak detection over K fast samples of P clocks
  // (72 MHz) each, the trigger time T (samples) x K; K < 2: off. After
  // ConfigureTimebase / ConfigureTrigger (they reset it). Returns 1, or 2
  // when the FPGA is older than 2.68 (nothing changed).
  int SetPeak(int k, int p, int t)
  {
    if (FpgaRead(0x1B) != 0xC0D8)
      return 2;
    int n = k > 1 ? k - 1 : 0;
    if (n)
    {
      Reg(0x40012C28) = 0;          // TIM1_PSC: the sampling clock
      Reg(0x40012C2C) = p - 1;      // TIM1_ARR
      Reg(0x40012C34) = p / 2;      // TIM1_CCR1
      Reg(0x40012C24) = 0;          // TIM1_CNT
      uint32_t tk = (uint32_t)t * (uint32_t)k;
      FpgaSet(0x02, tk & 0xff);
      FpgaSet(0x03, (tk >> 8) & 0xff);
      FpgaSet(0x0C, (tk >> 16) & 0xff);
      FpgaSet(0x0D, tk >> 24);
    }
    FpgaSet(0x06, 0xff);            // depth 4095 words
    FpgaSet(0x07, 0x0f);
    FpgaSet(0x0A, n & 0xff);
    FpgaSet(0x0B, n >> 8);
    nPeak = n ? k : 0;
    Changed();
    return 1;
  }
}
