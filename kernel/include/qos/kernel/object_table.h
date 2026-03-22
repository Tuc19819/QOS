#ifndef QOS_KERNEL_OBJECT_TABLE_H
#define QOS_KERNEL_OBJECT_TABLE_H

#include <qos/object.h>

#define QOS_KERNEL_MAX_OBJECTS 4096
#define QOS_KERNEL_MAX_CAPS    8192

typedef struct qos_kernel_object {
    qos_object_info_t info;
    void             *payload;
} qos_kernel_object_t;

typedef struct qos_kernel_cap_entry {
    qos_cap_info_t info;
    qos_flags_t    revocation_state;  /* non-zero = revoked */
} qos_kernel_cap_entry_t;

/* ---- Object table ------------------------------------------------------ */

void         qos_object_table_init(void);
qos_status_t qos_object_alloc(qos_object_type_t type, qos_object_id_t parent_id,
                               qos_object_id_t *out_id);
qos_status_t qos_object_lookup(qos_object_id_t id, qos_kernel_object_t **out_object);

/*
 * qos_object_dealloc — return a slot to the free pool.
 * Called by subsystems (port, area, cell, store, soup, audit, process, thread)
 * when an object is destroyed.  Automatically revokes all capabilities in the
 * cap table that reference this object_id (capability auto-cascade).
 */
qos_status_t qos_object_dealloc(qos_object_id_t id);

/* ---- Capability table -------------------------------------------------- */

void         qos_cap_table_init(void);
qos_status_t qos_cap_alloc(qos_object_type_t target_type, qos_object_id_t target_id,
                            qos_rights_t rights, qos_cap_t *out_cap);
qos_status_t qos_cap_lookup(qos_cap_t cap, qos_kernel_cap_entry_t **out_entry);

/*
 * qos_cap_attenuate — derive a capability with a strict subset of rights.
 *
 * new_rights must be a non-empty subset of src_cap's rights.
 * src_cap must not be revoked.
 * Returns QOS_ERR_NO_RIGHTS if new_rights requests rights not in src_cap.
 * On success, *out_cap is a fresh capability for the same object with
 * only new_rights.
 */
qos_status_t qos_cap_attenuate(qos_cap_t src_cap, qos_rights_t new_rights,
                                qos_cap_t *out_cap);

/*
 * qos_cap_revoke — mark a capability as permanently revoked.
 *
 * own_cap  — capability with QOS_RIGHT_OWN on the same target object.
 *            Proves authority to revoke.
 * target_cap — the capability to revoke.  May be the same as own_cap
 *              (self-revocation) or a previously attenuated derivative.
 * After revocation, any lookup of target_cap returns QOS_ERR_INVALID_CAP.
 */
qos_status_t qos_cap_revoke(qos_cap_t own_cap, qos_cap_t target_cap);

#endif /* QOS_KERNEL_OBJECT_TABLE_H */
