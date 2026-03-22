/*
 * vmem.c — Virtual address space allocator.
 *
 * Manages the free virtual address ranges within one qos_vspace_t.
 * Architecture-neutral: tracks ranges only, does not write page tables.
 *
 * Implementation notes:
 *   - Free-range list is kept sorted by base and merged on every insert,
 *     mirroring pmem.c but operating per-space rather than globally.
 *   - Allocation uses first-fit with alignment (power-of-two pages).
 *   - A second "mappings" array records live allocations for query/teardown.
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/vmem.h>

/* ---- Internal helpers -------------------------------------------------- */

/*
 * align_up — round |v| up to the nearest multiple of |align|.
 * align must be a power of two.
 */
static uintptr_t
align_up(uintptr_t v, uintptr_t align)
{
    return (v + align - 1) & ~(align - 1);
}

/*
 * vspace_sort_and_merge — sort the free-range list by base, then merge
 * adjacent/overlapping entries.  O(N^2) but N ≤ 256.
 */
static void
vspace_sort_and_merge(qos_vspace_t *space)
{
    size_t i, j;

    /* Insertion sort by base. */
    for (i = 1; i < space->free_count; i++) {
        uintptr_t tb = space->free_base[i];
        size_t    tp = space->free_pages[i];
        j = i;
        while (j > 0 && space->free_base[j - 1] > tb) {
            space->free_base[j]  = space->free_base[j - 1];
            space->free_pages[j] = space->free_pages[j - 1];
            j--;
        }
        space->free_base[j]  = tb;
        space->free_pages[j] = tp;
    }

    if (space->free_count < 2) {
        return;
    }

    /* Merge pass. */
    size_t out = 0;
    for (i = 1; i < space->free_count; i++) {
        uintptr_t prev_end =
            space->free_base[out] + space->free_pages[out] * QOS_VMEM_PAGE_SIZE;
        uintptr_t cur_base = space->free_base[i];

        if (cur_base <= prev_end) {
            uintptr_t cur_end =
                cur_base + space->free_pages[i] * QOS_VMEM_PAGE_SIZE;
            if (cur_end > prev_end) {
                space->free_pages[out] =
                    (cur_end - space->free_base[out]) / QOS_VMEM_PAGE_SIZE;
            }
        } else {
            out++;
            space->free_base[out]  = space->free_base[i];
            space->free_pages[out] = space->free_pages[i];
        }
    }
    space->free_count = out + 1;
}

/*
 * mapping_add — record a new live mapping.
 */
static qos_status_t
mapping_add(qos_vspace_t *space, uintptr_t virt, size_t page_count,
            uint32_t prot, uint32_t flags)
{
    if (space->mapping_count >= QOS_VMEM_MAX_MAPPINGS) {
        return QOS_ERR_LIMIT;
    }
    qos_vmapping_t *m = &space->mappings[space->mapping_count++];
    m->virt_base   = virt;
    m->page_count  = page_count;
    m->prot_flags  = prot;
    m->map_flags   = flags;
    return QOS_OK;
}

/*
 * mapping_remove — remove a live mapping by virtual base.
 */
static qos_status_t
mapping_remove(qos_vspace_t *space, uintptr_t virt)
{
    size_t i;
    for (i = 0; i < space->mapping_count; i++) {
        if (space->mappings[i].virt_base == virt) {
            size_t j;
            for (j = i; j + 1 < space->mapping_count; j++) {
                space->mappings[j] = space->mappings[j + 1];
            }
            space->mapping_count--;
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

/* ---- Public API --------------------------------------------------------- */

qos_status_t
qos_vspace_init(qos_vspace_t *space, uintptr_t base_page, size_t page_count)
{
    if (space == NULL || page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }

    qos_memset(space, 0, sizeof(*space));

    space->free_base[0]  = base_page * QOS_VMEM_PAGE_SIZE;
    space->free_pages[0] = page_count;
    space->free_count    = 1;

    return QOS_OK;
}

qos_status_t
qos_vspace_alloc(qos_vspace_t *space,
                 size_t        page_count,
                 size_t        page_align,
                 uint32_t      prot_flags,
                 uint32_t      map_flags,
                 uintptr_t     hint,
                 uintptr_t    *out_virt)
{
    size_t    i;
    uintptr_t align_bytes;

    if (space == NULL || out_virt == NULL || page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (page_align == 0) {
        page_align = 1;
    }

    align_bytes = (uintptr_t)page_align * QOS_VMEM_PAGE_SIZE;
    const size_t alloc_bytes = page_count * QOS_VMEM_PAGE_SIZE;

    /* FIXED: must map at hint exactly. */
    if ((map_flags & QOS_VMAP_FIXED) && hint != 0) {
        if (hint % QOS_VMEM_PAGE_SIZE != 0) {
            return QOS_ERR_BAD_STATE;
        }
        /* Find the free range that contains the entire [hint, hint+alloc). */
        for (i = 0; i < space->free_count; i++) {
            uintptr_t r_base = space->free_base[i];
            uintptr_t r_end  = r_base + space->free_pages[i] * QOS_VMEM_PAGE_SIZE;
            if (hint >= r_base && hint + alloc_bytes <= r_end) {
                /* Carve out [hint, hint+alloc_bytes) from this range.
                 * May split the range into up to two pieces. */
                uintptr_t before_pages = (hint - r_base) / QOS_VMEM_PAGE_SIZE;
                uintptr_t after_base   = hint + alloc_bytes;
                uintptr_t after_pages  = (r_end - after_base) / QOS_VMEM_PAGE_SIZE;

                /* Remove current range. */
                size_t j;
                for (j = i; j + 1 < space->free_count; j++) {
                    space->free_base[j]  = space->free_base[j + 1];
                    space->free_pages[j] = space->free_pages[j + 1];
                }
                space->free_count--;

                /* Re-insert left fragment. */
                if (before_pages > 0) {
                    if (space->free_count >= QOS_VMEM_MAX_FREE_RANGES) {
                        return QOS_ERR_LIMIT;
                    }
                    space->free_base[space->free_count]  = r_base;
                    space->free_pages[space->free_count] = (size_t)before_pages;
                    space->free_count++;
                    vspace_sort_and_merge(space);
                }
                /* Re-insert right fragment. */
                if (after_pages > 0) {
                    if (space->free_count >= QOS_VMEM_MAX_FREE_RANGES) {
                        return QOS_ERR_LIMIT;
                    }
                    space->free_base[space->free_count]  = after_base;
                    space->free_pages[space->free_count] = (size_t)after_pages;
                    space->free_count++;
                    vspace_sort_and_merge(space);
                }

                *out_virt = hint;
                return mapping_add(space, hint, page_count, prot_flags, map_flags);
            }
        }
        return QOS_ERR_NOT_FOUND;
    }

    /* Standard first-fit with alignment.
     * Scan free ranges; within each range find the earliest aligned start
     * that can fit page_count pages. */
    for (i = 0; i < space->free_count; i++) {
        uintptr_t r_base  = space->free_base[i];
        uintptr_t r_end   = r_base + space->free_pages[i] * QOS_VMEM_PAGE_SIZE;
        uintptr_t a_start = align_up(r_base, align_bytes);

        /* If hint is set (advisory), prefer a range at/after hint. */
        if (hint != 0 && hint > a_start) {
            uintptr_t h_aligned = align_up(hint, align_bytes);
            if (h_aligned >= r_base && h_aligned + alloc_bytes <= r_end) {
                a_start = h_aligned;
            }
        }

        if (a_start + alloc_bytes > r_end) {
            continue; /* doesn't fit in this range */
        }

        /* Found a fit at a_start. */
        uintptr_t before_pages = (a_start - r_base) / QOS_VMEM_PAGE_SIZE;
        uintptr_t after_base   = a_start + alloc_bytes;
        uintptr_t after_pages  = (r_end - after_base) / QOS_VMEM_PAGE_SIZE;

        /* Remove current range entry. */
        size_t j;
        for (j = i; j + 1 < space->free_count; j++) {
            space->free_base[j]  = space->free_base[j + 1];
            space->free_pages[j] = space->free_pages[j + 1];
        }
        space->free_count--;

        /* Re-insert left fragment if any. */
        if (before_pages > 0) {
            if (space->free_count >= QOS_VMEM_MAX_FREE_RANGES) {
                return QOS_ERR_LIMIT;
            }
            space->free_base[space->free_count]  = r_base;
            space->free_pages[space->free_count] = (size_t)before_pages;
            space->free_count++;
            vspace_sort_and_merge(space);
        }

        /* Re-insert right fragment if any. */
        if (after_pages > 0) {
            if (space->free_count >= QOS_VMEM_MAX_FREE_RANGES) {
                return QOS_ERR_LIMIT;
            }
            space->free_base[space->free_count]  = after_base;
            space->free_pages[space->free_count] = (size_t)after_pages;
            space->free_count++;
            vspace_sort_and_merge(space);
        }

        *out_virt = a_start;
        return mapping_add(space, a_start, page_count, prot_flags, map_flags);
    }

    return QOS_ERR_LIMIT; /* no suitable free range */
}

qos_status_t
qos_vspace_free(qos_vspace_t *space, uintptr_t virt, size_t page_count)
{
    qos_status_t s;

    if (space == NULL || page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (virt % QOS_VMEM_PAGE_SIZE != 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (space->free_count >= QOS_VMEM_MAX_FREE_RANGES) {
        return QOS_ERR_LIMIT;
    }

    /* Remove from live mappings (best-effort — not every free corresponds
     * to a tracked mapping, e.g. when called from area destroy). */
    mapping_remove(space, virt);

    /* Return range to free list. */
    space->free_base[space->free_count]  = virt;
    space->free_pages[space->free_count] = page_count;
    space->free_count++;
    vspace_sort_and_merge(space);

    s = QOS_OK;
    return s;
}

qos_status_t
qos_vspace_query(const qos_vspace_t *space, uintptr_t virt,
                 qos_vmapping_t *out_mapping)
{
    size_t i;

    if (space == NULL || out_mapping == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    for (i = 0; i < space->mapping_count; i++) {
        const qos_vmapping_t *m = &space->mappings[i];
        uintptr_t end = m->virt_base + m->page_count * QOS_VMEM_PAGE_SIZE;
        if (virt >= m->virt_base && virt < end) {
            *out_mapping = *m;
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

uint64_t
qos_vspace_free_page_count(const qos_vspace_t *space)
{
    uint64_t total = 0;
    size_t   i;

    if (space == NULL) {
        return 0;
    }
    for (i = 0; i < space->free_count; i++) {
        total += (uint64_t)space->free_pages[i];
    }
    return total;
}

void
qos_vspace_test_reset(qos_vspace_t *space, uintptr_t base_page, size_t page_count)
{
    qos_vspace_init(space, base_page, page_count);
}
