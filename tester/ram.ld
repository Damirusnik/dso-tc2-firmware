/* Upper half of the 128 KB SRAM. The vendor program is stopped by then. */
ENTRY(start)
MEMORY { RAM (rwx) : ORIGIN = 0x20010000, LENGTH = 60K }
SECTIONS {
  .all : { KEEP(*(.vectors)) *(.text*) *(.rodata*) *(.data*) . = ALIGN(4); } > RAM
  .bss (NOLOAD) : { bss_start = .; *(.bss*) *(COMMON) . = ALIGN(4); bss_end = .; } > RAM
  stack_top = 0x20020000;
}
