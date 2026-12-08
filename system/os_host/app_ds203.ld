/* Define memory regions. */
MEMORY
{
  /* 40 KB with the WebUSB module (source/web): up to fpgaload at 0x08016000 */
  rom (rx) : ORIGIN = 0x0800C000, LENGTH = 40K
  ram (rwx) : ORIGIN = 0x20003000, LENGTH = 34K
}

_estack = ORIGIN(ram)+LENGTH(ram)-0x100;

/* Linker script for Olimex STM32-H103 eval board.
 *
 * Version: 0.1
 *
 *  Copyright 2007 CodeSourcery.
 *
 * The authors hereby grant permission to use, copy, modify, distribute,
 * and license this software and its documentation for any purpose, provided
 * that existing copyright notices are retained in all copies and that this
 * notice is included verbatim in any distributions. No written agreement,
 * license, or royalty fee is required for any of the authorized uses.
 * Modifications to this software may be copyrighted by their authors
 * and need not follow the licensing terms described here, provided that
 * the new terms are clearly indicated on the first page of each file where
 * they apply.
 *
 * Modified by Olimex
 * 2009-04-07: Modified by Piotr Esden-Tempski <piotr@esden.net>
 */

SECTIONS
{
  .  = 0x0;          /* From 0x00000000 */

    .bios 0x08004200 (NOLOAD) : {
      BIOS.o
    }

  .text : {
    _addressRomBegin = .;

    _vectors = .;
    *(.isr_vectors)      /* Vector table */
    _stext = .;
    *(.text*)        /* Program code */
    *(.rodata*)      /* Read only data */

    /* GCC 13+ emits these even with -fno-exceptions; keeping them inside
       .text keeps .data image right behind it */
    *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    *(.eh_frame*)
    /* static constructors, called from Reset_Handler */
    . = ALIGN(4);
    __init_array_start = .;
    KEEP(*(.init_array*))
    __init_array_end = .;
    . = ALIGN(4);
    _etext = .;
  } >rom

  .  = 0x20000000;   /* From 0x20000000 */      

  .data : {
    _addressRamBegin = .;
    _sdata = . ;
    *(.isr_ram_vectors)      /* Vector table */
    *(.data)        /* Data memory */
    _edata = .;
  } >ram AT >rom
  _sidata = LOADADDR(.data);

  /* the RAM of the WebUSB module (source/web): above the stack of the OS,
     below the RAM of the programs at 0x2000C000; zeroed by WEB::Start */
  .webram 0x2000B800 (NOLOAD) : {
    _webram_begin = .;
    *(.webram)
    *web*.o(.bss .bss.* COMMON)
    . = ALIGN(4);
    _webram_end = .;
  }
  ASSERT(_webram_end <= 0x2000C000, "the RAM of the web module is above 0x2000C000")

  .bss : {
    _sbss = .;
    *(.bss)         /* Zero-filled run time allocate data memory */
    _ebss = .;
    _addressRamEnd = .;
  } >ram AT >rom
 
  .addressRomEnd (NOLOAD) : {
    _addressRomEnd = .;  /* Includes pre initialized ram data stored at end of rom */
  } > rom
}  
/*========== end of file ==========*/
