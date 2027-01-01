/* Trial program for the original CH32F103C8T6 in the DSO-TC2, 20 KB of SRAM, loaded over SWD. The flash is not touched. */
MEMORY { RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 20K }
ENTRY(entry)
_stack = ORIGIN(RAM) + LENGTH(RAM);
SECTIONS {
  .text : { KEEP(*(.entry)) *(.fill) . = 0x90; KEEP(*(.vec36)) *(.text*) *(.rodata*) . = ALIGN(4); } > RAM
  .data : { *(.data*) . = ALIGN(4); } > RAM
  .bss (NOLOAD) : { _bss = .; *(.bss*) *(COMMON) . = ALIGN(8); _bss_end = .; } > RAM
  _cap = _bss_end; _cap_end = _stack - 1024;
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
