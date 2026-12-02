MEMORY
{
/*  rom (rx)  : ORIGIN = 0x0801ed00, LENGTH = 60K*/
  rom (rx) : ORIGIN = 0x08064100, LENGTH = 0x5F00   /* up to logic.elf at 0x08068000 */

  ram (rwx) : ORIGIN = 0x20005200, LENGTH = 16K
  null (rwx): ORIGIN = 0x00001000, LENGTH = 8K
}

/* _estack = ORIGIN(ram)+LENGTH(ram)-0x100; */

SECTIONS
  {
    .text : {
      KEEP(*(.entry))
      *(.text*)        /* Program code */
      *(.rodata*)      /* Read only data */
    } >rom

    .data : {
      *(.data*)        /* Data memory */
/*      *(.dynamic*) */
    } >ram AT >rom

  /* the constructors (kept with --gc-sections, placed as before) */
  .init_array : { KEEP(*(.init_array*)) } >ram AT >rom

  .bss : {
    *(.bss*)         /* Zero-filled run time allocate data memory */
    } >ram

  .rel.plt : { *(.rel.plt)  } > rom
  .plt : { *(.plt) } > rom
  .got : { *(.got.plt) *(.got) } > ram /* relocation fixed by memory write! */
  .dynsym : { *(.dynsym) } > null
  .dynstr : { *(.dynstr) } > null

  }  

