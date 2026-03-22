#ifndef QOS_BOOT_INFO_H
#define QOS_BOOT_INFO_H

#include <stdint.h>

typedef struct qos_framebuffer_info {
    uint64_t base;
    uint32_t width;
    uint32_t height;
    uint32_t pixels_per_scanline;
    uint32_t format;
} qos_framebuffer_info_t;

typedef struct qos_boot_info {
    uint64_t kernel_base;
    uint64_t kernel_size;
    uint64_t init_bundle_base;
    uint64_t init_bundle_size;
    uint64_t memory_map_base;
    uint64_t memory_map_size;
    uint64_t memory_map_desc_size;
    uint64_t acpi_rsdp;
    uint64_t command_line;
    qos_framebuffer_info_t framebuffer;
} qos_boot_info_t;

#endif
