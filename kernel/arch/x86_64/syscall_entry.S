.text
.globl qos_x86_64_syscall_entry
.type qos_x86_64_syscall_entry, @function

/*
 * MVP syscall entry scaffold.
 *
 * syscall input convention:
 *   rax = syscall number
 *   rdi, rsi, rdx, r10, r8, r9 = syscall args 0..5
 *
 * C dispatch convention:
 *   rdi = nr
 *   rsi = arg0
 *   rdx = arg1
 *   rcx = arg2
 *   r8  = arg3
 *   r9  = arg4
 *   [rsp+8] = arg5
 */
qos_x86_64_syscall_entry:
    pushq %rbp
    movq %rsp, %rbp

    pushq %r9
    pushq %r11
    pushq %rcx

    movq %r8, %r9
    movq %r10, %r8
    movq %rdx, %rcx
    movq %rsi, %rdx
    movq %rdi, %rsi
    movq %rax, %rdi

    call qos_syscall_dispatch

    popq %rcx
    popq %r11
    addq $8, %rsp
    leave
    sysretq
