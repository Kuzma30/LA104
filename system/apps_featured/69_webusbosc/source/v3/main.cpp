#include <library.h>
#include "terminal.h"
#include "memory.h"
#include "../../../../apps_ds213/58_gabmini/source/Oscilloscope/Meas/FpgaRegs.h"
#include "screen.h"
#include "freqhw.h"
#include "cal.h"
#include "adc.h"
#include "rpc.h"
#include "evaluator.h"
#include "webusb/webusb.h"
//extern "C"  int __cxa_guard_acquire (int *g)  {_ASSERT(0);return 0;}
//extern "C"  void __cxa_guard_release (int *g)  {_ASSERT(0);}

// LA104 fork: small string functions instead of the optimized ones of
// newlib (the program has to fit below logic.elf at 0x08068000)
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
extern "C" void* memcpy(void* d, const void* s, size_t n)
{
  uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s;
  while (n--) *p++ = *q++;
  return d;
}

char command[128] = {0};
char buffer[128];
const char anim[] = "|/-\\|/-\\";
int animphase = 0;

extern "C" void dbg(const char*id)
{
  if (strlen(buffer) < 40)
  {
    strcat(buffer, id);
    if (strlen(buffer) >= 40)
      strcat(buffer, "...");
  }
}

extern "C" void __yield()
{
  EVERY(1000)
  {
    BIOS::LCD::Printf(BIOS::LCD::Width-16, BIOS::LCD::Height-14, RGB565(00ff00), RGB565(404040), "%c", anim[animphase++&7]);
  }
}

usbd_device* _usbd_dev = nullptr;

CEvaluator evaluator;

__attribute__((__section__(".entry")))
int main(void) 
{
  buffer[0] = 0;

  CRect rcClient(0, 0, BIOS::LCD::Width, BIOS::LCD::Height);
  GUI::Background(rcClient, RGB565(404040), RGB565(101010));

  rcClient.bottom = 14;
  GUI::Background(rcClient, RGB565(4040b0), RGB565(404040));
  BIOS::LCD::Print(8, rcClient.top, RGB565(ffffff), RGBTRANS, "WebUsb oscilloscope");

  rcClient.bottom = BIOS::LCD::Height;
  rcClient.top = BIOS::LCD::Height-14;
  BIOS::LCD::Bar(rcClient, RGB565(404040));

  CRect rcWindow(40, 14+80, BIOS::LCD::Width-40, BIOS::LCD::Height-80);
  GUI::Window(rcWindow, RGB565(ffffff));
  BIOS::LCD::Print(rcWindow.left+8, rcWindow.top+2, RGB565(000000), RGBTRANS, "Info");
  BIOS::LCD::Print(rcWindow.left+8, rcWindow.top+22, RGB565(000000), RGBTRANS, "Connect the device to computer,");
  BIOS::LCD::Print(rcWindow.left+8, rcWindow.top+38, RGB565(000000), RGBTRANS, "web/v4/serve.sh, open the page");
  BIOS::LCD::Print(rcWindow.left+8, rcWindow.top+54, RGB565(000080), RGBTRANS, "http://localhost:8203/");

#if defined(DS203)
  // LA104 fork: the computer knows the device as the disk of the OS (it was
  // connected before this program started) and never asks for the WebUSB
  // descriptors. D+ (PA12) driven low for 100 ms: the computer sees a
  // disconnect and enumerates the device again, now as the WebUSB device
  // 1209:db42 (unplugging the cable did the same)
  {
    volatile uint32_t* crh = (volatile uint32_t*)0x40010804;   // GPIOA CRH
    volatile uint32_t* brr = (volatile uint32_t*)0x40010814;   // GPIOA BRR
    volatile uint32_t* cntr = (volatile uint32_t*)0x40005C40;  // USB CNTR
    *cntr = 0x0003;                       // reset, power down: no answers
    uint32_t old = *crh;
    *brr = 1 << 12;
    *crh = (old & ~(0xfu << 16)) | (0x3u << 16);   // PA12 output push-pull, low
    BIOS::SYS::DelayMs(100);
    *crh = old;
  }
#endif
  BIOS::OS::TInterruptHandler isrOld = BIOS::OS::GetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ);
  BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, []() {});
  _usbd_dev = usb_setup();
  cdc_set_receive_callback([](uint8_t* buf, int len)
  {
    memcpy(command, buf, len);
    command[len] = 0;
  });

  BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, []() {
    usbd_poll(_usbd_dev);
  });

  BIOS::KEY::EKey key;
  BIOS::LCD::BufferBegin(CRect(0, 0, 100, 100));

  while ((key = BIOS::KEY::GetKey()) != BIOS::KEY::Escape) 
  {
    if (buffer[0])
    {
      BIOS::LCD::Print(8, BIOS::LCD::Height-14, RGB565(b0b0b0), RGB565(404040), buffer);
      buffer[0] = 0;
    }

    if (command[0])
    {
      int result = evaluator.Evaluate(command);
      command[0] = 0;
      TERMINAL::Print("{ret:%d}", result);
    }
    SCREEN::Loop();
    FHW::Tick();
    EVERY(1000)
    {
      BIOS::LCD::Printf(BIOS::LCD::Width-16, BIOS::LCD::Height-14, RGB565(b0b0b0), RGB565(404040), "%c", anim[animphase++&7]);
    }
  }

  BIOS::DBG::Print("USB end\n");
  BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, isrOld);
  // TODO: reset usb configuration
//  BIOS::USB::InitializeMass();
  return 0;
}

void _HandleAssertion(const char* file, int line, const char* cond)
{
    BIOS::DBG::Print("Assertion failed in %s [%d]: %s\n", file, line, cond);
    while (1);
}

