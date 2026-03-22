.section .bss.stack, "aw", @nobits
.align 16
.globl qos_x86_64_boot_stack
qos_x86_64_boot_stack:
    .skip 16384
.globl qos_x86_64_boot_stack_top
qos_x86_64_boot_stack_top:

.text
.globl qos_x86_64_kernel_entry
.type qos_x86_64_kernel_entry, @function

/*
 * Kernel entry for x86_64 handoff from the bootloader.
 * rdi is expected to contain a pointer to qos_boot_info_t.
 */
qos_x86_64_kernel_entry:
    xorq %rbp, %rbp
    movq %rdi, %r12
    leaq qos_x86_64_boot_stack_top(%rip), %rsp
    andq $-16, %rsp
    movq %r12, %rdi
    call qos_kernel_main

1:
    hlt
    jmp 1b
