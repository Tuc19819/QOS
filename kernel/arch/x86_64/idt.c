#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/serial.h>
#include <qos/kernel/x86_64/idt.h>
#include <qos/kernel/x86_64/timer.h>

#define QOS_X86_64_IDT_ENTRIES 256
#define QOS_X86_64_IDT_GATE_INTERRUPT 0x8E
#define QOS_X86_64_KERNEL_CODE_SEGMENT 0x08

extern void qos_x86_64_interrupt_stub_default(void);
extern void qos_x86_64_interrupt_stub_breakpoint(void);
extern void qos_x86_64_interrupt_stub_invalid_opcode(void);
extern void qos_x86_64_interrupt_stub_general_protection(void);
extern void qos_x86_64_interrupt_stub_page_fault(void);
extern void qos_x86_64_interrupt_stub_lapic_timer(void);
extern void qos_x86_64_interrupt_stub_spurious(void);

typedef struct qos_x86_64_idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed)) qos_x86_64_idt_entry_t;

typedef struct qos_x86_64_idtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) qos_x86_64_idtr_t;

static qos_x86_64_idt_entry_t g_idt[QOS_X86_64_IDT_ENTRIES];
static qos_x86_64_idtr_t g_idtr;

static void
qos_x86_64_halt_forever(void)
{
    for (;;) {
        __asm__ volatile("cli; hlt");
    }
}

static void
qos_serial_write_hex64(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";
    char buf[18];
    int i;

    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0; i < 16; ++i) {
        buf[17 - i] = digits[value & 0xFu];
        value >>= 4;
    }
    qos_serial_write_n(buf, sizeof(buf));
}

static void
qos_x86_64_idt_set_gate(int vector, void (*handler)(void))
{
    uintptr_t addr = (uintptr_t)handler;

    g_idt[vector].offset_low = (uint16_t)(addr & 0xFFFFu);
    g_idt[vector].selector = QOS_X86_64_KERNEL_CODE_SEGMENT;
    g_idt[vector].ist = 0;
    g_idt[vector].type_attr = QOS_X86_64_IDT_GATE_INTERRUPT;
    g_idt[vector].offset_mid = (uint16_t)((addr >> 16) & 0xFFFFu);
    g_idt[vector].offset_high = (uint32_t)((addr >> 32) & 0xFFFFFFFFu);
    g_idt[vector].reserved = 0;
}

static void
qos_x86_64_dump_frame(qos_x86_64_interrupt_frame_t *frame)
{
    qos_serial_write(" rip=");
    qos_serial_write_hex64(frame->rip);
    qos_serial_write(" cs=");
    qos_serial_write_hex64(frame->cs);
    qos_serial_write(" rflags=");
    qos_serial_write_hex64(frame->rflags);
    qos_serial_write(" err=");
    qos_serial_write_hex64(frame->error_code);
    qos_serial_write("\n");

    qos_serial_write(" rax="); qos_serial_write_hex64(frame->rax);
    qos_serial_write(" rbx="); qos_serial_write_hex64(frame->rbx);
    qos_serial_write(" rcx="); qos_serial_write_hex64(frame->rcx);
    qos_serial_write(" rdx="); qos_serial_write_hex64(frame->rdx);
    qos_serial_write("\n");

    qos_serial_write(" rsi="); qos_serial_write_hex64(frame->rsi);
    qos_serial_write(" rdi="); qos_serial_write_hex64(frame->rdi);
    qos_serial_write(" rbp="); qos_serial_write_hex64(frame->rbp);
    qos_serial_write(" r8="); qos_serial_write_hex64(frame->r8);
    qos_serial_write("\n");

    qos_serial_write(" r9="); qos_serial_write_hex64(frame->r9);
    qos_serial_write(" r10="); qos_serial_write_hex64(frame->r10);
    qos_serial_write(" r11="); qos_serial_write_hex64(frame->r11);
    qos_serial_write(" r12="); qos_serial_write_hex64(frame->r12);
    qos_serial_write("\n");

    qos_serial_write(" r13="); qos_serial_write_hex64(frame->r13);
    qos_serial_write(" r14="); qos_serial_write_hex64(frame->r14);
    qos_serial_write(" r15="); qos_serial_write_hex64(frame->r15);
    qos_serial_write("\n");
}

static int
qos_x86_64_vector_is_fatal(uint64_t vector)
{
    switch (vector) {
    case QOS_X86_64_VECTOR_INVALID_OPCODE:
    case QOS_X86_64_VECTOR_GENERAL_PROTECTION:
    case QOS_X86_64_VECTOR_PAGE_FAULT:
        return 1;
    default:
        return 0;
    }
}

void
qos_x86_64_interrupt_dispatch(qos_x86_64_interrupt_frame_t *frame)
{
    qos_serial_write("qos: interrupt vector ");
    qos_serial_write_hex64(frame->vector);

    if (frame->vector == QOS_X86_64_VECTOR_PAGE_FAULT) {
        uint64_t cr2;

        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        qos_serial_write(" cr2=");
        qos_serial_write_hex64(cr2);
    }
    qos_serial_write("\n");

    if (frame->vector == QOS_X86_64_VECTOR_LAPIC_TIMER) {
        qos_x86_64_timer_handle_interrupt();
        return;
    }

    qos_x86_64_dump_frame(frame);

    if (frame->vector == QOS_X86_64_VECTOR_SPURIOUS) {
        qos_serial_write("qos: spurious interrupt ignored\n");
        return;
    }

    if (frame->vector == QOS_X86_64_VECTOR_BREAKPOINT) {
        qos_serial_write("qos: breakpoint trap handled\n");
        return;
    }

    if (qos_x86_64_vector_is_fatal(frame->vector)) {
        qos_serial_write("qos: fatal exception, halting\n");
        qos_x86_64_halt_forever();
    }

    qos_serial_write("qos: unhandled nonfatal interrupt\n");
}

void
qos_x86_64_idt_init(void)
{
    int i;

    for (i = 0; i < QOS_X86_64_IDT_ENTRIES; ++i) {
        qos_x86_64_idt_set_gate(i, qos_x86_64_interrupt_stub_default);
    }

    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_BREAKPOINT,
        qos_x86_64_interrupt_stub_breakpoint);
    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_INVALID_OPCODE,
        qos_x86_64_interrupt_stub_invalid_opcode);
    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_GENERAL_PROTECTION,
        qos_x86_64_interrupt_stub_general_protection);
    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_PAGE_FAULT,
        qos_x86_64_interrupt_stub_page_fault);
    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_LAPIC_TIMER,
        qos_x86_64_interrupt_stub_lapic_timer);
    qos_x86_64_idt_set_gate(QOS_X86_64_VECTOR_SPURIOUS,
        qos_x86_64_interrupt_stub_spurious);

    g_idtr.limit = (uint16_t)(sizeof(g_idt) - 1);
    g_idtr.base = (uint64_t)(uintptr_t)&g_idt[0];
}

void
qos_x86_64_idt_load(void)
{
    __asm__ volatile("lidt %0" : : "m"(g_idtr));
}
