.text

.extern qos_x86_64_interrupt_dispatch

.macro QOS_INTERRUPT_STUB_NOERR name, vector
.globl \name
.type \name, @function
\name:
    pushq $0
    pushq $\vector
    jmp qos_x86_64_interrupt_common
.endm

.macro QOS_INTERRUPT_STUB_ERR name, vector
.globl \name
.type \name, @function
\name:
    pushq $\vector
    jmp qos_x86_64_interrupt_common
.endm

QOS_INTERRUPT_STUB_NOERR qos_x86_64_interrupt_stub_default, 0
QOS_INTERRUPT_STUB_NOERR qos_x86_64_interrupt_stub_breakpoint, 3
QOS_INTERRUPT_STUB_NOERR qos_x86_64_interrupt_stub_invalid_opcode, 6
QOS_INTERRUPT_STUB_ERR   qos_x86_64_interrupt_stub_general_protection, 13
QOS_INTERRUPT_STUB_ERR   qos_x86_64_interrupt_stub_page_fault, 14
QOS_INTERRUPT_STUB_NOERR qos_x86_64_interrupt_stub_lapic_timer, 32
QOS_INTERRUPT_STUB_NOERR qos_x86_64_interrupt_stub_spurious, 255

.globl qos_x86_64_interrupt_common
.type qos_x86_64_interrupt_common, @function
qos_x86_64_interrupt_common:
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rbp
    pushq %rdi
    pushq %rsi
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, %rdi
    call qos_x86_64_interrupt_dispatch

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rsi
    popq %rdi
    popq %rbp
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    addq $16, %rsp
    iretq
