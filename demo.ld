/* SPDX-License-Identifier: Apache-2.0 */
ENTRY(packet)
EXTERN(record)
MEMORY {
  FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 16K
  RAM (rw) : ORIGIN = 0x20000000, LENGTH = 4K
}
SECTIONS {
  .text : { *(.text .text.*) } > FLASH
  .rodata : { *(.rodata .rodata.*) } > FLASH
  .data : { KEEP(*(.data .data.*)) } > RAM AT> FLASH
  .bss (NOLOAD) : { KEEP(*(.bss .bss.*)) } > RAM
  /DISCARD/ : { *(.comment .note.* .eh_frame .ARM.exidx* .ARM.extab*) }
}
