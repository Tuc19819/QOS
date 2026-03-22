#include <stdint.h>

#include <qos/kernel/sched.h>
#include <qos/kernel/serial.h>
#include <qos/kernel/x86_64/idt.h>
#include <qos/kernel/x86_64/timer.h>

#define QOS_X86_64_MSR_APIC_BASE 0x1B
#define QOS_X86_64_APIC_BASE_MASK 0xFFFFF000u
#define QOS_X86_64_APIC_ENABLE (1u << 11)

#define QOS_X86_64_LAPIC_REG_EOI 0x0B0
#define QOS_X86_64_LAPIC_REG_SVR 0x0F0
#define QOS_X86_64_LAPIC_REG_LVT_TIMER 0x320
#define QOS_X86_64_LAPIC_REG_INITIAL_COUNT 0x380
#define QOS_X86_64_LAPIC_REG_CURRENT_COUNT 0x390
#define QOS_X86_64_LAPIC_REG_DIVIDE_CONFIG 0x3E0

#define QOS_X86_64_LAPIC_SVR_ENABLE 0x100
#define QOS_X86_64_LAPIC_TIMER_PERIODIC (1u << 17)

#define QOS_X86_64_PIC1_DATA 0x21
#define QOS_X86_64_PIC2_DATA 0xA1

static volatile uint64_t g_timer_ticks;
static uintptr_t g_lapic_base;
static uint8_t g_scheduler_tick_enabled;

static inline void
qos_x86_64_out8(uint16_t port, uint8_t value)
{
    __asm__ volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint64_t
qos_x86_64_rdmsr(uint32_t msr)
{
    uint32_t lo;
    uint32_t hi;

    __asm__ volatile("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

static void
qos_x86_64_wrmsr(uint32_t msr, uint64_t value)
{
    uint32_t lo = (uint32_t)value;
    uint32_t hi = (uint32_t)(value >> 32);

    __asm__ volatile("wrmsr" : : "c"(msr), "a"(lo), "d"(hi));
}

static inline volatile uint32_t *
qos_x86_64_lapic_reg(uint32_t reg)
{
    return (volatile uint32_t *)(g_lapic_base + reg);
}

static void
qos_x86_64_lapic_write(uint32_t reg, uint32_t value)
{
    *qos_x86_64_lapic_reg(reg) = value;
    (void)*qos_x86_64_lapic_reg(reg);
}

static uint32_t
qos_x86_64_lapic_read(uint32_t reg)
{
    return *qos_x86_64_lapic_reg(reg);
}

static void
qos_x86_64_lapic_eoi(void)
{
    if (g_lapic_base == 0) {
        return;
    }
    qos_x86_64_lapic_write(QOS_X86_64_LAPIC_REG_EOI, 0);
}

static void
qos_x86_64_mask_legacy_pic(void)
{
    qos_x86_64_out8(QOS_X86_64_PIC1_DATA, 0xFFu);
    qos_x86_64_out8(QOS_X86_64_PIC2_DATA, 0xFFu);
    qos_serial_write("qos: legacy PIC masked\n");
}

void
qos_x86_64_timer_init(void)
{
    uint64_t apic_base_msr;

    g_timer_ticks = 0;
    g_scheduler_tick_enabled = 1;

    apic_base_msr = qos_x86_64_rdmsr(QOS_X86_64_MSR_APIC_BASE);
    if ((apic_base_msr & QOS_X86_64_APIC_ENABLE) == 0) {
        apic_base_msr |= QOS_X86_64_APIC_ENABLE;
        qos_x86_64_wrmsr(QOS_X86_64_MSR_APIC_BASE, apic_base_msr);
    }

    g_lapic_base = (uintptr_t)(apic_base_msr & QOS_X86_64_APIC_BASE_MASK);
    if (g_lapic_base == 0) {
        qos_serial_write("qos: LAPIC unavailable\n");
        return;
    }

    qos_x86_64_mask_legacy_pic();
    qos_x86_64_lapic_write(QOS_X86_64_LAPIC_REG_SVR,
        QOS_X86_64_LAPIC_SVR_ENABLE | QOS_X86_64_VECTOR_SPURIOUS);
    qos_x86_64_lapic_write(QOS_X86_64_LAPIC_REG_DIVIDE_CONFIG, 0x3);
    qos_x86_64_lapic_write(QOS_X86_64_LAPIC_REG_LVT_TIMER,
        QOS_X86_64_LAPIC_TIMER_PERIODIC | QOS_X86_64_VECTOR_LAPIC_TIMER);
    qos_x86_64_lapic_write(QOS_X86_64_LAPIC_REG_INITIAL_COUNT, 1000000u);
    (void)qos_x86_64_lapic_read(QOS_X86_64_LAPIC_REG_CURRENT_COUNT);

    qos_serial_write("qos: LAPIC timer initialized\n");
}

void
qos_x86_64_timer_tick(void)
{
    g_timer_ticks++;
}

uint64_t
qos_x86_64_timer_ticks(void)
{
    return g_timer_ticks;
}

void
qos_x86_64_timer_enable_scheduler_tick(uint8_t enabled)
{
    g_scheduler_tick_enabled = enabled ? 1u : 0u;
}

void
qos_x86_64_timer_handle_interrupt(void)
{
    qos_x86_64_timer_tick();
    if (g_scheduler_tick_enabled) {
        qos_sched_tick();
    }
    qos_x86_64_lapic_eoi();
}
