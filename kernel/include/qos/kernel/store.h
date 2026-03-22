#ifndef QOS_KERNEL_STORE_H
#define QOS_KERNEL_STORE_H

/*
 * store.h — Store object (root durable storage object).
 *
 * Phase 3 implementation: memory-backed.  No on-disk persistence yet.
 * The store is the root of the QOS storage hierarchy:
 *   store → soups → entries (kobjects)
 *
 * A store catalogs all soups that belong to it.  Soup creation requires
 * a capability on the store with QOS_RIGHT_CONFIGURE.
 *
 * Phase 3 limits:
 *   - Up to QOS_STORE_MAX_STORES stores system-wide.
 *   - Each store holds up to QOS_STORE_MAX_SOUPS soups.
 *
 * Rights used:
 *   QOS_RIGHT_INSPECT    — qos_store_get_info
 *   QOS_RIGHT_CONFIGURE  — qos_soup_create (caller passes store cap)
 *   QOS_RIGHT_DESTROY    — qos_store_destroy
 */

#include <qos/types.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_STORE_MAX_STORES      8
#define QOS_STORE_MAX_SOUPS      16    /* max soups catalogued per store */
#define QOS_STORE_NAME_MAX       63

#define QOS_STORE_STATE_ALIVE     0u
#define QOS_STORE_STATE_DESTROYED 1u

/* ---- Types ------------------------------------------------------------- */

typedef struct qos_store_state {
    qos_object_id_t object_id;
    uint32_t        state;
    uint32_t        soup_count;
    char            name[QOS_STORE_NAME_MAX + 1];
    qos_object_id_t soup_ids[QOS_STORE_MAX_SOUPS];
} qos_store_state_t;

/* ---- Public API -------------------------------------------------------- */

void         qos_store_table_init(void);

/*
 * qos_store_create — allocate a named, memory-backed store.
 * On success, *out_cap holds a capability with full rights.
 */
qos_status_t qos_store_create(const char *name, qos_cap_t *out_cap);

/*
 * qos_store_destroy — destroy an empty store.
 * Fails with QOS_ERR_BAD_STATE if the store still has soups.
 * Requires QOS_RIGHT_DESTROY.
 */
qos_status_t qos_store_destroy(qos_cap_t store_cap);

/* Requires QOS_RIGHT_INSPECT. */
qos_status_t qos_store_get_info(qos_cap_t store_cap, qos_store_state_t *out);

/* ---- Internal API (called by soup.c) ---------------------------------- */

/*
 * Validate a store capability and return its state pointer.
 * Does NOT check rights — callers enforce their own right requirements.
 */
qos_status_t qos_store_lookup_cap(qos_cap_t store_cap,
                                   qos_store_state_t **out_state);

/*
 * Register a soup in the store catalog.
 * Called by qos_soup_create — requires QOS_RIGHT_CONFIGURE on store_cap.
 */
qos_status_t qos_store_register_soup(qos_cap_t store_cap,
                                      qos_object_id_t soup_id);

/*
 * Unregister a soup from the store catalog by store object_id.
 * Called by qos_soup_destroy — no capability check (internal).
 */
qos_status_t qos_store_unregister_soup_by_id(qos_object_id_t store_id,
                                              qos_object_id_t soup_id);

#endif /* QOS_KERNEL_STORE_H */
