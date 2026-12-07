// webla: logic analyzer and digital generator of the DS203 for the web page
// (70_webla/web). WebUSB 1209:db42 with the text RPC of 69_webusbosc v3
// (NS::Func(args); -> {ret:N}); the page does the work, this program gives
// it the hardware:
//
//   LA::Load()            LAFPGA.BIN into the FPGA (66_logic): its version
//                         (901 .. 903), 0 no file, -1 configuration failed
//   LA::Restore()         the oscilloscope image back (also at the exit)
//   LA::Setup(rate, rangeA, posA, rangeB, posB)
//                         ADC on, inputs A / B (DC, range, position 0..255),
//                         time base of the sample rate index (72 MHz / div)
//   LA::Param(addr, val)  a register of the image (66_logic StartCapture)
//   LA::Arm()             starts the capture (ADC::Restart)
//   LA::Status()          status word: 5 start, 4 empty, 3 full, 2 ready
//   LA::Ptr(sel)          pointer register 0x50 / 0x51 (two equal reads)
//   LA::Read(skip, n)     n words after skip ones: {bulk:3n,bps:24} and the
//                         words, 3 bytes each (18 bits, la.h)
//   CAL::Load()           MINICAL.CFG (thresholds of A / B on the page)
//   GEN::Upload(bytes)    the next bytes from the page are runs (wave.h)
//   GEN::Sum()            sum of the uploaded bytes (check)
//   GEN::Play(runs, div, cycles, idle, delayMs)
//   GEN::Square(psc, arr, ccr), GEN::Level(l), GEN::Stop(), GEN::State()
//   MEM::Read32 / Write32 / Read / GetBufferSize (as webusb.elf; 2048: the
//                         page checks that the answers are in step)
//
// The screen shows what the page did. Escape (F2): the oscilloscope image
// back, the generator off, the USB disk of the OS back, the exit.

#include <library.h>
#include "../../69_webusbosc/source/v3/terminal.h"
#include "../../69_webusbosc/source/v3/memory.h"
#include "../../69_webusbosc/source/v3/cal.h"
#include "../../../apps_ds213/66_logic/source/fpga.h"
#include "wave.h"

// small string functions instead of the optimized ones of newlib
extern "C" int strcmp(const char* a, const char* b)
{
  while (*a && *a == *b) { a++; b++; }
  return (uint8_t)*a - (uint8_t)*b;
}
extern "C" char* strchr(const char* s, int c)
{
  for (; ; s++) { if (*s == (char)c) return (char*)s; if (!*s) return nullptr; }
}
extern "C" char* strcpy(char* d, const char* s)
{
  char* r = d;
  while ((*d++ = *s++)) {}
  return r;
}

namespace
{
  inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }
  enum : uint32_t {
    RCC_AHBENR = 0x40021014, RCC_APB1ENR = 0x4002101C,
    DMA2_ISR = 0x40020400, DMA2_IFCR = 0x40020404,
    DMA2_CCR4 = 0x40020444, DMA2_CNDTR4 = 0x40020448, DMA2_CPAR4 = 0x4002044C, DMA2_CMAR4 = 0x40020450,
    TIM7_CR1 = 0x40001400, TIM7_DIER = 0x4000140C, TIM7_SR = 0x40001410, TIM7_EGR = 0x40001414,
    TIM7_CNT = 0x40001424, TIM7_PSC = 0x40001428, TIM7_ARR = 0x4000142C,
    TIM4_EGR = 0x40000814, TIM4_PSC = 0x40000828, TIM4_ARR = 0x4000082C, TIM4_CCR1 = 0x40000834,
    GPIOA_CRL = 0x40010800, GPIOB_BSRR = 0x40010C10, GPIOB_ODR = 0x40010C0C, DAC_CR = 0x40007400,
    NVIC_ISER1 = 0xE000E104, NVIC_ICER1 = 0xE000E184,
    HT = 1u << 14, TC = 1u << 13,       // DMA2 channel 4
    IrqBit = 1u << (59 - 32)            // DMA2_Channel4_5: IRQ 59
  };

  // ------------------------------------------------------------ state for the screen
  int gLaVersion = 0;                   // of the loaded image, 0 none
  uint32_t gReads = 0, gPlays = 0;
  bool gDirty = true;
}

// ------------------------------------------------------------ logic analyzer
namespace LA
{
  // time bases of the sample rates (66_logic arrTime / arrDiv: 72 MHz / div)
  const float arrTime[] = { 200e-9f, 500e-9f, 1e-6f, 2e-6f, 5e-6f, 10e-6f, 20e-6f, 50e-6f,
    100e-6f, 200e-6f, 500e-6f, 1e-3f, 2e-3f, 5e-3f, 10e-3f, 20e-3f, 50e-3f, 100e-3f,
    200e-3f, 500e-3f, 1.0f };
  enum { Rates = sizeof(arrTime) / sizeof(arrTime[0]) };

  int Load()
  {
    using namespace BIOS;
    if (FAT::Open("LAFPGA.BIN", FAT::IoRead) != FAT::EOk)
      return 0;
    uint32_t size = FAT::GetFileSize();
    if (size < 30000 || size > 140000)
    {
      FAT::Close();
      return 0;
    }
    Fpga::ConfigBegin();
    uint32_t sent = 0;
    bool ok = true;
    while (sent < size && ok)
    {
      if (FAT::Read(CAL::arrSector) != FAT::EOk) { ok = false; break; }
      int n = size - sent < 512 ? (int)(size - sent) : 512;
      Fpga::ConfigData(CAL::arrSector, n);
      sent += n;
    }
    bool done = Fpga::ConfigEnd();
    FAT::Close();
    int v = Fpga::Status() >> 6;
    gLaVersion = ok && done && v >= 901 && v <= 999 ? v : 0;   // 9.03: encoder counters
    gDirty = true;
    return gLaVersion ? gLaVersion : -1;
  }

  // the oscilloscope image back from the flash
  int Restore()
  {
    Fpga::ConfigBegin();
    const uint8_t* p = (const uint8_t*)Fpga::FlashBase;
    for (int i = 0; i < Fpga::ImageSize; i += 4096)
      Fpga::ConfigData(p + i, Fpga::ImageSize - i < 4096 ? Fpga::ImageSize - i : 4096);
    bool ok = Fpga::ConfigEnd();
    gLaVersion = 0;
    gDirty = true;
    return ok;
  }

  int Setup(int rate, int rangeA, int posA, int rangeB, int posB)
  {
    using namespace BIOS;
    if (rate < 0 || rate >= Rates) return -1;
    ADC::Enable(true);
    ADC::ConfigureInput(ADC::EInput::CH1, ADC::ECouple::DC, (ADC::EResolution)(rangeA & 7), (posA & 255) * 4);
    ADC::ConfigureInput(ADC::EInput::CH2, ADC::ECouple::DC, (ADC::EResolution)(rangeB & 7), (posB & 255) * 4);
    ADC::ConfigureTimebase(arrTime[rate]);
    return 0;
  }

  int Param(int addr, int value)
  {
    Fpga::SetParam((uint8_t)addr, (uint8_t)value);
    return 0;
  }

  int Arm()
  {
    BIOS::ADC::Restart(0);
    return 0;
  }

  int Status()
  {
    return Fpga::Status();
  }

  // pointers while the capture may still run: two equal reads
  int Ptr(int sel)
  {
    uint16_t v = Fpga::ReadSelected((uint8_t)sel), w;
    for (int i = 0; i < 4; i++)
    {
      w = Fpga::ReadSelected((uint8_t)sel);
      if (w == v) break;
      v = w;
    }
    return v;
  }

  int s_byte = 0;
  uint32_t s_word = 0;

  int Read(int skip, int n)
  {
    if (n < 0) n = 0;
    if (n > 4096) n = 4096;
    TERMINAL::Print("{bulk:%d,bps:24}", n * 3);
    BIOS::ADC::Get();                   // the output register: previous word
    for (int i = 0; i < skip; i++)
      BIOS::ADC::Get();
    s_byte = 0;
    bool ok = TERMINAL::BulkTransfer(n * 3, [](uint8_t* buf, int bytes)
    {
      for (int i = 0; i < bytes; i++)
      {
        if (s_byte == 0)
        {
          uint32_t v = BIOS::ADC::Get();
          s_word = ((v >> 16) & 3) << 16 | (v & 0xffff);
        }
        buf[i] = (uint8_t)(s_word >> (8 * s_byte));
        if (++s_byte == 3) s_byte = 0;
      }
    });
    gReads++;
    gDirty = true;
    return ok ? 0 : -1;
  }
}

// ------------------------------------------------------------ generator
namespace GEN
{
  uint16_t arrRuns[Wave::MaxRuns];
  __attribute__((section(".bss_hi"))) uint32_t arrTab[2 * Wave::Half];
  Wave::TStream st;
  // 0 idle, 1 playing, 2 square, 3 waiting for the start, 4 just ended
  volatile int state = 0;
  volatile int stopAfter = -1;
  volatile bool under = false;
  uint32_t startAt = 0, startDiv = 0;
  int lastLevel = 0;

  // upload of the runs (the receive callback of USB)
  volatile uint8_t* upPtr = nullptr;
  volatile int upLeft = 0;
  uint32_t upSum = 0;

  void StopDma()
  {
    Reg(NVIC_ICER1) = IrqBit;
    Reg(DMA2_CCR4) = 0;
    Reg(TIM7_CR1) = 0x84;
    Reg(DMA2_IFCR) = 0xF000;
  }

  // PB6 a GPIO output at a level (BIOS: DAC off, TIM4 and TIM7 stopped)
  int Level(int level)
  {
    StopDma();
    BIOS::DAC::SetMode(level ? BIOS::DAC::EMode::LogicHigh : BIOS::DAC::EMode::LogicLow, nullptr, 0);
    lastLevel = level ? 1 : 0;
    state = 0;
    gDirty = true;
    return 0;
  }

  int Stop()
  {
    int level = state == 1 || state == 4 ? (int)((Reg(GPIOB_ODR) >> 6) & 1) : st.idle;
    return Level(level);
  }

  // DMA2 channel 4 (half / complete): fills the half just played
  void Irq()
  {
    uint32_t isr = Reg(DMA2_ISR);
    if ((isr & HT) && (isr & TC))
      under = true;                     // a half was missed
    for (int h = 0; h < 2; h++)
    {
      uint32_t flag = h ? TC : HT;
      if (!(isr & flag)) continue;
      Reg(DMA2_IFCR) = flag;
      if (stopAfter > 0 && --stopAfter == 0)
      {
        // the table ended with the idle level, the port keeps it; the
        // main loop gives PB6 back to the BIOS (no BIOS call here)
        StopDma();
        state = 4;
        return;
      }
      st.Fill(arrTab + h * Wave::Half, Wave::Half);
      if (st.end && stopAfter < 0) stopAfter = 2;
    }
  }

  void Start()
  {
    uint32_t div = startDiv;
    Level(st.idle);                     // the line at the idle level until the first tick
    stopAfter = -1;
    under = false;
    st.Fill(arrTab, Wave::Half);
    if (st.end) stopAfter = 1;
    st.Fill(arrTab + Wave::Half, Wave::Half);
    if (st.end && stopAfter < 0) stopAfter = 2;

    Reg(RCC_AHBENR) |= 2;               // DMA2
    Reg(RCC_APB1ENR) |= 0x20;           // TIM7
    Reg(DMA2_CPAR4) = GPIOB_BSRR;
    Reg(DMA2_CMAR4) = (uint32_t)(uintptr_t)arrTab;
    Reg(DMA2_CNDTR4) = 2 * Wave::Half;
    Reg(DMA2_IFCR) = 0xF000;
    // priority very high, 32 bit to 32 bit, memory increment, circular, to
    // the peripheral, interrupts half / complete
    Reg(DMA2_CCR4) = 0x3A90 | 0x20 | 0x06;
    uint32_t psc = (div - 1) / 65536 + 1, arr = (div + psc / 2) / psc;
    Reg(TIM7_CR1) = 0x84;               // stopped, update request only by overflow
    Reg(TIM7_PSC) = psc - 1;
    Reg(TIM7_ARR) = arr - 1;
    Reg(TIM7_CNT) = 0;
    Reg(TIM7_EGR) = 1;                  // load the prescaler (no DMA request: URS)
    Reg(TIM7_SR) = 0;
    Reg(TIM7_DIER) |= 0x100;            // DMA request on update
    BIOS::OS::SetInterruptVector(BIOS::OS::IDMA2_Channel4_5_IRQ, Irq);
    Reg(NVIC_ISER1) = IrqBit;
    Reg(DMA2_CCR4) |= 1;
    state = 1;
    gPlays++;
    gDirty = true;
    Reg(TIM7_CR1) = 0x85;
  }

  int Upload(int bytes)
  {
    if (bytes < 0 || bytes > (int)sizeof(arrRuns))
      return -1;
    if (state == 1 || state == 3)
      Stop();
    upSum = 0;
    upPtr = (volatile uint8_t*)arrRuns;
    upLeft = bytes;
    return bytes;
  }

  int Sum()
  {
    return upLeft ? -1 : (int)upSum;
  }

  int Play(int runs, int div, int cycles, int idle, int delayMs)
  {
    if (runs < 1 || runs > Wave::MaxRuns || div < Wave::MinDiv || cycles < 0)
      return -1;
    if (state == 1 || state == 3)
      Stop();
    st.Init(arrRuns, runs, (uint32_t)cycles, idle ? 1 : 0);
    startDiv = (uint32_t)div;
    if (delayMs > 0)
    {
      startAt = BIOS::SYS::GetTick() + (uint32_t)delayMs;
      state = 3;
      return 0;
    }
    Start();
    return 0;
  }

  // square wave by TIM4 channel 1 on PB6 (66_logic GenSquare)
  int Square(int psc, int arr, int ccr)
  {
    if (psc < 1 || psc > 65536 || arr < 4 || arr > 65536)
      return -1;
    StopDma();
    // PA4 (DAC) released: it is tied to PB6 on the board
    Reg(GPIOA_CRL) = (Reg(GPIOA_CRL) & ~(0xfu << 16)) | (0x4u << 16);
    Reg(DAC_CR) &= ~0x1fffu;
    BIOS::DAC::SetMode(BIOS::DAC::EMode::Square, nullptr, 0);
    BIOS::DAC::SetFrequency(1000);
    BIOS::DAC::SetDuty(50);
    Reg(TIM4_ARR) = arr - 1;
    Reg(TIM4_PSC) = psc - 1;
    Reg(TIM4_CCR1) = ccr;
    Reg(TIM4_EGR) = 1;
    state = 2;
    gDirty = true;
    return 0;
  }

  // bits 0..1 state (0 idle, 1 playing, 2 square, 3 waiting), bit 2
  // underrun, bits 8.. cycles played
  int State()
  {
    return (state == 4 ? 0 : state) | (under ? 4 : 0) | (int)(st.done << 8);
  }

  void Loop()
  {
    if (state == 3 && (int32_t)(BIOS::SYS::GetTick() - startAt) >= 0)
      Start();
    if (state == 4)
      Level(st.idle);
  }
}

// ------------------------------------------------------------ RPC
namespace RPC
{
  uint32_t GetProcAddress(char* command)
  {
    struct TFn { const char* name; uint32_t fn; };
    static const TFn arrFn[] = {
      { "LA::Load", (uint32_t)LA::Load }, { "LA::Restore", (uint32_t)LA::Restore },
      { "LA::Setup", (uint32_t)LA::Setup }, { "LA::Param", (uint32_t)LA::Param },
      { "LA::Arm", (uint32_t)LA::Arm }, { "LA::Status", (uint32_t)LA::Status },
      { "LA::Ptr", (uint32_t)LA::Ptr }, { "LA::Read", (uint32_t)LA::Read },
      { "CAL::Load", (uint32_t)CAL::Load },
      { "GEN::Upload", (uint32_t)GEN::Upload }, { "GEN::Sum", (uint32_t)GEN::Sum },
      { "GEN::Play", (uint32_t)GEN::Play }, { "GEN::Square", (uint32_t)GEN::Square },
      { "GEN::Level", (uint32_t)GEN::Level }, { "GEN::Stop", (uint32_t)GEN::Stop },
      { "GEN::State", (uint32_t)GEN::State },
      { "MEM::Read32", (uint32_t)MEMORY::Read32 }, { "MEM::Write32", (uint32_t)MEMORY::Write32 },
      { "MEM::Read", (uint32_t)MEMORY::Read }, { "MEM::GetBufferSize", (uint32_t)MEMORY::GetBufferSize },
      { "DBG::Print", (uint32_t)BIOS::DBG::Print },
    };
    for (const TFn& f : arrFn)
      if (strcmp(command, f.name) == 0)
        return f.fn;
    return 0;
  }
}

#include "../../69_webusbosc/source/v3/evaluator.h"
#include "../../69_webusbosc/source/v3/usbexit.h"

// ------------------------------------------------------------ main
char command[128] = {0};
usbd_device* _usbd_dev = nullptr;
CEvaluator evaluator;

extern "C" void dbg(const char*) {}
extern "C" void __yield() {}

namespace
{
  const uint16_t clrBack = RGB565(101820), clrText = RGB565(ffffff), clrDim = RGB565(8090a0),
    clrOk = RGB565(40ff60), clrWarn = RGB565(ffc040);

  void DrawFrame()
  {
    using namespace BIOS;
    LCD::Bar(CRect(0, 0, LCD::Width, LCD::Height), clrBack);
    LCD::Bar(CRect(0, 0, LCD::Width, 16), RGB565(2050a0));
    LCD::Print(8, 1, clrText, RGBTRANS, "WebUSB logic analyzer + generator");
    LCD::Print(16, 40, clrText, RGBTRANS, "Connect the USB cable, run web/la/serve.sh");
    LCD::Print(16, 58, clrText, RGBTRANS, "(Windows: serve.bat) and open");
    LCD::Print(16, 76, RGB565(80c0ff), RGBTRANS, "http://localhost:8204/");
    LCD::Print(16, 200, clrDim, RGBTRANS, "Inputs: A, B (threshold), C, D");
    LCD::Print(16, 218, clrDim, RGBTRANS, "Output: Wave Out (3.3 V)   Esc: exit");
  }

  void DrawStatus()
  {
    using namespace BIOS;
    LCD::Bar(CRect(0, 110, LCD::Width, 180), clrBack);
    if (gLaVersion)
      LCD::Printf(16, 114, clrOk, RGBTRANS, "LAFPGA.BIN %d.%02d loaded", gLaVersion / 100, gLaVersion % 100);
    else
      LCD::Print(16, 114, clrWarn, RGBTRANS, "oscilloscope image (page not connected)");
    LCD::Printf(16, 134, clrText, RGBTRANS, "Captures read: %d", gReads);
    static const char* const text[] = { "off", "playing", "square wave", "waiting", "off" };
    LCD::Printf(16, 154, clrText, RGBTRANS, "Generator: %s, %d sequences%s", text[GEN::state <= 4 ? GEN::state : 0], gPlays,
      GEN::under ? ", underrun" : "");
  }
}

__attribute__((__section__(".entry")))
int main(void)
{
  DrawFrame();

  // the computer knows the device as the disk of the OS: D+ (PA12) low for
  // 100 ms, it enumerates the device again, now as WebUSB 1209:db42
  // (69_webusbosc v3)
  {
    volatile uint32_t* crh = (volatile uint32_t*)0x40010804;   // GPIOA CRH
    volatile uint32_t* brr = (volatile uint32_t*)0x40010814;   // GPIOA BRR
    volatile uint32_t* cntr = (volatile uint32_t*)0x40005C40;  // USB CNTR
    *cntr = 0x0003;
    uint32_t old = *crh;
    *brr = 1 << 12;
    *crh = (old & ~(0xfu << 16)) | (0x3u << 16);
    BIOS::SYS::DelayMs(100);
    *crh = old;
  }
  BIOS::OS::TInterruptHandler isrOld = BIOS::OS::GetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ);
  BIOS::OS::TInterruptHandler isrDma = BIOS::OS::GetInterruptVector(BIOS::OS::IDMA2_Channel4_5_IRQ);
  BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, []() {});
  _usbd_dev = usb_setup();
  cdc_set_receive_callback([](uint8_t* buf, int len)
  {
    // the runs of GEN::Upload come as raw bytes
    if (GEN::upLeft > 0)
    {
      int n = len < GEN::upLeft ? len : GEN::upLeft;
      for (int i = 0; i < n; i++)
      {
        GEN::upPtr[i] = buf[i];
        GEN::upSum += buf[i];
      }
      GEN::upPtr += n;
      GEN::upLeft -= n;
      return;
    }
    if (len > (int)sizeof(command) - 1) len = sizeof(command) - 1;
    memcpy(command, buf, len);
    command[len] = 0;
  });
  BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, []() {
    usbd_poll(_usbd_dev);
  });

  uint32_t lastDraw = 0;
  while (BIOS::KEY::GetKey() != BIOS::KEY::Escape)
  {
    if (command[0])
    {
      int result = evaluator.Evaluate(command);
      command[0] = 0;
      TERMINAL::Print("{ret:%d}", result);
    }
    GEN::Loop();
    if (gDirty && BIOS::SYS::GetTick() - lastDraw > 300)
    {
      gDirty = false;
      lastDraw = BIOS::SYS::GetTick();
      DrawStatus();
    }
  }

  GEN::Level(0);
  BIOS::OS::SetInterruptVector(BIOS::OS::IDMA2_Channel4_5_IRQ, isrDma);
  if (gLaVersion)
    LA::Restore();
  // the USB disk of the OS back (usbexit.h)
  USBEXIT::Restore(isrOld);
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
  BIOS::DBG::Print("Assertion failed in %s [%d]: %s\n", file, line, cond);
  while (1);
}
