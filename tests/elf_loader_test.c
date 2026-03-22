#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define efi_main qos_test_efi_main
#include "../boot/uefi/main.c"
#undef efi_main

static uint8_t g_page_backing[0x4000];
static EFI_PHYSICAL_ADDRESS g_last_alloc_address;
static UINTN g_last_alloc_pages;

static EFI_STATUS
test_allocate_pages(int type, int memory_type, UINTN pages, EFI_PHYSICAL_ADDRESS *memory)
{
    (void)type;
    (void)memory_type;

    g_last_alloc_address = *memory;
    g_last_alloc_pages = pages;
    if (*memory != (EFI_PHYSICAL_ADDRESS)(uintptr_t)g_page_backing) {
        return EFI_LOAD_ERROR;
    }

    return EFI_SUCCESS;
}

static EFI_BOOT_SERVICES g_boot_services = {
    .AllocatePages = test_allocate_pages
};

static EFI_SYSTEM_TABLE g_system_table = {
    .BootServices = &g_boot_services
};

static void
test_loads_single_segment_image(void)
{
    struct {
        qos_elf64_ehdr_t ehdr;
        qos_elf64_phdr_t phdr;
        uint8_t payload[4];
    } image;
    qos_boot_info_t boot_info;
    qos_kernel_entry_t entry;

    memset(&image, 0, sizeof(image));
    memset(&boot_info, 0, sizeof(boot_info));
    memset(g_page_backing, 0xCC, sizeof(g_page_backing));
    g_last_alloc_address = 0;
    g_last_alloc_pages = 0;

    image.ehdr.e_ident[0] = 0x7F;
    image.ehdr.e_ident[1] = 'E';
    image.ehdr.e_ident[2] = 'L';
    image.ehdr.e_ident[3] = 'F';
    image.ehdr.e_ident[4] = 2;
    image.ehdr.e_ident[5] = 1;
    image.ehdr.e_type = QOS_ELF_ET_EXEC;
    image.ehdr.e_machine = QOS_ELF_EM_X86_64;
    image.ehdr.e_entry = (uint64_t)(uintptr_t)g_page_backing;
    image.ehdr.e_phoff = sizeof(qos_elf64_ehdr_t);
    image.ehdr.e_phentsize = sizeof(qos_elf64_phdr_t);
    image.ehdr.e_phnum = 1;

    image.phdr.p_type = QOS_ELF_PT_LOAD;
    image.phdr.p_offset = sizeof(qos_elf64_ehdr_t) + sizeof(qos_elf64_phdr_t);
    image.phdr.p_vaddr = (uint64_t)(uintptr_t)g_page_backing;
    image.phdr.p_paddr = (uint64_t)(uintptr_t)g_page_backing;
    image.phdr.p_filesz = sizeof(image.payload);
    image.phdr.p_memsz = 0x1000;

    image.payload[0] = 0x11;
    image.payload[1] = 0x22;
    image.payload[2] = 0x33;
    image.payload[3] = 0x44;

    assert(qos_load_elf64_image(&g_system_table, &image, sizeof(image),
        &boot_info, &entry) == EFI_SUCCESS);
    assert(g_last_alloc_address == (EFI_PHYSICAL_ADDRESS)(uintptr_t)g_page_backing);
    assert(g_last_alloc_pages == 1);
    assert(boot_info.kernel_base == (uint64_t)(uintptr_t)g_page_backing);
    assert(boot_info.kernel_size == 0x1000);
    assert((uintptr_t)entry == (uintptr_t)g_page_backing);
    assert(g_page_backing[0] == 0x11);
    assert(g_page_backing[1] == 0x22);
    assert(g_page_backing[2] == 0x33);
    assert(g_page_backing[3] == 0x44);
    assert(g_page_backing[4] == 0x00);
}

static void
test_rejects_bad_machine_type(void)
{
    qos_elf64_ehdr_t ehdr;
    qos_boot_info_t boot_info;
    qos_kernel_entry_t entry;

    memset(&ehdr, 0, sizeof(ehdr));
    memset(&boot_info, 0, sizeof(boot_info));
    ehdr.e_ident[0] = 0x7F;
    ehdr.e_ident[1] = 'E';
    ehdr.e_ident[2] = 'L';
    ehdr.e_ident[3] = 'F';
    ehdr.e_ident[4] = 2;
    ehdr.e_ident[5] = 1;
    ehdr.e_type = QOS_ELF_ET_EXEC;
    ehdr.e_machine = 0;

    assert(qos_load_elf64_image(&g_system_table, &ehdr, sizeof(ehdr),
        &boot_info, &entry) == EFI_UNSUPPORTED);
}

int
main(void)
{
    test_loads_single_segment_image();
    test_rejects_bad_machine_type();
    puts("elf_loader_test: ok");
    return 0;
}
