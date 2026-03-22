/*
 * x86_64/vmem.h — x86_64 4-level page table management.
 *
 * Provides primitives for creating and modifying page tables.
 * Callers are responsible for:
 *   - allocating virtual address ranges (qos_vspace_alloc)
 *   - allocating physical backing pages (qos_pmem_alloc)
 *   - calling these functions to wire the mappings
 *
 * Page table pages are allocated from the physical memory allocator.
 * All pointer arithmetic uses direct physical addresses; the kernel is
 * expected to run in an identity-mapped or fixed-offset window at boot.
 */

#ifndef QOS_KERNEL_X86_64_VMEM_H
#define QOS_KERNEL_X86_64_VMEM_H

#include <stddef.h>
#include <stdint.h>

#include <qos/types.h>

/* ---- Page table entry flags -------------------------------------------- */

#define QOS_X86_PTE_PRESENT   (1ULL << 0)   /* mapping is valid            */
#define QOS_X86_PTE_WRITABLE  (1ULL << 1)   /* writable                    */
#define QOS_X86_PTE_USER      (1ULL << 2)   /* accessible at CPL3          */
#define QOS_X86_PTE_WT        (1ULL << 3)   /* write-through cache         */
#define QOS_X86_PTE_NC        (1ULL << 4)   /* cache disabled              */
#define QOS_X86_PTE_ACCESSED  (1ULL << 5)   /* set by CPU on access        */
#define QOS_X86_PTE_DIRTY     (1ULL << 6)   /* set by CPU on write (PT)    */
#define QOS_X86_PTE_HUGE      (1ULL << 7)   /* 2 MiB page (PD level)       */
#define QOS_X86_PTE_GLOBAL    (1ULL << 8)   /* not flushed on CR3 load     */
#define QOS_X86_PTE_NX        (1ULL << 63)  /* no execute                  */

/* Convenient combined flags for common cases. */
#define QOS_X86_MAP_KERN_RO   (QOS_X86_PTE_PRESENT | QOS_X86_PTE_NX)
#define QOS_X86_MAP_KERN_RW   (QOS_X86_PTE_PRESENT | QOS_X86_PTE_WRITABLE | QOS_X86_PTE_NX)
#define QOS_X86_MAP_KERN_RX   (QOS_X86_PTE_PRESENT)
#define QOS_X86_MAP_USER_RO   (QOS_X86_PTE_PRESENT | QOS_X86_PTE_USER | QOS_X86_PTE_NX)
#define QOS_X86_MAP_USER_RW   (QOS_X86_PTE_PRESENT | QOS_X86_PTE_WRITABLE | QOS_X86_PTE_USER | QOS_X86_PTE_NX)
#define QOS_X86_MAP_USER_RX   (QOS_X86_PTE_PRESENT | QOS_X86_PTE_USER)

/* Physical address mask for a PTE (bits 12-51). */
#define QOS_X86_PTE_ADDR_MASK 0x000FFFFFFFFFF000ULL

/* ---- API --------------------------------------------------------------- */

/*
 * qos_x86_64_pml4_create — allocate and zero a PML4 page from pmem.
 * *out_pml4_phys receives the physical address of the new PML4.
 */
qos_status_t qos_x86_64_pml4_create(uintptr_t *out_pml4_phys);

/*
 * qos_x86_64_map_pages — install PTEs mapping [virt, virt + page_count*4KiB)
 * to [phys, phys + page_count*4KiB) in the address space rooted at pml4_phys.
 *
 * flags: combination of QOS_X86_PTE_* bits (PRESENT is ORed in automatically).
 * Intermediate page-table pages are allocated from pmem as needed.
 * If a PTE already exists, it is overwritten (caller must unmap first).
 */
qos_status_t qos_x86_64_map_pages(uintptr_t pml4_phys,
                                   uintptr_t virt,
                                   uintptr_t phys,
                                   size_t    page_count,
                                   uint64_t  flags);

/*
 * qos_x86_64_unmap_pages — clear PTEs for [virt, virt + page_count*4KiB).
 * Issues INVLPG for each page.  Does NOT free physical backing pages —
 * that is the caller's (area.c) responsibility.
 * Intermediate page-table pages are NOT freed (they may cover other mappings).
 */
qos_status_t qos_x86_64_unmap_pages(uintptr_t pml4_phys,
                                     uintptr_t virt,
                                     size_t    page_count);

/*
 * qos_x86_64_pml4_copy_kernel — copy the upper-half PML4 entries (indices
 * 256-511) from the running kernel's PML4 into dst_pml4_phys.  Used when
 * creating a new process so it shares the kernel mapping.
 */
void qos_x86_64_pml4_copy_kernel(uintptr_t dst_pml4_phys);

/*
 * qos_x86_64_load_cr3 — switch to pml4_phys as the active page table root.
 * Flushes the entire TLB (except Global pages).
 */
void qos_x86_64_load_cr3(uintptr_t pml4_phys);

/*
 * qos_x86_64_invlpg — flush a single virtual page from the TLB.
 */
void qos_x86_64_invlpg(uintptr_t virt);

/*
 * qos_x86_64_phys_to_virt — convert a physical address to the kernel's
 * direct-mapped virtual address.  During Phase 2 the kernel runs in a
 * physical identity map, so this is the identity function.
 * When the kernel moves to a higher-half map this becomes KERN_VIRT_BASE + phys.
 */
static inline void *
qos_x86_64_phys_to_virt(uintptr_t phys)
{
    return (void *)phys;
}

#endif /* QOS_KERNEL_X86_64_VMEM_H */
