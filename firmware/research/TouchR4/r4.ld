ENTRY(touch_poll)
SECTIONS {
  .loop 0x9328 : {
    KEEP(*(.poll)) *(.dispatch) *(.text.enable_panel) *(.text.done) *(.rodata.info)
  }
  .constants 0xe6f8 : { *(.text.read_reg) *(.rodata*) }
  .check 0xf83c : { *(.launch) *(.text.detect) }
  /* Unused tail after the original data copy, never inside it. */
  .extra 0xff58 : { *(.init3) *(.text.other_bus) }
  .unexpected : { *(.text*) *(.data*) *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) }
}
ASSERT((touch_poll & ~1)==0x9328,"loop entry")
ASSERT(SIZEOF(.loop)<=0x49c,"loop region overflow")
ASSERT(SIZEOF(.constants)<=0x108,"constant region overflow")
ASSERT(SIZEOF(.check)<=0x160,"check region overflow")
ASSERT(SIZEOF(.extra)<=0xa8,"tail overflow")
ASSERT(SIZEOF(.unexpected)==0,"unexpected sections")
