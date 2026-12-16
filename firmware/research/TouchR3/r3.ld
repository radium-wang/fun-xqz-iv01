ENTRY(touch_poll)
SECTIONS {
  /* R2 calls 0x9328 from both normal and startup loops. This replaces
     the UART maintenance command reader only, not GPIO polling or TX. */
  .loop 0x9328 : {
    KEEP(*(.poll)) *(.dispatch) *(.text.read_reg) *(.text.enable_panel) *(.text.done)
  }
  /* Constants use only the console-specific number parser before E800. */
  .constants 0xe6f8 : { *(.rodata*) }
  /* Former command names and formats. Keep F99C, which is also used by USB. */
  .check 0xf83c : { *(.init3) *(.text.detect) }
  .unexpected : { *(.text*) *(.data*) *(.bss*) *(COMMON) }
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) }
}
ASSERT((touch_poll & ~1)==0x9328,"loop entry")
ASSERT(SIZEOF(.loop)<=0x49c,"loop region overflow")
ASSERT(SIZEOF(.constants)<=0x108,"constant region overflow")
ASSERT(SIZEOF(.check)<=0x160,"check region overflow")
ASSERT(SIZEOF(.unexpected)==0,"unexpected sections")
