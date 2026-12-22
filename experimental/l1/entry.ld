ENTRY(_start)
PHDRS { image PT_LOAD FLAGS(5); }
SECTIONS {
  . = 0xc1000000;
  .text : AT(0xa1000000) { *(.text) } :image
  /DISCARD/ : { *(.ARM.attributes) *(.comment) }
}
