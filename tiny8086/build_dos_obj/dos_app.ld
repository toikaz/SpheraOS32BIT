SECTIONS {
    .text 0x18000000 : {
        *(.entry)
        *(.text*)
        *(.rdata*)
        *(.rodata*)
    }
    .data ALIGN(16) : {
        *(.data*)
    }
    .bss ALIGN(16) : {
        ___bss_start = .;
        *(.bss*)
        *(COMMON)
        ___bss_end = .;
    }
    /DISCARD/ : { *(.reloc) *(.eh_frame) *(.comment) }
}
