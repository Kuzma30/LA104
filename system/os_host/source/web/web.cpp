// BIOS::WEB: the WebUSB link of the programs of the DS203 to the web page
// (system/web), one copy in the OS for all of them.
//
// A program calls Start(app, procs, count) at its start: the USB disk of the
// factory SYS gives way to the WebUSB device 1209:db42 (landing page
// localhost:8203); Poll() in its main loop evaluates a command of the page
// ("NS::Func(args);", answer "{ret:N}"), Stop() at the exit gives the disk
// back. The page asks SYS::App for the program and shows its page.
//
// Built in: SYS::App(), SYS::Web() (version of this interface), MEM::Read32,
// MEM::Write32, MEM::GetBufferSize (2048: the page checks that the answers
// are in step), CAL::Load() (MINICAL.CFG into the shared FAT buffer, its
// address or 0). The functions of the program come after these.
//
// Arguments: integers (decimal, -decimal, 0x hex) and "strings", up to 6;
// every function is called as int f(uint32_t x 6): with AAPCS a function
// that takes fewer arguments ignores the rest.
//
// The RAM of the module is the section .webram at 0x2000B800 (2 KB above
// the stack of the OS, below the RAM of the programs at 0x2000C000): zeroed
// at Start. Its code came from 69_webusbosc v3 (webusb.c, opencm3.c of
// Gabriel Valky's WebUSB oscilloscope), the exit from usbexit.h.

#include "../bios/Bios.h"
#include <string.h>
#include <stdarg.h>
#include "web_usb.h"

#include "../../library/spf/spf.h"
extern "C" void dbg(char*) {}

extern uint8_t _webram_begin[], _webram_end[];

namespace BIOS
{
namespace WEB
{
  namespace
  {
    enum { Version = 1, CommandSize = 128 };
    // FAT shared buffer for CAL::Load
    // the RAM of the module is not zeroed at the start of the OS: valid
    // only with the magic number
    enum : uint32_t { Magic = 0x57454231 };
    struct TState
    {
      uint32_t magic;
      bool active;
      int app;
      const TProc* procs;
      int count;
      usbd_device* dev;
      OS::TInterruptHandler isrOld;
      volatile bool pending;
      char command[CommandSize];
      volatile uint8_t* rxPtr;
      volatile int rxLeft;
      volatile uint32_t rxSum;
    };
    TState s __attribute__((section(".webram")));

    inline volatile uint32_t& Reg(uint32_t a) { return *(volatile uint32_t*)a; }

    void Detach()
    {
      // D+ (PA12) low for 100 ms: the computer sees a disconnect
      uint32_t old = Reg(0x40010804);
      Reg(0x40010814) = 1 << 12;
      Reg(0x40010804) = (old & ~(0xfu << 16)) | (0x3u << 16);
      SYS::DelayMs(100);
      Reg(0x40010804) = old;
    }

    void OnReceive(uint8_t* buf, int len)
    {
      if (s.rxLeft > 0)
      {
        int n = len < s.rxLeft ? len : s.rxLeft;
        for (int i = 0; i < n; i++)
        {
          s.rxPtr[i] = buf[i];
          s.rxSum += buf[i];
        }
        s.rxPtr += n;
        s.rxLeft -= n;
        return;
      }
      if (s.pending)
        return;                         // one command at a time (the page waits)
      if (len > CommandSize - 1)
        len = CommandSize - 1;
      memcpy(s.command, buf, len);
      s.command[len] = 0;
      s.pending = true;
    }

    void OnInterrupt()
    {
      if (s.dev)
        usbd_poll(s.dev);
    }

    // ------------------------------------------------------------ built in
    int BiApp() { return s.app; }
    int BiWeb() { return Version; }
    int BiRead32(uint32_t a) { return *(volatile uint32_t*)a; }
    int BiWrite32(uint32_t a, uint32_t v) { *(volatile uint32_t*)a = v; return 0; }
    int BiBufferSize() { return 2048; }
    // MINICAL.CFG (65_minical): the first 512 bytes in the shared buffer
    int BiCalLoad()
    {
      uint8_t* buf = (uint8_t*)FAT::GetSharedBuffer();
      if (!buf || FAT::Open("MINICAL.CFG", FAT::IoRead) != FAT::EOk)
        return 0;
      bool ok = FAT::Read(buf) == FAT::EOk;
      FAT::Close();
      return ok ? (int)(uintptr_t)buf : 0;
    }
    const TProc arrBuiltIn[] = {
      { "SYS::App", (uintptr_t)BiApp }, { "SYS::Web", (uintptr_t)BiWeb },
      { "MEM::Read32", (uintptr_t)BiRead32 }, { "MEM::Write32", (uintptr_t)BiWrite32 },
      { "MEM::GetBufferSize", (uintptr_t)BiBufferSize }, { "CAL::Load", (uintptr_t)BiCalLoad },
    };

    uintptr_t Find(const char* name)
    {
      for (const TProc& p : arrBuiltIn)
        if (strcmp(p.name, name) == 0)
          return p.proc;
      for (int i = 0; i < s.count; i++)
        if (strcmp(s.procs[i].name, name) == 0)
          return s.procs[i].proc;
      return 0;
    }

    // "Name(1, -2, 0x1f, \"text\");" -> the result of the call
    int Evaluate(char* c)
    {
      char* p = strchr(c, '(');
      if (!p)
        return -1;
      *p++ = 0;
      uintptr_t fn = Find(c);
      if (!fn)
        return -2;
      uint32_t a[6] = {0, 0, 0, 0, 0, 0};
      int n = 0;
      while (n < 6)
      {
        while (*p == ' ' || *p == ',') p++;
        if (!*p || *p == ')') break;
        if (*p == '"')
        {
          char* str = ++p;
          while (*p && *p != '"') p++;
          if (*p) *p++ = 0;
          a[n++] = (uint32_t)(uintptr_t)str;
          continue;
        }
        bool neg = *p == '-';
        if (neg) p++;
        uint32_t v = 0;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X'))
        {
          for (p += 2; ; p++)
          {
            char ch = *p;
            int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
            if (d < 0) break;
            v = v * 16 + d;
          }
        }
        else
          while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        if (*p && *p != ' ' && *p != ',' && *p != ')')
          return -3;                    // not a number (floats: not supported)
        a[n++] = neg ? (uint32_t)-(int32_t)v : v;
      }
      typedef int (*TFn)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
      return ((TFn)(fn | 1))(a[0], a[1], a[2], a[3], a[4], a[5]);
    }

    bool WaitReady()
    {
      uint32_t t0 = SYS::GetTick();
      while (SYS::GetTick() - t0 < 200)
        if (cdc_transmitReady())
          return true;
      return false;
    }
  }

  bool Active() { return s.magic == Magic && s.active; }

  bool Start(int app, const TProc* procs, int count)
  {
    if (Active())
      Stop();
    memset(_webram_begin, 0, _webram_end - _webram_begin);
    s.magic = Magic;
    s.app = app;
    s.procs = procs;
    s.count = count;
    Reg(0x40005C40) = 0x0003;           // USB CNTR: reset, power down
    Detach();
    s.isrOld = OS::GetInterruptVector(OS::IUSB_LP_CAN_RX0_IRQ);
    OS::SetInterruptVector(OS::IUSB_LP_CAN_RX0_IRQ, []() {});
    s.dev = usb_setup();
    cdc_set_receive_callback(OnReceive);
    OS::SetInterruptVector(OS::IUSB_LP_CAN_RX0_IRQ, OnInterrupt);
    s.active = true;
    return true;
  }

  bool Poll()
  {
    if (!Active() || !s.pending)
      return false;
    int r = Evaluate(s.command);
    s.pending = false;
    Print("{ret:%d}", r);
    return true;
  }

  int Print(const char* fmt, ...)
  {
    if (!Active())
      return 0;
    char buf[80];
    va_list args;
    va_start(args, fmt);
    int n = vsprintf(buf, fmt, args);
    va_end(args);
    if (n <= 0 || n > (int)sizeof(buf) - 1)
      return 0;
    if (!WaitReady())
      return 0;
    cdc_transmit((uint8_t*)buf, n);
    return n;
  }

  bool Bulk(int length, void (*fill)(uint8_t* buffer, int bytes))
  {
    if (!Active())
      return false;
    uint8_t buffer[CDC_MAX_USB_PACKET_SIZE];
    bool zlp = length && (length % CDC_MAX_USB_PACKET_SIZE == 0);
    while (length > 0)
    {
      int n = length < CDC_MAX_USB_PACKET_SIZE ? length : CDC_MAX_USB_PACKET_SIZE;
      if (!WaitReady())
        return false;
      fill(buffer, n);
      cdc_transmit(buffer, n);
      length -= n;
    }
    if (zlp && (!WaitReady() || !cdc_transmit(buffer, 0)))
      return false;
    return true;
  }

  void Receive(void* buffer, int bytes)
  {
    s.rxSum = 0;
    s.rxPtr = (volatile uint8_t*)buffer;
    s.rxLeft = bytes;
  }

  int ReceiveSum()
  {
    return s.rxLeft ? -1 : (int)s.rxSum;
  }

  // the USB disk of SYS back (69_webusbosc usbexit.h): the interrupt off,
  // the peripheral reset, the vector back, a disconnect, SYS __USB_Init
  void Stop()
  {
    if (!Active())
      return;
    Reg(0xE000E180) = 1u << 20;         // NVIC ICER0: USB_LP_CAN_RX0
    Reg(0x40005C40) = 0x0003;
    Reg(0x40005C44) = 0;
    Reg(0x40005C4C) = 0;
    s.dev = nullptr;
    OS::SetInterruptVector(OS::IUSB_LP_CAN_RX0_IRQ, s.isrOld);
    Detach();
    ((void (*)(void))0x0800426D)();     // SYS __USB_Init (bios/ds203/BIOS.s)
    Reg(0x40005C44) = 0;
    Reg(0xE000E100) = 1u << 20;         // NVIC ISER0
    s.active = false;
  }
}
}
