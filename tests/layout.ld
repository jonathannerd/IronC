SECTIONS {
 . = 0x401000;
 .text : { *(.text) }
 . = ALIGN(4096);
 .rodata : { *(.rodata .rodata.*) }
 . = ALIGN(4096);
 .data : { *(.data) }
 .got : { *(.got) }
 .bss : { *(.bss) }
 /DISCARD/ : { *(.comment) *(.note*) }
}
