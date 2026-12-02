// LA104 fork (DS203): the screen of the device while a page (v4) is
// connected: the settings sent by the page (CH1, CH2, time base, trigger,
// peak detection) and a preview of the last transfer with all four channels.
// Page v3 draws its own screen with LCD:: commands: then this one stops.
// Peak detection (FPGA 2.68): OSC::SetPeak (as gabmini CoreOscilloscope).

namespace SCREEN
{
  enum { X0 = 10, W = 380, Y0 = 18, H = 128, YC = Y0 + H + 6, YD = YC + 14, YB = YD + 12, YT = 196 };
  // per column: min / max of CH1 and CH2, levels seen on CH3 / CH4
  // (bit 0: C high, 1: C low, 2: D high, 3: D low)
  uint8_t colA[W][2], colB[W][2], colD[W];
  int nTotal = 1, nIndex = 0, nLast = -1;
  bool bWave = false, bDirty = false, bRemote = false, bLayout = false;
  int arrCouple[2] = {0, 0}, arrRes[2] = {4, 4}, nTime = 9, nTrigType = 1, nTrigSrc = 0, nPeak = 0;
  uint32_t nFrames = 0;

  const char* const textRes[] = {"50mV", "100mV", "200mV", "500mV", "1V", "2V", "5V", "10V"};
  const char* const textTime[] = {"100ns", "200ns", "500ns", "1us", "2us", "5us", "10us", "20us", "50us",
    "100us", "200us", "500us", "1ms", "2ms", "5ms", "10ms", "20ms", "50ms", "100ms", "200ms", "500ms", "1s"};
  const char* const textTrig[] = {"\\ fall", "/ rise", "low", "high", "<T low", ">T low", "<T high", ">T high", "none"};

  void Begin(int samples)
  {
    nTotal = samples > 0 ? samples : 1;
    nIndex = 0;
    nLast = -1;
  }

  void Sample(uint32_t v)
  {
    int c = (int)((uint32_t)nIndex++ * W / (uint32_t)nTotal);
    if (c >= W)
      return;
    uint8_t a = v & 0xff, b = (v >> 8) & 0xff;
    uint8_t d = ((v >> 16) & 1 ? 1 : 2) | ((v >> 17) & 1 ? 4 : 8);
    if (c != nLast)
    {
      nLast = c;
      colA[c][0] = colA[c][1] = a;
      colB[c][0] = colB[c][1] = b;
      colD[c] = d;
    } else
    {
      if (a < colA[c][0]) colA[c][0] = a;
      if (a > colA[c][1]) colA[c][1] = a;
      if (b < colB[c][0]) colB[c][0] = b;
      if (b > colB[c][1]) colB[c][1] = b;
      colD[c] |= d;
    }
  }

  void End()
  {
    // columns without a sample (fewer samples than columns): the previous one
    for (int c = 1; c < W; c++)
      if (c > nLast)
      {
        colA[c][0] = colA[c - 1][0]; colA[c][1] = colA[c - 1][1];
        colB[c][0] = colB[c - 1][0]; colB[c][1] = colB[c - 1][1];
        colD[c] = colD[c - 1];
      }
    bWave = true;
    nFrames++;
  }

  static void VLine(int x, int y0, int y1, uint16_t c)
  {
    BIOS::LCD::Bar(CRect(x, y0, x + 1, y1 + 1), c);
  }

  static void Lane(int x, int y, uint8_t d, uint16_t c)
  {
    // high and low seen: an edge (full height), else the level
    if ((d & 3) == 3) VLine(x, y, y + 8, c);
    else VLine(x, (d & 1) ? y : y + 8, (d & 1) ? y : y + 8, c);
  }

  void DrawWave()
  {
    for (int c = 0; c < W; c++)
    {
      int x = X0 + c;
      VLine(x, Y0, YB, RGB565(000000));
      if ((c % 38) == 0)
        for (int y = Y0; y <= Y0 + H; y += 16)
          VLine(x, y, y, RGB565(404040));
      if (!bWave)
        continue;
      VLine(x, Y0 + H - colB[c][1] / 2, Y0 + H - colB[c][0] / 2, RGB565(00ffff));
      VLine(x, Y0 + H - colA[c][1] / 2, Y0 + H - colA[c][0] / 2, RGB565(ffff00));
      if (!nPeak)
      {
        Lane(x, YC, colD[c], RGB565(ff6090));
        Lane(x, YD, colD[c] >> 2, RGB565(70e070));
      }
    }
  }

  void DrawText()
  {
    BIOS::LCD::Bar(CRect(0, YT, BIOS::LCD::Width, YT + 30), RGB565(202020));
    int x = 8;
    x += BIOS::LCD::Printf(x, YT, RGB565(ffff00), RGBTRANS, "CH1 %s %s  ", arrCouple[0] ? "AC" : "DC", textRes[arrRes[0] & 7]);
    x += BIOS::LCD::Printf(x, YT, RGB565(00ffff), RGBTRANS, "CH2 %s %s  ", arrCouple[1] ? "AC" : "DC", textRes[arrRes[1] & 7]);
    if (nPeak)
      BIOS::LCD::Print(x, YT, RGB565(b0b0b0), RGBTRANS, "CH3 CH4: -");
    else
    {
      x += BIOS::LCD::Print(x, YT, RGB565(ff6090), RGBTRANS, "CH3  ");
      BIOS::LCD::Print(x, YT, RGB565(70e070), RGBTRANS, "CH4");
    }
    x = 8;
    x += BIOS::LCD::Printf(x, YT + 15, RGB565(ffffff), RGBTRANS, "%s/div  Trig %s CH%d  ", textTime[nTime], textTrig[nTrigType <= 8 ? nTrigType : 8], nTrigSrc + 1);
    if (nPeak)
      x += BIOS::LCD::Printf(x, YT + 15, RGB565(ff9040), RGBTRANS, "Peak x%d  ", nPeak);
    BIOS::LCD::Printf(x, YT + 15, RGB565(808080), RGBTRANS, "%d", nFrames);
  }

  void Changed()
  {
    bDirty = true;
  }

  // the main loop: the layout once, then the text when changed and the
  // preview at most 4 times a second
  void Loop()
  {
    if (bRemote || !bDirty && !bWave)
      return;
    if (!bLayout)
    {
      bLayout = true;
      BIOS::LCD::Bar(CRect(0, 14, BIOS::LCD::Width, BIOS::LCD::Height - 14), RGB565(202020));
      DrawWave();
    }
    if (bDirty)
    {
      bDirty = false;
      DrawText();
    }
    EVERY(250)
    {
      if (bWave)
      {
        DrawWave();
        DrawText();
      }
    }
  }

  // ---------------------------------------------------------------- FPGA
  static inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }
  enum : uint32_t { GPIOA_BSRR = 0x40010810, GPIOA_BRR = 0x40010814, GPIOC_BSRR = 0x40011010, GPIOC_BRR = 0x40011014,
    SCK = 1 << 6, SDA = 1 << 7, C_D = 1 << 4, H_L = 1 << 5 };

  // FPGA register write (SendByte of SYS, as gabmini FpgaBus)
  static void SendByte(uint8_t n)
  {
    Reg(GPIOA_BSRR) = SCK;
    for (int i = 0; i < 8; i++)
    {
      Reg((n << i) & 0x80 ? GPIOA_BSRR : GPIOA_BRR) = SDA;
      Reg(GPIOA_BRR) = SCK;
      Reg(GPIOA_BSRR) = SCK;
    }
    Reg(GPIOA_BRR) = SDA;
    Reg(GPIOA_BRR) = SCK;
    Reg(GPIOA_BSRR) = SDA;
  }
  static void FpgaSet(uint8_t a, uint8_t v)
  {
    Reg(GPIOC_BSRR) = H_L;
    SendByte(a);
    Reg(GPIOC_BRR) = H_L;
    SendByte(v);
  }
  static uint16_t FpgaRead(uint8_t sel)
  {
    FpgaSet(5, sel);
    Reg(GPIOC_BSRR) = C_D;
    __asm volatile ("dsb" ::: "memory");
    uint16_t n = *(volatile uint16_t*)0x64000000;
    Reg(GPIOC_BRR) = C_D;
    return n;
  }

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
