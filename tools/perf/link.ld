OUTPUT_ARCH(riscv)
ENTRY(_start)
SECTIONS
{
 . = 0x80000000;
 .text : { KEEP(*(.text.startup.boot)) *(.text .text.*) }
 .rodata : { *(.rodata .rodata.* .srodata .srodata.*) }
 . = ALIGN(4096);
 .data : { *(.data .data.* .sdata .sdata.*) }
 .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) }
}
