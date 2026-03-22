#include <qos/boot_info.h>
#include <qos/bootstrap_abi.h>
#include <qos/kernel/area.h>
#include <qos/kernel/audit.h>
#include <qos/kernel/boot.h>
#include <qos/kernel/cell.h>
#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/pmem.h>
#include <qos/kernel/port.h>
#include <qos/kernel/process.h>
#include <qos/kernel/sched.h>
#include <qos/kernel/serial.h>
#include <qos/kernel/soup.h>
#include <qos/kernel/store.h>
#include <qos/kernel/thread.h>
#include <qos/kernel/x86_64/gdt.h>
#include <qos/kernel/x86_64/idt.h>
#include <qos/kernel/x86_64/timer.h>
#include <qos/kernel/x86_64/vmem.h>

typedef struct qos_early_fb_state {
    uint32_t *base;
    uint32_t width;
    uint32_t height;
    uint32_t stride;
    uint32_t fg;
    uint32_t bg;
    uint32_t cursor_x;
    uint32_t cursor_y;
    uint8_t enabled;
} qos_early_fb_state_t;

static qos_early_fb_state_t g_early_fb;
static qos_bootstrap_manifest_v0_t g_bootstrap_manifest;
static qos_cap_t g_bootstrap_user_thread_cap;

#define QOS_BOOTSTRAP_MANIFEST_PAGES 1u
#define QOS_BOOTSTRAP_STACK_PAGES    8u
#define QOS_BOOTSTRAP_CODE_PAGES     1u
#define QOS_BOOTSTRAP_PORT_DEPTH     16u

typedef struct qos_glyph5x7 {
    char ch;
    uint8_t rows[7];
} qos_glyph5x7_t;

static const qos_glyph5x7_t g_font5x7[] = {
    { ' ', {0x00,0x00,0x00,0x00,0x00,0x00,0x00} },
    { '-', {0x00,0x00,0x00,0x1F,0x00,0x00,0x00} },
    { '.', {0x00,0x00,0x00,0x00,0x00,0x0C,0x0C} },
    { ':', {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00} },
    { '=', {0x00,0x1F,0x00,0x1F,0x00,0x00,0x00} },
    { '0', {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E} },
    { '1', {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E} },
    { '2', {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F} },
    { '3', {0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E} },
    { '4', {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02} },
    { '5', {0x1F,0x10,0x10,0x1E,0x01,0x01,0x1E} },
    { '6', {0x0E,0x10,0x10,0x1E,0x11,0x11,0x0E} },
    { '7', {0x1F,0x01,0x02,0x04,0x08,0x08,0x08} },
    { '8', {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E} },
    { '9', {0x0E,0x11,0x11,0x0F,0x01,0x01,0x0E} },
    { 'A', {0x04,0x0A,0x11,0x11,0x1F,0x11,0x11} },
    { 'B', {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E} },
    { 'C', {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E} },
    { 'D', {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C} },
    { 'E', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F} },
    { 'F', {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10} },
    { 'G', {0x0E,0x11,0x10,0x10,0x13,0x11,0x0E} },
    { 'H', {0x11,0x11,0x11,0x1F,0x11,0x11,0x11} },
    { 'I', {0x1F,0x04,0x04,0x04,0x04,0x04,0x1F} },
    { 'J', {0x07,0x02,0x02,0x02,0x12,0x12,0x0C} },
    { 'K', {0x11,0x12,0x14,0x18,0x14,0x12,0x11} },
    { 'L', {0x10,0x10,0x10,0x10,0x10,0x10,0x1F} },
    { 'M', {0x11,0x1B,0x15,0x15,0x11,0x11,0x11} },
    { 'N', {0x11,0x19,0x15,0x13,0x11,0x11,0x11} },
    { 'O', {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E} },
    { 'P', {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10} },
    { 'Q', {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D} },
    { 'R', {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11} },
    { 'S', {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E} },
    { 'T', {0x1F,0x04,0x04,0x04,0x04,0x04,0x04} },
    { 'U', {0x11,0x11,0x11,0x11,0x11,0x11,0x0E} },
    { 'V', {0x11,0x11,0x11,0x11,0x11,0x0A,0x04} },
    { 'W', {0x11,0x11,0x11,0x15,0x15,0x15,0x0A} },
    { 'X', {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11} },
    { 'Y', {0x11,0x11,0x0A,0x04,0x04,0x04,0x04} },
    { 'Z', {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F} }
};

static void
qos_early_fb_put_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    if (!g_early_fb.enabled || x >= g_early_fb.width || y >= g_early_fb.height) {
        return;
    }
    g_early_fb.base[(y * g_early_fb.stride) + x] = color;
}

static void
qos_early_fb_fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t color)
{
    uint32_t py;
    uint32_t px;

    for (py = 0; py < h; ++py) {
        for (px = 0; px < w; ++px) {
            qos_early_fb_put_pixel(x + px, y + py, color);
        }
    }
}

static const uint8_t *
qos_early_fb_glyph(char ch)
{
    size_t i;

    if (ch >= 'a' && ch <= 'z') {
        ch = (char)(ch - 'a' + 'A');
    }
    for (i = 0; i < sizeof(g_font5x7) / sizeof(g_font5x7[0]); ++i) {
        if (g_font5x7[i].ch == ch) {
            return g_font5x7[i].rows;
        }
    }
    return g_font5x7[0].rows;
}

static void
qos_early_fb_newline(void)
{
    g_early_fb.cursor_x = 8;
    g_early_fb.cursor_y += 10;
    if (g_early_fb.cursor_y + 10 >= g_early_fb.height) {
        qos_early_fb_fill_rect(0, 0, g_early_fb.width, g_early_fb.height, g_early_fb.bg);
        g_early_fb.cursor_y = 8;
    }
}

static void
qos_early_fb_write_char(char ch)
{
    const uint8_t *glyph;
    uint32_t row;
    uint32_t col;

    if (!g_early_fb.enabled) {
        return;
    }
    if (ch == '\n') {
        qos_early_fb_newline();
        return;
    }
    if (g_early_fb.cursor_x + 8 >= g_early_fb.width) {
        qos_early_fb_newline();
    }

    glyph = qos_early_fb_glyph(ch);
    for (row = 0; row < 7; ++row) {
        for (col = 0; col < 5; ++col) {
            if (glyph[row] & (1u << (4 - col))) {
                qos_early_fb_put_pixel(g_early_fb.cursor_x + col,
                    g_early_fb.cursor_y + row, g_early_fb.fg);
            }
        }
    }
    g_early_fb.cursor_x += 6;
}

static void
qos_early_fb_write_n(const char *str, size_t len)
{
    size_t i;

    for (i = 0; i < len; ++i) {
        qos_early_fb_write_char(str[i]);
    }
}

static void
qos_early_fb_init(const qos_framebuffer_info_t *fb)
{
    uint32_t fg;
    uint32_t bg;

    g_early_fb.enabled = 0;
    if (fb == 0 || fb->base == 0 || fb->width == 0 || fb->height == 0 ||
        fb->pixels_per_scanline == 0) {
        return;
    }

    fg = 0x00E8E6E3u;
    bg = 0x00161A1Du;
    if (fb->format == 0) {
        fg = 0x00E3E6E8u;
        bg = 0x001D1A16u;
    }

    g_early_fb.base = (uint32_t *)(uintptr_t)fb->base;
    g_early_fb.width = fb->width;
    g_early_fb.height = fb->height;
    g_early_fb.stride = fb->pixels_per_scanline;
    g_early_fb.fg = fg;
    g_early_fb.bg = bg;
    g_early_fb.cursor_x = 8;
    g_early_fb.cursor_y = 8;
    g_early_fb.enabled = 1;

    qos_early_fb_fill_rect(0, 0, g_early_fb.width, g_early_fb.height, g_early_fb.bg);
}

static void
qos_early_write_n(const char *str, size_t len)
{
    qos_serial_write_n(str, len);
    qos_early_fb_write_n(str, len);
}

static void
qos_early_write(const char *str)
{
    const char *p;

    if (str == 0) {
        return;
    }
    for (p = str; *p != '\0'; ++p) {
    }
    qos_early_write_n(str, (size_t)(p - str));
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
    qos_early_write_n(buf, sizeof(buf));
}

static int
qos_boot_info_valid(const qos_boot_info_t *boot_info)
{
    return boot_info != 0 &&
        boot_info->memory_map_base != 0 &&
        boot_info->memory_map_size != 0 &&
        boot_info->memory_map_desc_size != 0 &&
        boot_info->kernel_base != 0 &&
        boot_info->kernel_size != 0;
}

static void
qos_bootstrap_manifest_init(const qos_boot_info_t *boot_info)
{
    size_t i;

    for (i = 0; i < QOS_BOOTSTRAP_CAP_COUNT; ++i) {
        g_bootstrap_manifest.caps[i].slot = (uint32_t)i;
        g_bootstrap_manifest.caps[i].cap = 0;
        g_bootstrap_manifest.caps[i].rights = 0;
    }

    g_bootstrap_manifest.abi_version = QOS_BOOTSTRAP_ABI_V0;
    g_bootstrap_manifest.flags = 0;
    g_bootstrap_manifest.cap_count = QOS_BOOTSTRAP_CAP_COUNT;
    g_bootstrap_manifest.bootstrap_process_id = 0;
    g_bootstrap_manifest.bootstrap_thread_id = 0;
    g_bootstrap_manifest.entry_arg0 = 0;
    g_bootstrap_manifest.entry_arg1 = 0;
    g_bootstrap_manifest.user_stack_top = 0;
    g_bootstrap_manifest.flags = QOS_BOOTSTRAP_FLAG_BOOT_INFO_RAW_PTRS;
    g_bootstrap_manifest.boot_info = *boot_info;
}

static void
qos_bootstrap_manifest_set_cap(uint32_t slot, qos_cap_t cap, qos_rights_t rights)
{
    if (slot >= QOS_BOOTSTRAP_CAP_COUNT) {
        return;
    }
    g_bootstrap_manifest.caps[slot].cap = cap;
    g_bootstrap_manifest.caps[slot].rights = rights;
}

static uintptr_t
qos_x86_64_active_cr3_phys(void)
{
    uintptr_t cr3;

    __asm__ volatile("mov %%cr3, %0" : "=r"(cr3));
    return cr3 & QOS_X86_PTE_ADDR_MASK;
}

static uint64_t
qos_bootstrap_area_pte_flags(const qos_area_state_t *area_state)
{
    uint64_t flags;

    flags = QOS_X86_PTE_USER;
    if (area_state->prot_flags & QOS_AREA_PROT_WRITE) {
        flags |= QOS_X86_PTE_WRITABLE;
    }
    if (!(area_state->prot_flags & QOS_AREA_PROT_EXEC)) {
        flags |= QOS_X86_PTE_NX;
    }
    return flags;
}

static qos_status_t
qos_bootstrap_map_area_into_process(qos_cap_t proc_cap, qos_cap_t area_cap,
    uintptr_t *out_user_virt, qos_area_state_t *out_area_state)
{
    qos_vspace_t *vspace;
    qos_status_t status;
    uintptr_t user_virt;

    status = qos_process_get_vspace(proc_cap, &vspace);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_area_map(area_cap, vspace, 0, 0, &user_virt);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_area_get_info(area_cap, out_area_state);
    if (status != QOS_OK) {
        qos_area_unmap(area_cap, vspace);
        return status;
    }
    status = qos_x86_64_map_pages(qos_x86_64_active_cr3_phys(), user_virt,
        out_area_state->phys_base, out_area_state->page_count,
        qos_bootstrap_area_pte_flags(out_area_state));
    if (status != QOS_OK) {
        qos_area_unmap(area_cap, vspace);
        return status;
    }
    *out_user_virt = user_virt;
    return QOS_OK;
}

static qos_status_t
qos_bootstrap_publish_manifest(qos_cap_t proc_cap)
{
    qos_cap_t manifest_area_cap;
    qos_area_state_t manifest_area_info;
    uintptr_t manifest_user_virt;
    qos_status_t status;
    void *manifest_dst;

    manifest_area_cap = 0;
    manifest_user_virt = 0;
    status = qos_area_create(QOS_BOOTSTRAP_MANIFEST_PAGES,
        QOS_AREA_PROT_READ, QOS_AREA_BACKING_ANON, &manifest_area_cap);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_bootstrap_map_area_into_process(proc_cap, manifest_area_cap,
        &manifest_user_virt, &manifest_area_info);
    if (status != QOS_OK) {
        return status;
    }

    g_bootstrap_manifest.flags |= QOS_BOOTSTRAP_FLAG_MANIFEST_USER_MAPPED;
    g_bootstrap_manifest.entry_arg0 = manifest_user_virt;
    g_bootstrap_manifest.entry_arg1 = sizeof(g_bootstrap_manifest);

    manifest_dst = (void *)(uintptr_t)manifest_area_info.phys_base;
    qos_memset(manifest_dst, 0, manifest_area_info.page_count * QOS_PMEM_PAGE_SIZE);
    qos_memcpy(manifest_dst, &g_bootstrap_manifest, sizeof(g_bootstrap_manifest));
    return QOS_OK;
}

static qos_status_t
qos_bootstrap_prepare_user_stack(qos_cap_t proc_cap)
{
    qos_cap_t stack_area_cap;
    qos_area_state_t stack_area_info;
    uintptr_t stack_base;
    qos_status_t status;

    stack_area_cap = 0;
    stack_base = 0;
    status = qos_area_create(QOS_BOOTSTRAP_STACK_PAGES,
        QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE,
        QOS_AREA_BACKING_ANON, &stack_area_cap);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_bootstrap_map_area_into_process(proc_cap, stack_area_cap,
        &stack_base, &stack_area_info);
    if (status != QOS_OK) {
        return status;
    }

    g_bootstrap_manifest.flags |= QOS_BOOTSTRAP_FLAG_STACK_USER_MAPPED;
    g_bootstrap_manifest.user_stack_top =
        stack_base + (stack_area_info.page_count * QOS_PMEM_PAGE_SIZE);
    return QOS_OK;
}

static qos_status_t
qos_bootstrap_prepare_user_code(qos_cap_t proc_cap, uintptr_t *out_entry_pc)
{
    static const uint8_t g_bootstrap_user_code[] = {
        0xF3, 0x90,       /* pause */
        0xEB, 0xFC        /* jmp $-2 */
    };
    qos_cap_t code_area_cap;
    qos_area_state_t code_area_info;
    uintptr_t code_user_virt;
    void *code_dst;
    qos_status_t status;

    code_area_cap = 0;
    code_user_virt = 0;
    status = qos_area_create(QOS_BOOTSTRAP_CODE_PAGES,
        QOS_AREA_PROT_READ | QOS_AREA_PROT_EXEC,
        QOS_AREA_BACKING_ANON, &code_area_cap);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_bootstrap_map_area_into_process(proc_cap, code_area_cap,
        &code_user_virt, &code_area_info);
    if (status != QOS_OK) {
        return status;
    }

    code_dst = (void *)(uintptr_t)code_area_info.phys_base;
    qos_memcpy(code_dst, g_bootstrap_user_code, sizeof(g_bootstrap_user_code));
    *out_entry_pc = code_user_virt;
    return QOS_OK;
}

static void
qos_kernel_bootstrap_thread(void)
{
    qos_early_write("qos: bootstrap thread running\n");
    if (g_bootstrap_user_thread_cap != 0) {
        qos_early_write("qos: entering first user thread\n");
        if (qos_thread_enter_user(g_bootstrap_user_thread_cap) != QOS_OK) {
            qos_early_write("qos: user-thread entry failed\n");
        }
    }
    for (;;) {
        __asm__ volatile("hlt");
    }
}

void
qos_kernel_early_init(const qos_boot_info_t *boot_info)
{
    qos_serial_init();
    qos_early_fb_init(&boot_info->framebuffer);
    qos_bootstrap_manifest_init(boot_info);
    qos_early_write("qos: early init\n");
    if (!qos_boot_info_valid(boot_info)) {
        qos_early_write("qos: invalid boot info\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    qos_early_write("qos: kernel image ");
    qos_serial_write_hex64(boot_info->kernel_base);
    qos_early_write(" size=");
    qos_serial_write_hex64(boot_info->kernel_size);
    qos_early_write("\n");
    qos_early_write("qos: memory map ");
    qos_serial_write_hex64(boot_info->memory_map_base);
    qos_early_write(" size=");
    qos_serial_write_hex64(boot_info->memory_map_size);
    qos_early_write("\n");
    if (boot_info->framebuffer.base != 0) {
        qos_early_write("qos: framebuffer ");
        qos_serial_write_hex64(boot_info->framebuffer.base);
        qos_early_write(" size=");
        qos_serial_write_hex64(
            (uint64_t)boot_info->framebuffer.width * boot_info->framebuffer.height);
        qos_early_write("\n");
    }
    qos_object_table_init();
    qos_cap_table_init();
    qos_port_table_init();
    qos_area_table_init();
    qos_pmem_init(boot_info);
    qos_cell_table_init();
    qos_store_table_init();
    qos_soup_table_init();
    qos_audit_table_init();
    qos_process_table_init();
    qos_sched_init();
    qos_thread_table_init();
    qos_x86_64_gdt_init();
    qos_x86_64_idt_init();
    qos_x86_64_idt_load();
    qos_x86_64_timer_init();
    qos_early_write("qos: x86_64 early bring-up complete\n");
}

void
qos_kernel_main(const qos_boot_info_t *boot_info)
{
    qos_cap_t boot_audit_cap;
    qos_cap_t boot_store_cap;
    qos_cap_t bootstrap_port_cap;
    qos_cap_t root_cell_observe_cap;
    qos_cap_t bootstrap_proc_cap;
    qos_cap_t bootstrap_user_thread_cap;
    qos_process_state_t bootstrap_proc_info;
    qos_thread_t *bootstrap_thread;
    uintptr_t bootstrap_user_entry_pc;

    qos_kernel_early_init(boot_info);
    boot_audit_cap = 0;
    boot_store_cap = 0;
    bootstrap_port_cap = 0;
    root_cell_observe_cap = 0;
    bootstrap_proc_cap = 0;
    bootstrap_user_thread_cap = 0;
    bootstrap_user_entry_pc = 0;
    g_bootstrap_user_thread_cap = 0;
    if (qos_process_create(qos_cell_root_cap(), "init", &bootstrap_proc_cap) != QOS_OK) {
        qos_early_write("qos: bootstrap process create failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_thread_create_kernel(qos_kernel_bootstrap_thread,
            QOS_SCHED_BAND_INTERACTIVE, &bootstrap_thread) != QOS_OK) {
        qos_early_write("qos: bootstrap thread create failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_process_attach_thread(bootstrap_proc_cap, bootstrap_thread->object_id) != QOS_OK) {
        qos_early_write("qos: bootstrap thread attach failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_process_set_state(bootstrap_proc_cap, QOS_PROCESS_STATE_ALIVE) != QOS_OK) {
        qos_early_write("qos: bootstrap process start failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_cap_attenuate(qos_cell_root_cap(), QOS_RIGHT_INSPECT, &root_cell_observe_cap) == QOS_OK) {
        qos_bootstrap_manifest_set_cap(QOS_BOOTSTRAP_CAP_ROOT_CELL_OBSERVE,
            root_cell_observe_cap, QOS_RIGHT_INSPECT);
    }
    if (qos_audit_stream_create("boot", &boot_audit_cap) == QOS_OK) {
        qos_bootstrap_manifest_set_cap(QOS_BOOTSTRAP_CAP_BOOT_AUDIT,
            boot_audit_cap, QOS_RIGHT_INSPECT | QOS_RIGHT_READ |
            QOS_RIGHT_WRITE | QOS_RIGHT_DESTROY);
    }
    if (qos_store_create("boot", &boot_store_cap) == QOS_OK) {
        qos_bootstrap_manifest_set_cap(QOS_BOOTSTRAP_CAP_BOOT_STORE,
            boot_store_cap, QOS_RIGHT_INSPECT | QOS_RIGHT_CONFIGURE |
            QOS_RIGHT_DESTROY);
    }
    if (qos_port_create(QOS_BOOTSTRAP_PORT_DEPTH, &bootstrap_port_cap) == QOS_OK) {
        qos_bootstrap_manifest_set_cap(QOS_BOOTSTRAP_CAP_BOOTSTRAP_PORT,
            bootstrap_port_cap, QOS_RIGHT_INSPECT | QOS_RIGHT_READ |
            QOS_RIGHT_WRITE | QOS_RIGHT_CONFIGURE |
            QOS_RIGHT_DESTROY | QOS_RIGHT_DELEGATE);
    }
    if (qos_process_get_info(bootstrap_proc_cap, &bootstrap_proc_info) == QOS_OK) {
        g_bootstrap_manifest.bootstrap_process_id = bootstrap_proc_info.object_id;
        g_bootstrap_manifest.bootstrap_thread_id = bootstrap_thread->object_id;
        qos_bootstrap_manifest_set_cap(QOS_BOOTSTRAP_CAP_PROC_SELF,
            bootstrap_proc_cap, QOS_RIGHT_INSPECT | QOS_RIGHT_READ |
            QOS_RIGHT_WRITE | QOS_RIGHT_CONFIGURE |
            QOS_RIGHT_DESTROY | QOS_RIGHT_OWN | QOS_RIGHT_DELEGATE);
        qos_early_write("qos: bootstrap process ");
        qos_serial_write_hex64(bootstrap_proc_info.object_id);
        qos_early_write(" alive\n");
    }
    if (qos_bootstrap_prepare_user_stack(bootstrap_proc_cap) != QOS_OK) {
        qos_early_write("qos: bootstrap stack map failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_bootstrap_publish_manifest(bootstrap_proc_cap) != QOS_OK) {
        qos_early_write("qos: bootstrap manifest map failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_bootstrap_prepare_user_code(bootstrap_proc_cap, &bootstrap_user_entry_pc) != QOS_OK) {
        qos_early_write("qos: bootstrap code map failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_thread_create_user(bootstrap_proc_cap, "init-user", &bootstrap_user_thread_cap) != QOS_OK) {
        qos_early_write("qos: bootstrap user thread create failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_thread_bind_user_entry(bootstrap_user_thread_cap,
            bootstrap_user_entry_pc,
            (uintptr_t)g_bootstrap_manifest.user_stack_top,
            (uintptr_t)g_bootstrap_manifest.entry_arg0,
            (uintptr_t)g_bootstrap_manifest.entry_arg1,
            qos_x86_64_active_cr3_phys()) != QOS_OK) {
        qos_early_write("qos: bootstrap user thread bind failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    if (qos_thread_resume(bootstrap_user_thread_cap) != QOS_OK) {
        qos_early_write("qos: bootstrap user thread resume failed\n");
        for (;;) {
            __asm__ volatile("cli; hlt");
        }
    }
    g_bootstrap_user_thread_cap = bootstrap_user_thread_cap;
    qos_early_write("qos: bootstrap manifest ");
    qos_serial_write_hex64(g_bootstrap_manifest.entry_arg0);
    qos_early_write(" size=");
    qos_serial_write_hex64(g_bootstrap_manifest.entry_arg1);
    qos_early_write(" stack=");
    qos_serial_write_hex64(g_bootstrap_manifest.user_stack_top);
    qos_early_write(" entry=");
    qos_serial_write_hex64(bootstrap_user_entry_pc);
    if (bootstrap_port_cap != 0) {
        qos_early_write(" bootstrap-port=");
        qos_serial_write_hex64(bootstrap_port_cap);
    }
    qos_early_write("\n");
    qos_thread_ready(bootstrap_thread);
    qos_early_write("qos: entering scheduler\n");
    qos_sched_yield();
    qos_early_write("qos: scheduler returned to kernel main\n");
    for (;;) {
        __asm__ volatile("hlt");
    }
}
