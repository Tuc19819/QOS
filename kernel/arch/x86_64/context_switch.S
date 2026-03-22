.text

.globl qos_arch_context_switch
.type qos_arch_context_switch, @function
qos_arch_context_switch:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, (%rdi)
    movq (%rsi), %rsp

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret

.globl qos_arch_cpu_idle
.type qos_arch_cpu_idle, @function
qos_arch_cpu_idle:
    hlt
    ret
