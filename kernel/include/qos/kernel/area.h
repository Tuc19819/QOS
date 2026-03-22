/*
 * area.h — Virtual memory area object.
 *
 * An area represents a contiguous region of virtual address space backed
 * by physical pages (anonymous, zero-fill for Phase 2).  It is a kernel
 * object tracked in the object table with an area_state_t payload.
 *
 * Lifecycle:
 *   qos_area_create  → allocates physical pages, registers kernel object,
 *                       issues a full-rights capability.
 *   qos_area_map     → allocates a virtual range in a qos_vspace_t and
 *                       writes PTEs (arch-specific).
 *   qos_area_unmap   → clears PTEs and returns the virtual range.
 *   qos_area_destroy → unmaps if mapped, frees physical pages, frees object.
 */

#ifndef QOS_KERNEL_AREA_H
#define QOS_KERNEL_AREA_H

#include <stddef.h>
#include <stdint.h>

#include <qos/types.h>
#include <qos/kernel/vmem.h>

/* ---- Area protection flags (match QOS_VMAP_PROT_* values) -------------- */

#define QOS_AREA_PROT_NONE   QOS_VMAP_PROT_NONE
#define QOS_AREA_PROT_READ   QOS_VMAP_PROT_READ
#define QOS_AREA_PROT_WRITE  QOS_VMAP_PROT_WRITE
#define QOS_AREA_PROT_EXEC   QOS_VMAP_PROT_EXEC

/* ---- Area backing types ------------------------------------------------- */

#define QOS_AREA_BACKING_ANON   0x01u   /* anonymous zero-fill (Phase 2)      */
#define QOS_AREA_BACKING_SHARED 0x02u   /* shared between processes           */

/* ---- Area state --------------------------------------------------------- */

typedef enum {
    QOS_AREA_STATE_CREATED  = 0,   /* physical pages allocated, not mapped  */
    QOS_AREA_STATE_MAPPED   = 1,   /* mapped into a virtual address space   */
    QOS_AREA_STATE_DESTROYED = 2,  /* freed; object should be removed       */
} qos_area_state_e;

typedef struct qos_area_state {
    qos_object_id_t  object_id;
    uint32_t         state;         /* qos_area_state_e                      */
    uintptr_t        phys_base;     /* physical address of first backing page */
    size_t           page_count;    /* number of 4 KiB pages                 */
    uint32_t         prot_flags;    /* QOS_AREA_PROT_*                       */
    uint32_t         backing_type;  /* QOS_AREA_BACKING_*                    */

    /* Virtual mapping state — valid only when state == MAPPED. */
    uintptr_t        mapped_virt;   /* virtual base address                  */
} qos_area_state_t;

/* ---- Public API --------------------------------------------------------- */

/*
 * qos_area_table_init — initialise the area state pool.  Must be called
 * before any other qos_area_* function.
 */
void qos_area_table_init(void);

/*
 * qos_area_create — allocate |page_count| physical pages, register a kernel
 * object, and issue a full-rights capability to the caller.
 *
 * prot_flags:    QOS_AREA_PROT_* combination
 * backing_type:  QOS_AREA_BACKING_ANON (Phase 2 only option)
 * out_cap:       receives the area capability
 */
qos_status_t qos_area_create(size_t    page_count,
                              uint32_t  prot_flags,
                              uint32_t  backing_type,
                              qos_cap_t *out_cap);

/*
 * qos_area_map — map the area's physical pages into |vspace| starting at a
 * virtual address chosen by the allocator (or at |hint| if QOS_VMAP_FIXED).
 *
 * area_cap must include QOS_RIGHT_WRITE (mapping is a mutating operation).
 * On success *out_virt receives the virtual base address.
 */
qos_status_t qos_area_map(qos_cap_t    area_cap,
                           qos_vspace_t *vspace,
                           uintptr_t    hint,
                           uint32_t     map_flags,
                           uintptr_t   *out_virt);

/*
 * qos_area_unmap — remove the area's PTEs from |vspace| and return the
 * virtual range to the free pool.  Area returns to CREATED state.
 */
qos_status_t qos_area_unmap(qos_cap_t    area_cap,
                             qos_vspace_t *vspace);

/*
 * qos_area_destroy — unmap (if mapped), free physical pages, and free the
 * kernel object + capability.
 */
qos_status_t qos_area_destroy(qos_cap_t area_cap);

/*
 * qos_area_get_info — fill *out with a copy of the area's state.
 */
qos_status_t qos_area_get_info(qos_cap_t         area_cap,
                                qos_area_state_t *out);

#endif /* QOS_KERNEL_AREA_H */
