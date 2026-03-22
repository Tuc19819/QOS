#ifndef QOS_KERNEL_X86_64_IDT_H
#define QOS_KERNEL_X86_64_IDT_H

#include <stdint.h>

enum {
    QOS_X86_64_VECTOR_BREAKPOINT = 3,
    QOS_X86_64_VECTOR_INVALID_OPCODE = 6,
    QOS_X86_64_VECTOR_GENERAL_PROTECTION = 13,
    QOS_X86_64_VECTOR_PAGE_FAULT = 14,
    QOS_X86_64_VECTOR_LAPIC_TIMER = 32,
    QOS_X86_64_VECTOR_SPURIOUS = 255
};

typedef struct qos_x86_64_interrupt_frame {
    uint64_t r15;
    uint64_t r14;
    uint64_t r13;
    uint64_t r12;
    uint64_t r11;
    uint64_t r10;
    uint64_t r9;
    uint64_t r8;
    uint64_t rsi;
    uint64_t rdi;
    uint64_t rbp;
    uint64_t rdx;
    uint64_t rcx;
    uint64_t rbx;
    uint64_t rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
} qos_x86_64_interrupt_frame_t;

void qos_x86_64_idt_init(void);
void qos_x86_64_idt_load(void);
void qos_x86_64_interrupt_dispatch(qos_x86_64_interrupt_frame_t *frame);

#endif
