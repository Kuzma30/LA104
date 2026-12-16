MEMORY
{
  null (rwx): ORIGIN = 0x00001000, LENGTH = 4K
  /* after the calibration (0x0801C000..0x0801FFFF), below the frequency over
     time (0x08026000): shared with the FPGA test (0x08022000..), which is
     flashed again when it is started after the multimeter (and back) */
  rom (rx) : ORIGIN = 0x08020000, LENGTH = 22K
  /* the compiled translation (common/lang.h): DMM.TXT (about 0.6 KB), written by the
     application (a flash page is 2 KB) */
  lang (r) : ORIGIN = 0x08025800, LENGTH = 2K
  /* as the other applications: 0x20004400.., >= 1.5 KB stack below the OS */
  ram (rwx) : ORIGIN = 0x20004400, LENGTH = 0x6200
  /* RAM above the OS (64 KB RAM of the STM32F103VE), zeroed by the loader */
  ramhi (rwx) : ORIGIN = 0x2000C000, LENGTH = 16K
}
SECTIONS
  {
    _addressLang = ORIGIN(lang);
    _addressLangEnd = ORIGIN(lang) + LENGTH(lang);
    .text : {
      _addressRomBegin = .;
      *(.entry)
      *(.text*)        /* Program code */
      *(.rodata*)      /* Read only data */
      _addressRomEnd = .;
    } >rom

    .data : {
      _addressRamBegin = .;
      *(.data*)        /* Data memory */
      *(.dynamic)
    } >ram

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

