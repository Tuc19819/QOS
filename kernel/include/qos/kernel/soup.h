#ifndef QOS_KERNEL_SOUP_H
#define QOS_KERNEL_SOUP_H

/*
 * soup.h — Soup object (typed durable collection within a store).
 *
 * A soup holds typed records ("entries") that share a declared schema.
 * Each entry has: a stable entry_id, schema_id, versioned payload,
 * optional tags, and timestamps.
 *
 * Phase 3 implementation: memory-backed, linear-scan "indexes".
 * Real B-tree indexes are Phase 4+.
 *
 * Phase 3 limits:
 *   - Up to QOS_SOUP_MAX_SOUPS soups system-wide.
 *   - Up to QOS_SOUP_MAX_ENTRIES live entries per soup.
 *   - Payload up to QOS_SOUP_PAYLOAD_MAX bytes (inline).
 *   - Up to QOS_SOUP_TAG_MAX_COUNT tags per entry.
 *
 * Rights used:
 *   QOS_RIGHT_INSPECT  — qos_soup_get_info
 *   QOS_RIGHT_READ     — qos_soup_get, qos_soup_count, qos_soup_find_by_tag
 *   QOS_RIGHT_WRITE    — qos_soup_insert, qos_soup_update, qos_soup_delete,
 *                        qos_soup_add_tag
 *   QOS_RIGHT_DESTROY  — qos_soup_destroy
 *
 * Entry IDs are stable, unique 64-bit values assigned at insert time.
 * They are scoped to the soup (not kernel object table entries).
 */

#include <qos/types.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_SOUP_MAX_SOUPS         16
#define QOS_SOUP_MAX_ENTRIES       32   /* max live entries per soup */
#define QOS_SOUP_NAME_MAX          63
#define QOS_SOUP_PAYLOAD_MAX      128   /* max inline payload bytes  */
#define QOS_SOUP_TAG_MAX_COUNT      4
#define QOS_SOUP_TAG_MAX_LEN       16

#define QOS_SOUP_STATE_ALIVE        0u
#define QOS_SOUP_STATE_DESTROYED    1u

/* ---- Types ------------------------------------------------------------- */

typedef uint64_t qos_schema_id_t;

/*
 * A single entry (record) inside a soup.
 * Returned by qos_soup_get().
 */
typedef struct qos_soup_entry {
    qos_object_id_t entry_id;
    qos_schema_id_t schema_id;
    uint32_t        version;
    uint64_t        created_ns;
    uint64_t        updated_ns;
    uint8_t         payload[QOS_SOUP_PAYLOAD_MAX];
    uint32_t        payload_size;
    char            tags[QOS_SOUP_TAG_MAX_COUNT][QOS_SOUP_TAG_MAX_LEN + 1];
    uint32_t        tag_count;
} qos_soup_entry_t;

/*
 * Soup metadata returned by qos_soup_get_info().
 */
typedef struct qos_soup_state {
    qos_object_id_t object_id;
    qos_object_id_t store_id;
    qos_schema_id_t schema_id;     /* declared schema for this soup */
    uint32_t        state;
    uint32_t        entry_count;   /* live entries currently         */
    char            name[QOS_SOUP_NAME_MAX + 1];
} qos_soup_state_t;

/* ---- API --------------------------------------------------------------- */

void qos_soup_table_init(void);

/*
 * qos_soup_create
 *
 * Create a new typed collection in the given store.
 * Requires QOS_RIGHT_CONFIGURE on store_cap.
 * On success, *out_cap holds a capability with full rights on the soup.
 */
qos_status_t qos_soup_create(qos_cap_t store_cap, const char *name,
                              qos_schema_id_t schema_id, qos_cap_t *out_cap);

/*
 * qos_soup_destroy
 *
 * Destroy an empty soup and remove it from its store's catalog.
 * Fails with QOS_ERR_BAD_STATE if the soup still has live entries.
 * Requires QOS_RIGHT_DESTROY.
 */
qos_status_t qos_soup_destroy(qos_cap_t soup_cap);

/*
 * qos_soup_insert
 *
 * Insert a new entry.  schema_id must match the soup's declared schema.
 * On success, *out_entry_id is the stable ID for this entry.
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_soup_insert(qos_cap_t soup_cap, qos_schema_id_t schema_id,
                              const void *payload, uint32_t payload_size,
                              qos_object_id_t *out_entry_id);

/*
 * qos_soup_get
 *
 * Retrieve a copy of an entry by its stable entry_id.
 * Requires QOS_RIGHT_READ.
 */
qos_status_t qos_soup_get(qos_cap_t soup_cap, qos_object_id_t entry_id,
                           qos_soup_entry_t *out_entry);

/*
 * qos_soup_update
 *
 * Replace the payload of an existing entry; increments version.
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_soup_update(qos_cap_t soup_cap, qos_object_id_t entry_id,
                              const void *payload, uint32_t payload_size);

/*
 * qos_soup_delete
 *
 * Remove an entry from the soup.  Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_soup_delete(qos_cap_t soup_cap, qos_object_id_t entry_id);

/* Count of live entries.  Requires QOS_RIGHT_READ. */
qos_status_t qos_soup_count(qos_cap_t soup_cap, uint32_t *out_count);

/* Soup metadata.  Requires QOS_RIGHT_INSPECT. */
qos_status_t qos_soup_get_info(qos_cap_t soup_cap, qos_soup_state_t *out);

/*
 * qos_soup_add_tag — add a tag string to an existing entry.
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_soup_add_tag(qos_cap_t soup_cap, qos_object_id_t entry_id,
                               const char *tag);

/*
 * qos_soup_find_by_tag — linear scan for entries with a matching tag.
 * Fills out_ids[0..max_ids-1], sets *out_count to number found.
 * Requires QOS_RIGHT_READ.
 */
qos_status_t qos_soup_find_by_tag(qos_cap_t soup_cap, const char *tag,
                                   qos_object_id_t *out_ids, uint32_t max_ids,
                                   uint32_t *out_count);

/*
 * qos_soup_query — return entry IDs matching an optional schema_id filter.
 *
 * Fills out_ids[0..max_ids-1] with stable entry IDs.
 * If schema_id == 0, all live entries in the soup are returned.
 * If schema_id != 0, only entries whose schema_id matches are returned.
 * Sets *out_count to the number of IDs written (capped at max_ids).
 * Requires QOS_RIGHT_READ.
 */
qos_status_t qos_soup_query(qos_cap_t soup_cap, qos_schema_id_t schema_id,
                             qos_object_id_t *out_ids, uint32_t max_ids,
                             uint32_t *out_count);

/*
 * qos_soup_snapshot — save a point-in-time copy of all live entries.
 *
 * Saves up to QOS_SOUP_SNAPSHOT_MAX_ENTRIES entries from the soup into a
 * global pool of QOS_SOUP_SNAPSHOT_POOL_SIZE snapshot slots.
 * On success, *out_snap_id is a handle for the snapshot (1-based, unique
 * per boot).  Use qos_soup_rollback to restore it.
 *
 * Returns QOS_ERR_LIMIT if the snapshot pool is exhausted.
 * Requires QOS_RIGHT_READ.
 */
qos_status_t qos_soup_snapshot(qos_cap_t soup_cap, uint32_t *out_snap_id);

/*
 * qos_soup_rollback — restore soup to a previously snapshotted state.
 *
 * Clears all current live entries for the soup and restores the entries
 * saved under snap_id.  The snapshot slot is released after rollback
 * (one-shot semantics).
 *
 * Returns QOS_ERR_NOT_FOUND if snap_id does not exist for this soup.
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_soup_rollback(qos_cap_t soup_cap, uint32_t snap_id);

#endif /* QOS_KERNEL_SOUP_H */
