#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/pmem.h>

/* ---- UEFI memory descriptor (UEFI spec §7.2, Table 7-7) --------------- */

/*
 * We define the descriptor locally rather than including efi_min.h, which
 * lives in the boot layer.  The layout matches the UEFI ABI exactly.
 */
typedef struct {
    uint32_t type;
    uint32_t pad;
    uint64_t physical_start;
    uint64_t virtual_start;
    uint64_t number_of_pages;  /* UEFI 4 KiB EFI pages */
    uint64_t attribute;
} pmem_efi_md_t;

/* EFI memory type for conventional (usable) RAM. */
#define EFI_CONVENTIONAL_MEMORY 7u

/* Skip the first 1 MiB of physical memory (legacy BIOS area). */
#define PMEM_LOW_CUTOFF 0x100000UL

/* ---- Module state ----------------------------------------------------- */

static qos_pmem_range_t g_free[QOS_PMEM_MAX_RANGES];
static size_t           g_range_count  = 0;
static uint64_t         g_total_pages  = 0;
static uint64_t         g_free_pages   = 0;

/* ---- Internal helpers ------------------------------------------------- */

/*
 * sort_and_merge
 *
 * Insertion-sort g_free[0..g_range_count) by base address, then merge
 * any adjacent or overlapping entries.  O(N^2) but N ≤ 64, so fine.
 */
static void
sort_and_merge(void)
{
    size_t i, j;

    /* Insertion sort */
    for (i = 1; i < g_range_count; i++) {
        qos_pmem_range_t tmp = g_free[i];
        j = i;
        while (j > 0 && g_free[j - 1].base > tmp.base) {
            g_free[j] = g_free[j - 1];
            j--;
        }
        g_free[j] = tmp;
    }

    /* Merge pass */
    if (g_range_count < 2) {
        return;
    }

    size_t out = 0;
    for (i = 1; i < g_range_count; i++) {
        uintptr_t prev_end =
            g_free[out].base +
            (uintptr_t)(g_free[out].page_count * QOS_PMEM_PAGE_SIZE);

        if (g_free[i].base <= prev_end) {
            /* Overlapping or adjacent — extend out if needed. */
            uintptr_t new_end =
                g_free[i].base +
                (uintptr_t)(g_free[i].page_count * QOS_PMEM_PAGE_SIZE);
            if (new_end > prev_end) {
                g_free[out].page_count =
                    (size_t)((new_end - g_free[out].base) / QOS_PMEM_PAGE_SIZE);
            }
        } else {
            out++;
            g_free[out] = g_free[i];
        }
    }
    g_range_count = out + 1;
}

/* ---- Public API ------------------------------------------------------- */

void
qos_pmem_init(const qos_boot_info_t *boot_info)
{
    const uint8_t *map_base;
    uint64_t       n_entries;
    uint64_t       i;

    if (boot_info == NULL ||
        boot_info->memory_map_base == 0 ||
        boot_info->memory_map_desc_size == 0) {
        return;
    }

    map_base  = (const uint8_t *)(uintptr_t)boot_info->memory_map_base;
    n_entries = boot_info->memory_map_size / boot_info->memory_map_desc_size;

    for (i = 0; i < n_entries; i++) {
        const pmem_efi_md_t *md =
            (const pmem_efi_md_t *)(map_base +
                i * boot_info->memory_map_desc_size);

        if (md->type != EFI_CONVENTIONAL_MEMORY) {
            continue;
        }

        uintptr_t base  = (uintptr_t)md->physical_start;
        size_t    pages = (size_t)md->number_of_pages;

        /* Skip regions entirely below the 1 MiB mark. */
        if (base + pages * QOS_PMEM_PAGE_SIZE <= PMEM_LOW_CUTOFF) {
            continue;
        }

        /* Trim regions that start below 1 MiB. */
        if (base < PMEM_LOW_CUTOFF) {
            size_t trim = (PMEM_LOW_CUTOFF - base) / QOS_PMEM_PAGE_SIZE;
            if (trim >= pages) {
                continue;
            }
            base  += trim * QOS_PMEM_PAGE_SIZE;
            pages -= trim;
        }

        if (pages == 0) {
            continue;
        }

        qos_pmem_add_range(base, pages);
        g_total_pages += (uint64_t)pages;
    }
}

qos_status_t
qos_pmem_add_range(uintptr_t base, size_t page_count)
{
    if (page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (base % QOS_PMEM_PAGE_SIZE != 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (g_range_count >= QOS_PMEM_MAX_RANGES) {
        return QOS_ERR_LIMIT;
    }

    g_free[g_range_count].base       = base;
    g_free[g_range_count].page_count = page_count;
    g_range_count++;
    g_free_pages += (uint64_t)page_count;

    sort_and_merge();
    return QOS_OK;
}

qos_status_t
qos_pmem_alloc(size_t page_count, uintptr_t *out_phys)
{
    size_t i, j;

    if (out_phys == NULL || page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }

    for (i = 0; i < g_range_count; i++) {
        if (g_free[i].page_count >= page_count) {
            *out_phys            = g_free[i].base;
            g_free[i].base      += page_count * QOS_PMEM_PAGE_SIZE;
            g_free[i].page_count -= page_count;
            g_free_pages         -= (uint64_t)page_count;

            /* Remove exhausted entry. */
            if (g_free[i].page_count == 0) {
                for (j = i; j + 1 < g_range_count; j++) {
                    g_free[j] = g_free[j + 1];
                }
                g_range_count--;
            }
            return QOS_OK;
        }
    }

    return QOS_ERR_LIMIT; /* Out of contiguous physical memory. */
}

qos_status_t
qos_pmem_free(uintptr_t phys, size_t page_count)
{
    if (page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (phys % QOS_PMEM_PAGE_SIZE != 0) {
        return QOS_ERR_BAD_STATE;
    }

    return qos_pmem_add_range(phys, page_count);
}

uint64_t
qos_pmem_total_pages(void)
{
    return g_total_pages;
}

uint64_t
qos_pmem_free_page_count(void)
{
    return g_free_pages;
}

void
qos_pmem_test_reset(void)
{
    qos_memset(g_free,      0, sizeof(g_free));
    g_range_count = 0;
    g_total_pages = 0;
    g_free_pages  = 0;
}
