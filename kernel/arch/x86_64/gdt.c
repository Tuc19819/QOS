#include <stdint.h>

#include <qos/kernel/serial.h>
#include <qos/kernel/x86_64/gdt.h>

#define QOS_X86_64_TSS_IOPB_OFFSET 104
#define QOS_X86_64_BOOT_RSP0_SIZE 16384

typedef struct qos_x86_64_gdtr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) qos_x86_64_gdtr_t;

typedef struct qos_x86_64_tss {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;
} __attribute__((packed)) qos_x86_64_tss_t;

static uint64_t g_gdt[7];
static qos_x86_64_gdtr_t g_gdtr;
static qos_x86_64_tss_t g_tss;
static uint8_t g_boot_rsp0_stack[QOS_X86_64_BOOT_RSP0_SIZE];

static uint64_t
qos_x86_64_gdt_descriptor(uint32_t base, uint32_t limit, uint8_t access,
    uint8_t flags)
{
    return ((uint64_t)(limit & 0xFFFFu)) |
        ((uint64_t)(base & 0xFFFFFFu) << 16) |
        ((uint64_t)access << 40) |
        ((uint64_t)((limit >> 16) & 0xFu) << 48) |
        ((uint64_t)(flags & 0xFu) << 52) |
        ((uint64_t)((base >> 24) & 0xFFu) << 56);
}

static void
qos_x86_64_set_tss_descriptor(uint64_t *gdt, uint16_t slot,
    const qos_x86_64_tss_t *tss)
{
    uint64_t base = (uint64_t)(uintptr_t)tss;
    uint32_t limit = (uint32_t)(sizeof(*tss) - 1);

    gdt[slot] = ((uint64_t)(limit & 0xFFFFu)) |
        ((base & 0xFFFFFFu) << 16) |
        ((uint64_t)0x89u << 40) |
        ((uint64_t)((limit >> 16) & 0xFu) << 48) |
        (((base >> 24) & 0xFFu) << 56);
    gdt[slot + 1] = base >> 32;
}

static void
qos_x86_64_load_segments(void)
{
    __asm__ volatile(
        "movw %[data_sel], %%ax\n"
        "movw %%ax, %%ds\n"
        "movw %%ax, %%es\n"
        "movw %%ax, %%fs\n"
        "movw %%ax, %%gs\n"
        "movw %%ax, %%ss\n"
        "pushq %[code_sel]\n"
        "leaq 1f(%%rip), %%rax\n"
        "pushq %%rax\n"
        "lretq\n"
        "1:\n"
        :
        : [data_sel] "ir" ((uint16_t)QOS_X86_64_SELECTOR_KERNEL_DATA),
          [code_sel] "ir" ((uint64_t)QOS_X86_64_SELECTOR_KERNEL_CODE)
        : "rax", "memory");
}

void
qos_x86_64_gdt_init(void)
{
    g_gdt[QOS_X86_64_GDT_NULL] = 0;
    g_gdt[QOS_X86_64_GDT_KERNEL_CODE] =
        qos_x86_64_gdt_descriptor(0, 0, 0x9Au, 0x2u);
    g_gdt[QOS_X86_64_GDT_KERNEL_DATA] =
        qos_x86_64_gdt_descriptor(0, 0, 0x92u, 0x0u);
    g_gdt[QOS_X86_64_GDT_USER_DATA] =
        qos_x86_64_gdt_descriptor(0, 0, 0xF2u, 0x0u);
    g_gdt[QOS_X86_64_GDT_USER_CODE] =
        qos_x86_64_gdt_descriptor(0, 0, 0xFAu, 0x2u);

    g_tss.rsp0 = (uint64_t)(uintptr_t)(g_boot_rsp0_stack + sizeof(g_boot_rsp0_stack));
    g_tss.iopb_offset = QOS_X86_64_TSS_IOPB_OFFSET;
    qos_x86_64_set_tss_descriptor(g_gdt, QOS_X86_64_GDT_TSS, &g_tss);

    g_gdtr.limit = (uint16_t)(sizeof(g_gdt) - 1);
    g_gdtr.base = (uint64_t)(uintptr_t)&g_gdt[0];

    __asm__ volatile("lgdt %0" : : "m"(g_gdtr));
    qos_x86_64_load_segments();
    __asm__ volatile("ltr %0" : : "r" ((uint16_t)QOS_X86_64_SELECTOR_TSS) : "memory");

    qos_serial_write("qos: gdt+tss initialized\n");
}

uint16_t
qos_x86_64_tss_selector(void)
{
    return QOS_X86_64_SELECTOR_TSS;
}
