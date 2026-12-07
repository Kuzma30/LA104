MEMORY
{
  null (rwx): ORIGIN = 0x00001000, LENGTH = 4K
  /* the region of webusb.elf (up to logic.elf at 0x08068000): the OS writes
     an application into the flash only when it differs from what is there,
     so switching between webusb.elf and webla.elf rewrites these 16 KB, not
     the 144 KB of the oscilloscope. Needs the 512 KB flash of the STM32F103VE. */
  rom (rx) : ORIGIN = 0x08064100, LENGTH = 0x3F00
  /* as the other applications: 0x20004400.., >= 1.5 KB stack below the OS */
  ram (rwx) : ORIGIN = 0x20004400, LENGTH = 0x6200
  /* RAM above the OS (64 KB RAM of the STM32F103VE), zeroed by the loader */
  ramhi (rwx) : ORIGIN = 0x2000C000, LENGTH = 16K
}
SECTIONS
  {
    .text : {
      _addressRomBegin = .;
      KEEP(*(.entry))
      *(.text*)        /* Program code */
      *(.rodata*)      /* Read only data */
      _addressRomEnd = .;
    } >rom

    .data : {
      _addressRamBegin = .;
      *(.data*)        /* Data memory */
    } >ram AT >rom

  /* the constructors (kept with --gc-sections) */
  .init_array : { KEEP(*(.init_array*)) } >ram AT >rom

  .bss_hi (NOLOAD) : {
    *(.bss_hi*)
    } >ramhi

  .bss : {
    *(.bss*)         /* Zero-filled run time allocate data memory */
    _addressRamEnd = .;
    } >ram

  .rel.plt : { *(.rel.plt)  } > rom
  .plt : { *(.plt) } > rom
  .got : { *(.got.plt) *(.got) } > ram /* relocation fixed by memory write! */
  .dynsym : { *(.dynsym) } > null
  .dynstr : { *(.dynstr) } > null
  }
