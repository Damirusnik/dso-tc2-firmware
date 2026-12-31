/* The same program loaded into SRAM over SWD, for trying it out without touching the flash. */
MEMORY { RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 144K }
ENTRY(entry)
_stack = 0x20001000;
SECTIONS {
  .stack (NOLOAD) : { . = . + 0x1000; } > RAM
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > RAM
  .data : { _data = .; *(.data*) . = ALIGN(4); _data_end = .; } > RAM
  _data_load = _data;
  .bss (NOLOAD) : { _bss = .; *(.bss*) *(COMMON) . = ALIGN(8); _bss_end = .; } > RAM
  _cap = _bss_end; _cap_end = ORIGIN(RAM) + LENGTH(RAM);
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
