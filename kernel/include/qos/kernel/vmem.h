/*
 * vmem.h — Virtual address space allocator.
 *
 * Manages the free virtual address ranges within one address space.
 * Architecture-neutral: allocates/frees virtual ranges; does not write
 * page tables.  Page table manipulation lives in arch/x86_64/vmem.c.
 *
 * Design mirrors pmem: sorted free-range list, first-fit with alignment,
 * merge on free.  One qos_vspace_t lives per process.
 */

#ifndef QOS_KERNEL_VMEM_H
#define QOS_KERNEL_VMEM_H

#include <stddef.h>
#include <stdint.h>

#include <qos/types.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_VMEM_PAGE_SIZE      4096UL
#define QOS_VMEM_PAGE_SHIFT     12
#define QOS_VMEM_MAX_FREE_RANGES 256   /* sorted free-range slots per space  */
#define QOS_VMEM_MAX_MAPPINGS    256   /* tracked live mappings per space     */

/* ---- Protection / mapping flags ---------------------------------------- */

/* Protection flags — what the CPU may do with the region. */
#define QOS_VMAP_PROT_NONE   0x00u
#define QOS_VMAP_PROT_READ   0x01u
#define QOS_VMAP_PROT_WRITE  0x02u
#define QOS_VMAP_PROT_EXEC   0x04u

/* Mapping flags — how the region is backed. */
#define QOS_VMAP_ANON        0x100u  /* anonymous zero-fill pages            */
#define QOS_VMAP_FIXED       0x200u  /* must map at hint exactly             */
#define QOS_VMAP_KERN        0x400u  /* kernel-only (no user access)         */

/* ---- Types ------------------------------------------------------------- */

typedef struct qos_vmapping {
    uintptr_t virt_base;    /* page-aligned virtual base */
    size_t    page_count;
    uint32_t  prot_flags;
    uint32_t  map_flags;
} qos_vmapping_t;

typedef struct qos_vspace {
    /* Free virtual address ranges, sorted by base, merged on free. */
    uintptr_t  free_base[QOS_VMEM_MAX_FREE_RANGES];
    size_t     free_pages[QOS_VMEM_MAX_FREE_RANGES];
    size_t     free_count;

    /* Live mapping records (for tracking and teardown). */
    qos_vmapping_t mappings[QOS_VMEM_MAX_MAPPINGS];
    size_t         mapping_count;

    /* Physical address of this space's PML4 (set by arch layer at process
     * creation; zero until qos_x86_64_pml4_create is called). */
    uintptr_t  pml4_phys;
} qos_vspace_t;

/* ---- API --------------------------------------------------------------- */

/*
 * qos_vspace_init — initialise |space| to manage the virtual range
 * [base_page * PAGE_SIZE, (base_page + page_count) * PAGE_SIZE).
 *
 * Typically called once with the user address range:
 *   base_page  = 1           (skip null page)
 *   page_count = 0x7FFFFFFF  (lower 128 TiB minus one page)
 */
qos_status_t qos_vspace_init(qos_vspace_t *space,
                              uintptr_t    base_page,
                              size_t       page_count);

/*
 * qos_vspace_alloc — allocate |page_count| contiguous virtual pages from
 * |space|, aligned to |page_align| pages (must be a power of two >= 1).
 *
 * If (map_flags & QOS_VMAP_FIXED) and hint != 0, the allocation must start
 * exactly at hint (page-aligned).  Returns QOS_ERR_BAD_STATE if the range
 * is not free.
 *
 * Otherwise, hint is advisory (best-effort; ignored if not available).
 *
 * On success, *out_virt receives the virtual base address (page-aligned).
 */
qos_status_t qos_vspace_alloc(qos_vspace_t *space,
                               size_t       page_count,
                               size_t       page_align,
                               uint32_t     prot_flags,
                               uint32_t     map_flags,
                               uintptr_t    hint,
                               uintptr_t   *out_virt);

/*
 * qos_vspace_free — return |page_count| pages starting at |virt| to the
 * free pool.  virt must be page-aligned.
 */
qos_status_t qos_vspace_free(qos_vspace_t *space,
                              uintptr_t    virt,
                              size_t       page_count);

/*
 * qos_vspace_query — find the live mapping containing virtual address |virt|.
 * Returns QOS_ERR_NOT_FOUND if no mapping covers that address.
 */
qos_status_t qos_vspace_query(const qos_vspace_t *space,
                               uintptr_t           virt,
                               qos_vmapping_t     *out_mapping);

uint64_t qos_vspace_free_page_count(const qos_vspace_t *space);

/* Test helper — equivalent to qos_vspace_init but also clears mapping list. */
void qos_vspace_test_reset(qos_vspace_t *space,
                            uintptr_t    base_page,
                            size_t       page_count);

#endif /* QOS_KERNEL_VMEM_H */
