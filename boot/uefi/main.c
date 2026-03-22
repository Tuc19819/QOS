#include "efi_min.h"

#include <qos/boot_info.h>

typedef void (*qos_kernel_entry_t)(const qos_boot_info_t *);

typedef struct qos_elf64_ehdr {
    unsigned char e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} qos_elf64_ehdr_t;

typedef struct qos_elf64_phdr {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} qos_elf64_phdr_t;

enum {
    QOS_ELF_PT_LOAD = 1,
    QOS_ELF_ET_EXEC = 2,
    QOS_ELF_ET_DYN = 3,
    QOS_ELF_EM_X86_64 = 62,
    QOS_KERNEL_IMAGE_MAX_SIZE = 16 * 1024 * 1024
};

static qos_boot_info_t g_boot_info;
static EFI_GUID g_efi_loaded_image_protocol_guid = {
    0x5B1B31A1u, 0x9562u, 0x11D2u, {0x8Eu, 0x3Fu, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu}
};
static EFI_GUID g_efi_simple_file_system_protocol_guid = {
    0x964E5B22u, 0x6459u, 0x11D2u, {0x8Eu, 0x39u, 0x00u, 0xA0u, 0xC9u, 0x69u, 0x72u, 0x3Bu}
};
static EFI_GUID g_efi_acpi20_table_guid = {
    0x8868E871u, 0xE4F1u, 0x11D3u, {0xBCu, 0x22u, 0x00u, 0x80u, 0xC7u, 0x3Cu, 0x88u, 0x81u}
};
static EFI_GUID g_efi_acpi10_table_guid = {
    0xEB9D2D30u, 0x2D88u, 0x11D3u, {0x9Au, 0x16u, 0x00u, 0x90u, 0x27u, 0x3Fu, 0xC1u, 0x4Du}
};
static EFI_GUID g_efi_graphics_output_protocol_guid = {
    0x9042A9DEu, 0x23DCu, 0x4A38u, {0x96u, 0xFBu, 0x7Au, 0xDEu, 0xD0u, 0x80u, 0x51u, 0x6Au}
};
static CHAR16 g_kernel_path[] = {
    '\\', 'q', 'o', 's', '-', 'k', 'e', 'r', 'n', 'e', 'l', '.', 'e', 'l', 'f', 0
};

static void
qos_memzero(void *dst, UINTN size)
{
    UINTN i;
    uint8_t *p = (uint8_t *)dst;

    for (i = 0; i < size; ++i) {
        p[i] = 0;
    }
}

static void
qos_memcpy(void *dst, const void *src, UINTN size)
{
    UINTN i;
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;

    for (i = 0; i < size; ++i) {
        d[i] = s[i];
    }
}

static int
qos_guid_equal(const EFI_GUID *a, const EFI_GUID *b)
{
    return a->Data1 == b->Data1 &&
        a->Data2 == b->Data2 &&
        a->Data3 == b->Data3 &&
        a->Data4[0] == b->Data4[0] &&
        a->Data4[1] == b->Data4[1] &&
        a->Data4[2] == b->Data4[2] &&
        a->Data4[3] == b->Data4[3] &&
        a->Data4[4] == b->Data4[4] &&
        a->Data4[5] == b->Data4[5] &&
        a->Data4[6] == b->Data4[6] &&
        a->Data4[7] == b->Data4[7];
}

static void
qos_boot_info_init(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table,
    qos_boot_info_t *boot_info)
{
    (void)image_handle;
    (void)system_table;

    boot_info->kernel_base = 0;
    boot_info->kernel_size = 0;
    boot_info->init_bundle_base = 0;
    boot_info->init_bundle_size = 0;
    boot_info->memory_map_base = 0;
    boot_info->memory_map_size = 0;
    boot_info->memory_map_desc_size = 0;
    boot_info->acpi_rsdp = 0;
    boot_info->command_line = 0;
    boot_info->framebuffer.base = 0;
    boot_info->framebuffer.width = 0;
    boot_info->framebuffer.height = 0;
    boot_info->framebuffer.pixels_per_scanline = 0;
    boot_info->framebuffer.format = 0;
}

static void *
qos_locate_acpi_rsdp(EFI_SYSTEM_TABLE *system_table)
{
    UINTN i;

    for (i = 0; i < system_table->NumberOfTableEntries; ++i) {
        EFI_CONFIGURATION_TABLE *table = &system_table->ConfigurationTable[i];
        if (qos_guid_equal(&table->VendorGuid, &g_efi_acpi20_table_guid) ||
            qos_guid_equal(&table->VendorGuid, &g_efi_acpi10_table_guid)) {
            return table->VendorTable;
        }
    }
    return 0;
}

static void
qos_capture_framebuffer(EFI_SYSTEM_TABLE *system_table, qos_boot_info_t *boot_info)
{
    EFI_GRAPHICS_OUTPUT_PROTOCOL *gop;
    EFI_STATUS status;

    status = system_table->BootServices->LocateProtocol(
        &g_efi_graphics_output_protocol_guid, 0, (void **)&gop);
    if (EFI_ERROR(status) || gop == 0 || gop->Mode == 0 || gop->Mode->Info == 0) {
        return;
    }

    boot_info->framebuffer.base = (uint64_t)gop->Mode->FrameBufferBase;
    boot_info->framebuffer.width = gop->Mode->Info->HorizontalResolution;
    boot_info->framebuffer.height = gop->Mode->Info->VerticalResolution;
    boot_info->framebuffer.pixels_per_scanline = gop->Mode->Info->PixelsPerScanLine;
    boot_info->framebuffer.format = (uint32_t)gop->Mode->Info->PixelFormat;
}

static EFI_STATUS
qos_read_kernel_file(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table,
    void **out_buffer, UINTN *out_size)
{
    EFI_LOADED_IMAGE_PROTOCOL *loaded_image;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
    EFI_FILE_PROTOCOL *root;
    EFI_FILE_PROTOCOL *kernel;
    EFI_STATUS status;
    void *buffer;
    UINTN size;

    status = system_table->BootServices->HandleProtocol(image_handle,
        &g_efi_loaded_image_protocol_guid, (void **)&loaded_image);
    if (EFI_ERROR(status)) {
        return status;
    }
    status = system_table->BootServices->HandleProtocol(loaded_image->DeviceHandle,
        &g_efi_simple_file_system_protocol_guid, (void **)&fs);
    if (EFI_ERROR(status)) {
        return status;
    }
    status = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(status)) {
        return status;
    }
    status = root->Open(root, &kernel, g_kernel_path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status)) {
        root->Close(root);
        return status;
    }

    buffer = 0;
    size = QOS_KERNEL_IMAGE_MAX_SIZE;
    status = system_table->BootServices->AllocatePool(EfiLoaderData, size, &buffer);
    if (EFI_ERROR(status)) {
        kernel->Close(kernel);
        root->Close(root);
        return status;
    }

    status = kernel->Read(kernel, &size, buffer);
    kernel->Close(kernel);
    root->Close(root);
    if (EFI_ERROR(status)) {
        return status;
    }

    *out_buffer = buffer;
    *out_size = size;
    return EFI_SUCCESS;
}

static EFI_STATUS
qos_load_elf64_image(EFI_SYSTEM_TABLE *system_table, const void *image,
    UINTN image_size, qos_boot_info_t *boot_info, qos_kernel_entry_t *out_entry)
{
    const qos_elf64_ehdr_t *ehdr = (const qos_elf64_ehdr_t *)image;
    const qos_elf64_phdr_t *phdrs;
    EFI_PHYSICAL_ADDRESS low_addr = 0;
    EFI_PHYSICAL_ADDRESS high_addr = 0;
    uint16_t i;

    if (image == 0 || out_entry == 0 || image_size < sizeof(*ehdr)) {
        return EFI_INVALID_PARAMETER;
    }
    if (ehdr->e_ident[0] != 0x7F || ehdr->e_ident[1] != 'E' ||
        ehdr->e_ident[2] != 'L' || ehdr->e_ident[3] != 'F') {
        return EFI_LOAD_ERROR;
    }
    if (ehdr->e_ident[4] != 2 || ehdr->e_ident[5] != 1) {
        return EFI_UNSUPPORTED;
    }
    if (ehdr->e_machine != QOS_ELF_EM_X86_64) {
        return EFI_UNSUPPORTED;
    }
    if (ehdr->e_type != QOS_ELF_ET_EXEC && ehdr->e_type != QOS_ELF_ET_DYN) {
        return EFI_UNSUPPORTED;
    }
    if (ehdr->e_phoff + ((uint64_t)ehdr->e_phnum * ehdr->e_phentsize) > image_size) {
        return EFI_LOAD_ERROR;
    }

    phdrs = (const qos_elf64_phdr_t *)((const uint8_t *)image + ehdr->e_phoff);
    for (i = 0; i < ehdr->e_phnum; ++i) {
        const qos_elf64_phdr_t *ph = (const qos_elf64_phdr_t *)((const uint8_t *)phdrs +
            ((UINTN)i * ehdr->e_phentsize));
        EFI_PHYSICAL_ADDRESS seg_addr;
        UINTN pages;

        if (ph->p_type != QOS_ELF_PT_LOAD) {
            continue;
        }
        if (ph->p_offset + ph->p_filesz > image_size || ph->p_memsz < ph->p_filesz) {
            return EFI_LOAD_ERROR;
        }

        seg_addr = (EFI_PHYSICAL_ADDRESS)(ph->p_paddr != 0 ? ph->p_paddr : ph->p_vaddr);
        pages = (UINTN)((ph->p_memsz + 0xFFFu) >> 12);
        if (pages == 0) {
            continue;
        }

        {
            EFI_STATUS status = system_table->BootServices->AllocatePages(
                AllocateAddress, EfiLoaderData, pages, &seg_addr);
            if (EFI_ERROR(status)) {
                return status;
            }
        }

        qos_memzero((void *)(uintptr_t)seg_addr, (UINTN)ph->p_memsz);
        qos_memcpy((void *)(uintptr_t)seg_addr,
            (const uint8_t *)image + ph->p_offset, (UINTN)ph->p_filesz);

        if (low_addr == 0 || seg_addr < low_addr) {
            low_addr = seg_addr;
        }
        if (seg_addr + ph->p_memsz > high_addr) {
            high_addr = seg_addr + ph->p_memsz;
        }
    }

    boot_info->kernel_base = low_addr;
    boot_info->kernel_size = high_addr - low_addr;
    *out_entry = (qos_kernel_entry_t)(uintptr_t)ehdr->e_entry;
    return EFI_SUCCESS;
}

static EFI_STATUS
qos_capture_memory_map(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table,
    qos_boot_info_t *boot_info, UINTN *out_map_key)
{
    EFI_MEMORY_DESCRIPTOR *map;
    EFI_STATUS status;
    UINTN map_size;
    UINTN map_key;
    UINTN desc_size;
    uint32_t desc_version;

    map = 0;
    map_size = 0;
    map_key = 0;
    desc_size = 0;
    desc_version = 0;

    status = system_table->BootServices->GetMemoryMap(&map_size, map, &map_key,
        &desc_size, &desc_version);
    if (status != EFI_BUFFER_TOO_SMALL) {
        return status;
    }

    map_size += desc_size * 2;
    status = system_table->BootServices->AllocatePool(EfiLoaderData, map_size,
        (void **)&map);
    if (EFI_ERROR(status)) {
        return status;
    }

    status = system_table->BootServices->GetMemoryMap(&map_size, map, &map_key,
        &desc_size, &desc_version);
    if (EFI_ERROR(status)) {
        return status;
    }

    (void)image_handle;
    (void)desc_version;
    boot_info->memory_map_base = (uint64_t)(uintptr_t)map;
    boot_info->memory_map_size = map_size;
    boot_info->memory_map_desc_size = desc_size;
    *out_map_key = map_key;
    return EFI_SUCCESS;
}

static EFI_STATUS
qos_boot_kernel(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    void *kernel_image;
    UINTN kernel_size;
    UINTN map_key;
    qos_kernel_entry_t kernel_entry;
    EFI_STATUS status;

    kernel_image = 0;
    kernel_size = 0;
    kernel_entry = 0;
    map_key = 0;

    qos_boot_info_init(image_handle, system_table, &g_boot_info);
    g_boot_info.acpi_rsdp = (uint64_t)(uintptr_t)qos_locate_acpi_rsdp(system_table);
    qos_capture_framebuffer(system_table, &g_boot_info);

    status = qos_read_kernel_file(image_handle, system_table, &kernel_image, &kernel_size);
    if (EFI_ERROR(status)) {
        return status;
    }

    status = qos_load_elf64_image(system_table, kernel_image, kernel_size,
        &g_boot_info, &kernel_entry);
    if (EFI_ERROR(status)) {
        return status;
    }

    status = qos_capture_memory_map(image_handle, system_table, &g_boot_info, &map_key);
    if (EFI_ERROR(status)) {
        return status;
    }

    status = system_table->BootServices->ExitBootServices(image_handle, map_key);
    if (EFI_ERROR(status)) {
        return status;
    }

    kernel_entry(&g_boot_info);
    return EFI_LOAD_ERROR;
}

/*
 * MVP UEFI loader:
 * read qos-kernel.elf from the boot volume, load PT_LOAD segments to their
 * linked addresses, capture the UEFI memory map and ACPI RSDP, exit boot
 * services, and transfer to the ELF entry point.
 */
EFI_STATUS
efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *system_table)
{
    return qos_boot_kernel(image_handle, system_table);
}
