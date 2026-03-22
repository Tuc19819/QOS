/*
 * area.c — Virtual memory area object.
 *
 * An area is a contiguous physical+virtual memory region.  In Phase 2 areas
 * are always anonymous (zero-fill).  Shared and file-backed areas come later.
 *
 * The area_state_t payload is stored in a static pool here and referenced
 * via the kernel object table's payload pointer (same pattern as port.c).
 *
 * On host (QOS_HOST_TEST), the arch-specific mapping call is a no-op so
 * that area tests compile and run without real page tables.
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/area.h>
#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/pmem.h>
#include <qos/kernel/vmem.h>

#ifndef QOS_HOST_TEST
#  include <qos/kernel/x86_64/vmem.h>
#endif

/* ---- Module state ------------------------------------------------------ */

static qos_area_state_t g_area_pool[64];
static uint8_t          g_area_in_use[64];
static const size_t     g_area_pool_size =
    sizeof(g_area_pool) / sizeof(g_area_pool[0]);

/* ---- Internal helpers -------------------------------------------------- */

static qos_area_state_t *
area_pool_alloc(void)
{
    size_t i;
    for (i = 0; i < g_area_pool_size; i++) {
        if (!g_area_in_use[i]) {
            g_area_in_use[i] = 1;
            qos_memset(&g_area_pool[i], 0, sizeof(g_area_pool[i]));
            return &g_area_pool[i];
        }
    }
    return NULL;
}

static void
area_pool_free(qos_area_state_t *st)
{
    size_t i;
    for (i = 0; i < g_area_pool_size; i++) {
        if (&g_area_pool[i] == st) {
            g_area_in_use[i] = 0;
            return;
        }
    }
}

/*
 * area_state_from_cap — resolve a cap to a live area_state_t.
 * Checks type, required rights, and revocation.
 */
static qos_status_t
area_state_from_cap(qos_cap_t cap, qos_rights_t required,
                    qos_area_state_t **out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_kernel_object_t    *obj;
    qos_status_t            s;

    s = qos_cap_lookup(cap, &cap_entry);
    if (s != QOS_OK) { return s; }

    if (cap_entry->info.target_type != QOS_OBJECT_AREA) {
        return QOS_ERR_WRONG_TYPE;
    }
    if ((cap_entry->info.rights & required) != required) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }

    s = qos_object_lookup(cap_entry->info.target_id, &obj);
    if (s != QOS_OK) { return s; }

    *out_state = (qos_area_state_t *)obj->payload;
    if (*out_state == NULL) { return QOS_ERR_BAD_STATE; }
    return QOS_OK;
}

/* ---- Public API --------------------------------------------------------- */

void
qos_area_table_init(void)
{
    qos_memset(g_area_pool,    0, sizeof(g_area_pool));
    qos_memset(g_area_in_use,  0, sizeof(g_area_in_use));
}

qos_status_t
qos_area_create(size_t page_count, uint32_t prot_flags,
                uint32_t backing_type, qos_cap_t *out_cap)
{
    qos_area_state_t *st;
    qos_object_id_t   obj_id;
    qos_kernel_object_t *obj;
    qos_status_t      s;
    uintptr_t         phys;

    if (out_cap == NULL || page_count == 0) {
        return QOS_ERR_BAD_STATE;
    }
    if (backing_type != QOS_AREA_BACKING_ANON) {
        return QOS_ERR_UNSUPPORTED; /* only anon in Phase 2 */
    }

    /* Allocate physical backing pages. */
    s = qos_pmem_alloc(page_count, &phys);
    if (s != QOS_OK) { return s; }

    /* Zero the pages (anonymous = zero-fill). */
    qos_memset(
        /* host: direct ptr; kernel: identity map */
        (void *)phys,
        0,
        page_count * QOS_VMEM_PAGE_SIZE
    );

    /* Allocate area state slot. */
    st = area_pool_alloc();
    if (st == NULL) {
        qos_pmem_free(phys, page_count);
        return QOS_ERR_LIMIT;
    }

    /* Register kernel object. */
    s = qos_object_alloc(QOS_OBJECT_AREA, 0, &obj_id);
    if (s != QOS_OK) {
        area_pool_free(st);
        qos_pmem_free(phys, page_count);
        return s;
    }

    /* Wire payload. */
    s = qos_object_lookup(obj_id, &obj);
    if (s != QOS_OK) {
        area_pool_free(st);
        qos_pmem_free(phys, page_count);
        return s;
    }
    obj->payload = st;

    /* Fill state. */
    st->object_id    = obj_id;
    st->state        = QOS_AREA_STATE_CREATED;
    st->phys_base    = phys;
    st->page_count   = page_count;
    st->prot_flags   = prot_flags;
    st->backing_type = backing_type;
    st->mapped_virt  = 0;

    /* Issue full-rights capability. */
    s = qos_cap_alloc(QOS_OBJECT_AREA, obj_id,
        QOS_RIGHT_INSPECT | QOS_RIGHT_READ | QOS_RIGHT_WRITE |
        QOS_RIGHT_CONFIGURE | QOS_RIGHT_DESTROY,
        out_cap);
    if (s != QOS_OK) {
        area_pool_free(st);
        qos_pmem_free(phys, page_count);
        return s;
    }

    return QOS_OK;
}

qos_status_t
qos_area_map(qos_cap_t    area_cap,
             qos_vspace_t *vspace,
             uintptr_t    hint,
             uint32_t     map_flags,
             uintptr_t   *out_virt)
{
    qos_area_state_t *st;
    qos_status_t      s;
    uintptr_t         virt;

    if (vspace == NULL || out_virt == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = area_state_from_cap(area_cap, QOS_RIGHT_WRITE, &st);
    if (s != QOS_OK) { return s; }

    if (st->state != QOS_AREA_STATE_CREATED) {
        return QOS_ERR_BAD_STATE; /* already mapped or destroyed */
    }

    /* Compute alignment: 1 page for most areas; could be larger for huge. */
    size_t page_align = 1;

    s = qos_vspace_alloc(vspace, st->page_count, page_align,
                         st->prot_flags, map_flags, hint, &virt);
    if (s != QOS_OK) { return s; }

#ifndef QOS_HOST_TEST
    /* Build PTE flags from area protection. */
    uint64_t pte_flags = 0;
    if (st->prot_flags & QOS_AREA_PROT_WRITE) { pte_flags |= QOS_X86_PTE_WRITABLE; }
    if (!(st->prot_flags & QOS_AREA_PROT_EXEC)) { pte_flags |= QOS_X86_PTE_NX; }
    if (!(map_flags & QOS_VMAP_KERN)) { pte_flags |= QOS_X86_PTE_USER; }

    s = qos_x86_64_map_pages(vspace->pml4_phys, virt, st->phys_base,
                              st->page_count, pte_flags);
    if (s != QOS_OK) {
        qos_vspace_free(vspace, virt, st->page_count);
        return s;
    }
#endif

    st->state       = QOS_AREA_STATE_MAPPED;
    st->mapped_virt = virt;
    *out_virt       = virt;
    return QOS_OK;
}

qos_status_t
qos_area_unmap(qos_cap_t area_cap, qos_vspace_t *vspace)
{
    qos_area_state_t *st;
    qos_status_t      s;

    if (vspace == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = area_state_from_cap(area_cap, QOS_RIGHT_WRITE, &st);
    if (s != QOS_OK) { return s; }

    if (st->state != QOS_AREA_STATE_MAPPED) {
        return QOS_ERR_BAD_STATE;
    }

#ifndef QOS_HOST_TEST
    qos_x86_64_unmap_pages(vspace->pml4_phys, st->mapped_virt, st->page_count);
#endif

    qos_vspace_free(vspace, st->mapped_virt, st->page_count);

    st->state       = QOS_AREA_STATE_CREATED;
    st->mapped_virt = 0;
    return QOS_OK;
}

qos_status_t
qos_area_destroy(qos_cap_t area_cap)
{
    qos_area_state_t *st;
    qos_status_t      s;

    s = area_state_from_cap(area_cap, QOS_RIGHT_DESTROY, &st);
    if (s != QOS_OK) { return s; }

    if (st->state == QOS_AREA_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }

    /* Unmap handled externally; caller must unmap before destroying,
     * or pass a vspace to area_destroy.  For Phase 2, assert not mapped. */
    if (st->state == QOS_AREA_STATE_MAPPED) {
        return QOS_ERR_BAD_STATE; /* must unmap first */
    }

    qos_pmem_free(st->phys_base, st->page_count);

    st->state = QOS_AREA_STATE_DESTROYED;
    area_pool_free(st);
    return QOS_OK;
}

qos_status_t
qos_area_get_info(qos_cap_t area_cap, qos_area_state_t *out)
{
    qos_area_state_t *st;
    qos_status_t      s;

    if (out == NULL) { return QOS_ERR_BAD_STATE; }

    s = area_state_from_cap(area_cap, QOS_RIGHT_INSPECT, &st);
    if (s != QOS_OK) { return s; }

    *out = *st;
    return QOS_OK;
}
