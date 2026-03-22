ENTRY(qos_x86_64_kernel_entry)

SECTIONS
{
    . = 1M;

    .text : ALIGN(4K) {
        *(.text.boot)
        *(.text*)
    }

    .rodata : ALIGN(4K) {
        *(.rodata*)
    }

    .data : ALIGN(4K) {
        *(.data*)
    }

    .bss : ALIGN(4K) {
        *(COMMON)
        *(.bss*)
        *(.bss.stack)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
        *(.eh_frame*)
    }
}
