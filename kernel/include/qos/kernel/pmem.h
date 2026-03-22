#ifndef QOS_KERNEL_PMEM_H
#define QOS_KERNEL_PMEM_H

/*
 * Physical Memory Allocator
 *
 * Manages free physical page frames.  Uses a sorted free-range list
 * (up to QOS_PMEM_MAX_RANGES contiguous regions).  Allocation takes
 * from the first region large enough; free inserts and merges adjacent
 * regions.
 *
 * This is an intentionally simple design for Phase 1 bring-up.  It can
 * be replaced with a zone-based buddy allocator once the kernel heap and
 * virtual memory layers exist.
 *
 * All addresses are physical byte addresses.  All sizes are in pages.
 * PAGE_SIZE is fixed at 4096 bytes (4 KiB).
 */

#include <stddef.h>
#include <stdint.h>
#include <qos/types.h>
#include <qos/boot_info.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_PMEM_PAGE_SIZE   4096UL
#define QOS_PMEM_PAGE_SHIFT  12
#define QOS_PMEM_MAX_RANGES  64

/* Round a byte address down / up to the nearest page boundary. */
#define QOS_PAGE_ALIGN_DOWN(x) \
    ((uintptr_t)(x) & ~((uintptr_t)(QOS_PMEM_PAGE_SIZE - 1)))
#define QOS_PAGE_ALIGN_UP(x) \
    (((uintptr_t)(x) + (QOS_PMEM_PAGE_SIZE - 1)) & ~((uintptr_t)(QOS_PMEM_PAGE_SIZE - 1)))

/* ---- Types ------------------------------------------------------------- */

/* A contiguous run of free physical pages. */
typedef struct qos_pmem_range {
    uintptr_t base;        /* physical byte address of first page */
    size_t    page_count;  /* number of contiguous free pages     */
} qos_pmem_range_t;

/* ---- API --------------------------------------------------------------- */

/*
 * qos_pmem_init
 *
 * Parse the UEFI memory map supplied in boot_info and add all
 * EfiConventionalMemory regions (page-aligned, above 1 MiB) to the
 * free list.  Must be called once before any other pmem function.
 */
void qos_pmem_init(const qos_boot_info_t *boot_info);

/*
 * qos_pmem_add_range
 *
 * Add [base, base + page_count * PAGE_SIZE) to the free list.
 * Useful for test harnesses and for the kernel to donate memory
 * it no longer needs (e.g. init-only code).  base must be page-aligned.
 */
qos_status_t qos_pmem_add_range(uintptr_t base, size_t page_count);

/*
 * qos_pmem_alloc
 *
 * Allocate page_count contiguous physical pages.  Returns the physical
 * base address in *out_phys on success.
 *
 * Returns QOS_ERR_LIMIT if no contiguous region large enough exists.
 */
qos_status_t qos_pmem_alloc(size_t page_count, uintptr_t *out_phys);

/*
 * qos_pmem_free
 *
 * Return page_count pages starting at phys to the free list.
 * phys must be page-aligned and must not overlap an already-free region.
 */
qos_status_t qos_pmem_free(uintptr_t phys, size_t page_count);

/* Diagnostic accessors. */
uint64_t qos_pmem_total_pages(void);
uint64_t qos_pmem_free_page_count(void);

/*
 * qos_pmem_test_reset
 *
 * Zero all allocator state.  Only for test harnesses.
 * Must not be called in production kernel code.
 */
void qos_pmem_test_reset(void);

#endif /* QOS_KERNEL_PMEM_H */
