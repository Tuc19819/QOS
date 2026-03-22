/*
 * arch/x86_64/vmem.c — x86_64 4-level page table management.
 *
 * Implements page table creation, mapping, and unmapping using the pmem
 * physical allocator for intermediate table pages.
 *
 * Memory model during Phase 2:
 *   The kernel runs in an identity-mapped window (virtual == physical).
 *   qos_x86_64_phys_to_virt() is therefore the identity function.
 *   When we move to a higher-half kernel this function must be updated,
 *   but all callers go through it so the change is localised.
 *
 * Page table structure (AMD64 Vol. 2, §5.3):
 *   PML4   [47:39]  → PDPT
 *   PDPT   [38:30]  → PD
 *   PD     [29:21]  → PT
 *   PT     [20:12]  → Physical page
 *   Offset [11:0]
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/pmem.h>
#include <qos/kernel/x86_64/vmem.h>

/* ---- Address decode helpers -------------------------------------------- */

#define PML4_IDX(va) (((va) >> 39) & 0x1FFu)
#define PDPT_IDX(va) (((va) >> 30) & 0x1FFu)
#define PD_IDX(va)   (((va) >> 21) & 0x1FFu)
#define PT_IDX(va)   (((va) >> 12) & 0x1FFu)

#define ENTRIES_PER_TABLE 512u
#define PAGE_TABLE_PAGES  1u     /* each page table is exactly one 4 KiB page */

/* ---- Internal helpers -------------------------------------------------- */

/*
 * pte_alloc_table — allocate one 4 KiB page for a new page table level,
 * zero it, and return its physical address.
 */
static qos_status_t
pte_alloc_table(uintptr_t *out_phys)
{
    qos_status_t s = qos_pmem_alloc(PAGE_TABLE_PAGES, out_phys);
    if (s != QOS_OK) {
        return s;
    }
    qos_memset(qos_x86_64_phys_to_virt(*out_phys), 0, QOS_PMEM_PAGE_SIZE);
    return QOS_OK;
}

/*
 * pte_table_ptr — return a pointer to entry |idx| in the page table whose
 * physical address is |table_phys|.
 */
static uint64_t *
pte_entry(uintptr_t table_phys, uint32_t idx)
{
    uint64_t *table = (uint64_t *)qos_x86_64_phys_to_virt(table_phys);
    return &table[idx];
}

/*
 * pte_ensure_table — given a parent PTE pointer, ensure the next-level table
 * exists (allocating it if necessary).  Returns the physical address of the
 * next-level table in *out_child_phys.
 *
 * inherit_flags: flags to set when creating a new entry (e.g. PRESENT|WRITABLE|USER).
 */
static qos_status_t
pte_ensure_table(uint64_t  *parent_pte,
                 uint64_t   inherit_flags,
                 uintptr_t *out_child_phys)
{
    if (*parent_pte & QOS_X86_PTE_PRESENT) {
        *out_child_phys = *parent_pte & QOS_X86_PTE_ADDR_MASK;
        return QOS_OK;
    }

    uintptr_t child_phys;
    qos_status_t s = pte_alloc_table(&child_phys);
    if (s != QOS_OK) {
        return s;
    }

    *parent_pte = child_phys | QOS_X86_PTE_PRESENT | inherit_flags;
    *out_child_phys = child_phys;
    return QOS_OK;
}

/* ---- Public API --------------------------------------------------------- */

qos_status_t
qos_x86_64_pml4_create(uintptr_t *out_pml4_phys)
{
    if (out_pml4_phys == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return pte_alloc_table(out_pml4_phys);
}

qos_status_t
qos_x86_64_map_pages(uintptr_t pml4_phys,
                     uintptr_t virt,
                     uintptr_t phys,
                     size_t    page_count,
                     uint64_t  flags)
{
    size_t    i;
    uintptr_t v, p;

    if (page_count == 0) {
        return QOS_OK;
    }
    if (virt % QOS_PMEM_PAGE_SIZE != 0 || phys % QOS_PMEM_PAGE_SIZE != 0) {
        return QOS_ERR_BAD_STATE;
    }

    /* Flags used when creating intermediate page table entries.
     * We set WRITABLE and (if user mapping) USER so that the upper levels
     * don't block access; the leaf PT entry controls the actual permissions. */
    uint64_t inter_flags = QOS_X86_PTE_WRITABLE;
    if (flags & QOS_X86_PTE_USER) {
        inter_flags |= QOS_X86_PTE_USER;
    }

    for (i = 0; i < page_count; i++) {
        v = virt + (uintptr_t)i * QOS_PMEM_PAGE_SIZE;
        p = phys + (uintptr_t)i * QOS_PMEM_PAGE_SIZE;

        /* Walk / build the four-level hierarchy. */
        uintptr_t  pdpt_phys, pd_phys, pt_phys;
        uint64_t  *pml4e, *pdpte, *pde, *pte;
        qos_status_t s;

        pml4e = pte_entry(pml4_phys, PML4_IDX(v));
        s = pte_ensure_table(pml4e, inter_flags, &pdpt_phys);
        if (s != QOS_OK) { return s; }

        pdpte = pte_entry(pdpt_phys, PDPT_IDX(v));
        s = pte_ensure_table(pdpte, inter_flags, &pd_phys);
        if (s != QOS_OK) { return s; }

        pde = pte_entry(pd_phys, PD_IDX(v));
        s = pte_ensure_table(pde, inter_flags, &pt_phys);
        if (s != QOS_OK) { return s; }

        pte = pte_entry(pt_phys, PT_IDX(v));
        *pte = (p & QOS_X86_PTE_ADDR_MASK) | QOS_X86_PTE_PRESENT | flags;
    }

    return QOS_OK;
}

qos_status_t
qos_x86_64_unmap_pages(uintptr_t pml4_phys,
                       uintptr_t virt,
                       size_t    page_count)
{
    size_t    i;
    uintptr_t v;

    if (page_count == 0) {
        return QOS_OK;
    }
    if (virt % QOS_PMEM_PAGE_SIZE != 0) {
        return QOS_ERR_BAD_STATE;
    }

    for (i = 0; i < page_count; i++) {
        v = virt + (uintptr_t)i * QOS_PMEM_PAGE_SIZE;

        uint64_t *pml4e = pte_entry(pml4_phys, PML4_IDX(v));
        if (!(*pml4e & QOS_X86_PTE_PRESENT)) { continue; }

        uintptr_t pdpt_phys = *pml4e & QOS_X86_PTE_ADDR_MASK;
        uint64_t *pdpte = pte_entry(pdpt_phys, PDPT_IDX(v));
        if (!(*pdpte & QOS_X86_PTE_PRESENT)) { continue; }

        uintptr_t pd_phys = *pdpte & QOS_X86_PTE_ADDR_MASK;
        uint64_t *pde = pte_entry(pd_phys, PD_IDX(v));
        if (!(*pde & QOS_X86_PTE_PRESENT)) { continue; }

        uintptr_t pt_phys = *pde & QOS_X86_PTE_ADDR_MASK;
        uint64_t *pte = pte_entry(pt_phys, PT_IDX(v));
        *pte = 0;

        qos_x86_64_invlpg(v);
    }

    return QOS_OK;
}

void
qos_x86_64_pml4_copy_kernel(uintptr_t dst_pml4_phys)
{
    /* Read the current CR3 to find the running kernel's PML4. */
    uintptr_t src_pml4_phys;
    __asm__ volatile("mov %%cr3, %0" : "=r"(src_pml4_phys));
    src_pml4_phys &= QOS_X86_PTE_ADDR_MASK;

    /* Copy upper-half entries (indices 256-511). */
    uint64_t *src = (uint64_t *)qos_x86_64_phys_to_virt(src_pml4_phys);
    uint64_t *dst = (uint64_t *)qos_x86_64_phys_to_virt(dst_pml4_phys);
    size_t i;
    for (i = 256; i < 512; i++) {
        dst[i] = src[i];
    }
}

void
qos_x86_64_load_cr3(uintptr_t pml4_phys)
{
    __asm__ volatile("mov %0, %%cr3" : : "r"(pml4_phys) : "memory");
}

void
qos_x86_64_invlpg(uintptr_t virt)
{
    __asm__ volatile("invlpg (%0)" : : "r"(virt) : "memory");
}
