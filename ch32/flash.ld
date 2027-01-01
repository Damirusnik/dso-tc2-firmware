/* A separate CH32F103C8T6 in the place of the original one: boots from flash. Everything in RAM that is not used otherwise is the capture buffer. */
MEMORY { FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 63K  RAM (rwx) : ORIGIN = 0x20000000, LENGTH = 20K }      /* the last KB keeps the settings */
ENTRY(_stack)
_stack = 0x20000600;
SECTIONS {
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .stack (NOLOAD) : { . = . + 0x600; } > RAM              /* below the data: an overflow faults instead of eating variables */
  .data : { _data = .; *(.data*) . = ALIGN(4); _data_end = .; } > RAM AT > FLASH
  _data_load = LOADADDR(.data);
  .bss (NOLOAD) : { _bss = .; *(.bss*) *(COMMON) . = ALIGN(8); _bss_end = .; } > RAM
  _cap = _bss_end; _cap_end = ORIGIN(RAM) + LENGTH(RAM);
  /DISCARD/ : { *(.ARM.exidx*) *(.comment) }
}
