#pragma once
// LA104 fork (DS203): the USB disk of the OS back when a WebUSB program
// (webusb.elf, webla.elf) ends.
//
// The OS of the DS203 has no USB stack of its own (DISABLE_USB): the disk is
// the mass storage of the factory SYS, its interrupt handler is __USB_Istr
// of SYS. A WebUSB program takes the USB peripheral for its own stack
// (opencm3: own buffer table, endpoints, address). Giving back only the
// interrupt vector left the SYS handler with a peripheral it did not set
// up while the computer still talked to the WebUSB device: the interrupt
// came again and again and the OS never got to the file manager.
//
// Here: the USB interrupt off, the peripheral reset and powered down, the
// vector of the OS back, D+ low for 100 ms (the computer sees a
// disconnect), then SYS __USB_Init (as the OS at its start, HardwareInit)
// sets up the mass storage again and the interrupt is enabled.

namespace USBEXIT
{
  // SYS of the DS203: the entry table at 0x08004200 (os_host bios/ds203/BIOS.s:
  // __USB_Init = BIOS + 0x6D, thumb)
  typedef void (*TSysFn)(void);
  const uint32_t SysUsbInit = 0x0800426D;

  inline void Restore(BIOS::OS::TInterruptHandler isrOld)
  {
    volatile uint32_t* iser0 = (volatile uint32_t*)0xE000E100;
    volatile uint32_t* icer0 = (volatile uint32_t*)0xE000E180;
    volatile uint32_t* cntr = (volatile uint32_t*)0x40005C40;   // USB CNTR
    volatile uint32_t* istr = (volatile uint32_t*)0x40005C44;   // USB ISTR
    volatile uint32_t* daddr = (volatile uint32_t*)0x40005C4C;  // USB DADDR
    const uint32_t usbIrq = 1u << 20;                           // USB_LP_CAN_RX0

    *icer0 = usbIrq;
    *cntr = 0x0003;                     // force reset, power down
    *istr = 0;
    *daddr = 0;
    BIOS::OS::SetInterruptVector(BIOS::OS::IUSB_LP_CAN_RX0_IRQ, isrOld);

    // a disconnect for the computer: D+ (PA12) low
    volatile uint32_t* crh = (volatile uint32_t*)0x40010804;   // GPIOA CRH
    volatile uint32_t* brr = (volatile uint32_t*)0x40010814;   // GPIOA BRR
    uint32_t old = *crh;
    *brr = 1 << 12;
    *crh = (old & ~(0xfu << 16)) | (0x3u << 16);
    BIOS::SYS::DelayMs(100);
    *crh = old;

    ((TSysFn)SysUsbInit)();
    *istr = 0;
    *iser0 = usbIrq;
  }
}
