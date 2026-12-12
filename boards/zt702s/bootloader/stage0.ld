/* Stage 0 in the last page of the factory window (BOOTLOADER.md): the header at the page's start, the code from the
   address the hook calls (stage0_entry first), the hold's records from 0x080D1C00. Nothing initialises RAM for it. */
MEMORY {
  HEADER (r)  : ORIGIN = 0x080D1800, LENGTH = 0x17C
  CODE (rx)   : ORIGIN = 0x080D197C, LENGTH = 0x284
}
ENTRY(stage0_entry)
SECTIONS
{
  .header : { KEEP(*(.header)) } > HEADER
  .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) . = ALIGN(4); } > CODE
  .data : { *(.data*) *(.bss*) *(COMMON) } > CODE
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.ARM.attributes) *(.comment) *(.note*) }
  ASSERT(SIZEOF(.data) == 0, "stage 0 must have no .data or .bss: nothing initialises them")
  ASSERT(stage0_entry == ORIGIN(CODE), "the hook calls stage0_entry at STAGE0_ENTRY")
}
