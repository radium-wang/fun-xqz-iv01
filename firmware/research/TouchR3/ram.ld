ENTRY(ram_start)
MEMORY { SRAM (rwx) : ORIGIN = 0x20001000, LENGTH = 0x800 }
SECTIONS {
  .text : { KEEP(*(.entry)) *(.text*) *(.rodata*) . = ALIGN(32); } > SRAM
  .bss (NOLOAD) : { __zero = .; *(.bss*) *(COMMON) . = ALIGN(4); __end = .; } > SRAM
  .data : { *(.data*) } > SRAM
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) }
}
ASSERT(SIZEOF(.data)==0,"entry has no static initializers")
ASSERT((ram_start & ~1)==ORIGIN(SRAM),"bad SRAM entry")
ASSERT(__end <= 0x20001800,"leave 6 KiB for stack")
