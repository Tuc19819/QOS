/*
 * soup.c — Soup typed collection.
 *
 * Phase 3: memory-backed.  Entry IDs are assigned by a per-boot monotonic
 * counter (stable within a session; persistent IDs are Phase 4 with on-disk
 * journalling).
 *
 * Each soup entry is stored in a flat global pool shared across all soups.
 * The internal entry representation extends the public qos_soup_entry_t with
 * bookkeeping fields (soup_id, in_use) that callers do not see.
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/soup.h>
#include <qos/kernel/store.h>
#include <qos/kernel/time.h>

/* ---- Internal entry representation ------------------------------------- */

/*
 * entry_internal_t: extends qos_soup_entry_t (which must be first — the
 * cast in qos_soup_get relies on this layout).
 */
typedef struct {
    qos_soup_entry_t pub;       /* public fields — MUST be first */
    qos_object_id_t  soup_id;  /* which soup owns this entry    */
    uint8_t          in_use;
} entry_internal_t;

/* ---- Module state ------------------------------------------------------ */

static qos_soup_state_t g_soup_pool[QOS_SOUP_MAX_SOUPS];
static uint8_t          g_soup_in_use[QOS_SOUP_MAX_SOUPS];
static const size_t     g_soup_pool_sz =
    sizeof(g_soup_pool) / sizeof(g_soup_pool[0]);

#define QOS_SOUP_ENTRY_POOL_SIZE \
    ((size_t)QOS_SOUP_MAX_SOUPS * (size_t)QOS_SOUP_MAX_ENTRIES)

static entry_internal_t g_entry_pool[QOS_SOUP_ENTRY_POOL_SIZE];
static qos_object_id_t  g_next_entry_id;   /* monotonic; never wraps in Phase 3 */

/* ---- Snapshot pool ------------------------------------------------------ */

#define QOS_SOUP_SNAPSHOT_POOL_SIZE    8u
#define QOS_SOUP_SNAPSHOT_MAX_ENTRIES  32u

typedef struct {
    qos_object_id_t  soup_id;
    uint32_t         snap_id;  /* 1-based */
    uint32_t         count;
    uint8_t          in_use;
    entry_internal_t entries[QOS_SOUP_SNAPSHOT_MAX_ENTRIES];
} soup_snapshot_t;

static soup_snapshot_t g_snap_pool[QOS_SOUP_SNAPSHOT_POOL_SIZE];
static uint32_t        g_next_snap_id = 1;

/* ---- Internal helpers -------------------------------------------------- */

static qos_soup_state_t *
soup_pool_alloc(void)
{
    size_t i;
    for (i = 0; i < g_soup_pool_sz; i++) {
        if (!g_soup_in_use[i]) {
            g_soup_in_use[i] = 1;
            return &g_soup_pool[i];
        }
    }
    return NULL;
}

static void
soup_pool_free(qos_soup_state_t *s)
{
    size_t i = (size_t)(s - g_soup_pool);
    if (i < g_soup_pool_sz) {
        g_soup_in_use[i] = 0;
    }
}

static qos_status_t
soup_lookup_cap(qos_cap_t soup_cap,
                qos_kernel_cap_entry_t **out_cap_entry,
                qos_soup_state_t       **out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_status_t            s;
    size_t                  i;

    s = qos_cap_lookup(soup_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_SOUP) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    for (i = 0; i < g_soup_pool_sz; i++) {
        if (g_soup_in_use[i] &&
            g_soup_pool[i].object_id == cap_entry->info.target_id) {
            *out_cap_entry = cap_entry;
            *out_state     = &g_soup_pool[i];
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

static entry_internal_t *
entry_pool_alloc(void)
{
    size_t i;
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE; i++) {
        if (!g_entry_pool[i].in_use) {
            g_entry_pool[i].in_use = 1;
            return &g_entry_pool[i];
        }
    }
    return NULL;
}

static entry_internal_t *
entry_find(qos_object_id_t soup_id, qos_object_id_t entry_id)
{
    size_t i;
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE; i++) {
        if (g_entry_pool[i].in_use &&
            g_entry_pool[i].soup_id == soup_id &&
            g_entry_pool[i].pub.entry_id == entry_id) {
            return &g_entry_pool[i];
        }
    }
    return NULL;
}

static uint32_t
soup_live_count(qos_object_id_t soup_id)
{
    size_t   i;
    uint32_t n = 0;
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE; i++) {
        if (g_entry_pool[i].in_use && g_entry_pool[i].soup_id == soup_id) {
            n++;
        }
    }
    return n;
}

/* ---- Public API -------------------------------------------------------- */

void
qos_soup_table_init(void)
{
    qos_memset(g_soup_pool,   0, sizeof(g_soup_pool));
    qos_memset(g_soup_in_use, 0, sizeof(g_soup_in_use));
    qos_memset(g_entry_pool,  0, sizeof(g_entry_pool));
    qos_memset(g_snap_pool,   0, sizeof(g_snap_pool));
    g_next_entry_id = 1;
    g_next_snap_id  = 1;
}

qos_status_t
qos_soup_create(qos_cap_t store_cap, const char *name,
                qos_schema_id_t schema_id, qos_cap_t *out_cap)
{
    qos_soup_state_t  *soup;
    qos_store_state_t *store_state;
    qos_object_id_t    object_id;
    qos_object_id_t    store_object_id;
    qos_cap_t          cap;
    qos_status_t       s;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Validate and retrieve the store. */
    s = qos_store_lookup_cap(store_cap, &store_state);
    if (s != QOS_OK) {
        return s;
    }
    if (store_state->state != QOS_STORE_STATE_ALIVE) {
        return QOS_ERR_BAD_STATE;
    }
    store_object_id = store_state->object_id;

    soup = soup_pool_alloc();
    if (soup == NULL) {
        return QOS_ERR_LIMIT;
    }

    s = qos_object_alloc(QOS_OBJECT_SOUP, 0, &object_id);
    if (s != QOS_OK) {
        soup_pool_free(soup);
        return s;
    }

    s = qos_cap_alloc(QOS_OBJECT_SOUP, object_id,
        QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_CONFIGURE |
        QOS_RIGHT_INSPECT | QOS_RIGHT_OWN | QOS_RIGHT_DESTROY,
        &cap);
    if (s != QOS_OK) {
        soup_pool_free(soup);
        return s;
    }

    /* Register with the store — checks QOS_RIGHT_CONFIGURE on store_cap. */
    s = qos_store_register_soup(store_cap, object_id);
    if (s != QOS_OK) {
        soup_pool_free(soup);
        return s;
    }

    qos_memset(soup, 0, sizeof(*soup));
    soup->object_id   = object_id;
    soup->store_id    = store_object_id;
    soup->schema_id   = schema_id;
    soup->state       = QOS_SOUP_STATE_ALIVE;
    soup->entry_count = 0;
    qos_kstrncpy(soup->name, name, QOS_SOUP_NAME_MAX + 1);

    *out_cap = cap;
    return QOS_OK;
}

qos_status_t
qos_soup_destroy(qos_cap_t soup_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    qos_status_t            s;

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_DESTROY)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (soup->state == QOS_SOUP_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }
    if (soup_live_count(soup->object_id) > 0) {
        return QOS_ERR_BAD_STATE;
    }

    /* Remove from parent store's catalog. */
    qos_store_unregister_soup_by_id(soup->store_id, soup->object_id);

    soup->state = QOS_SOUP_STATE_DESTROYED;
    soup_pool_free(soup);
    return QOS_OK;
}

qos_status_t
qos_soup_insert(qos_cap_t soup_cap, qos_schema_id_t schema_id,
                const void *payload, uint32_t payload_size,
                qos_object_id_t *out_entry_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    entry_internal_t       *entry;
    uint32_t                copy_size;
    qos_status_t            s;

    if (out_entry_id == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (soup->state != QOS_SOUP_STATE_ALIVE) {
        return QOS_ERR_BAD_STATE;
    }
    if (schema_id != soup->schema_id) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (soup_live_count(soup->object_id) >= QOS_SOUP_MAX_ENTRIES) {
        return QOS_ERR_LIMIT;
    }

    entry = entry_pool_alloc();
    if (entry == NULL) {
        return QOS_ERR_LIMIT;
    }

    qos_memset(entry, 0, sizeof(*entry));
    entry->in_use          = 1;
    entry->soup_id         = soup->object_id;
    entry->pub.entry_id    = g_next_entry_id++;
    entry->pub.schema_id   = schema_id;
    entry->pub.version     = 1;
    entry->pub.created_ns  = qos_time_monotonic_ns();
    entry->pub.updated_ns  = entry->pub.created_ns;

    copy_size = payload_size;
    if (copy_size > QOS_SOUP_PAYLOAD_MAX) {
        copy_size = QOS_SOUP_PAYLOAD_MAX;
    }
    if (payload != NULL && copy_size > 0) {
        qos_memcpy(entry->pub.payload, payload, copy_size);
    }
    entry->pub.payload_size = copy_size;
    entry->pub.tag_count    = 0;

    soup->entry_count++;
    *out_entry_id = entry->pub.entry_id;
    return QOS_OK;
}

qos_status_t
qos_soup_get(qos_cap_t soup_cap, qos_object_id_t entry_id,
             qos_soup_entry_t *out_entry)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    entry_internal_t       *entry;
    qos_status_t            s;

    if (out_entry == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    entry = entry_find(soup->object_id, entry_id);
    if (entry == NULL) {
        return QOS_ERR_NOT_FOUND;
    }

    *out_entry = entry->pub;
    return QOS_OK;
}

qos_status_t
qos_soup_update(qos_cap_t soup_cap, qos_object_id_t entry_id,
                const void *payload, uint32_t payload_size)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    entry_internal_t       *entry;
    uint32_t                copy_size;
    qos_status_t            s;

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }

    entry = entry_find(soup->object_id, entry_id);
    if (entry == NULL) {
        return QOS_ERR_NOT_FOUND;
    }

    copy_size = payload_size;
    if (copy_size > QOS_SOUP_PAYLOAD_MAX) {
        copy_size = QOS_SOUP_PAYLOAD_MAX;
    }
    qos_memset(entry->pub.payload, 0, QOS_SOUP_PAYLOAD_MAX);
    if (payload != NULL && copy_size > 0) {
        qos_memcpy(entry->pub.payload, payload, copy_size);
    }
    entry->pub.payload_size = copy_size;
    entry->pub.version++;
    entry->pub.updated_ns = qos_time_monotonic_ns();

    return QOS_OK;
}

qos_status_t
qos_soup_delete(qos_cap_t soup_cap, qos_object_id_t entry_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    entry_internal_t       *entry;
    qos_status_t            s;

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }

    entry = entry_find(soup->object_id, entry_id);
    if (entry == NULL) {
        return QOS_ERR_NOT_FOUND;
    }

    entry->in_use = 0;
    if (soup->entry_count > 0) {
        soup->entry_count--;
    }
    return QOS_OK;
}

qos_status_t
qos_soup_count(qos_cap_t soup_cap, uint32_t *out_count)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    qos_status_t            s;

    if (out_count == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out_count = soup_live_count(soup->object_id);
    return QOS_OK;
}

qos_status_t
qos_soup_get_info(qos_cap_t soup_cap, qos_soup_state_t *out)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    qos_status_t            s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out = *soup;
    out->entry_count = soup_live_count(soup->object_id);
    return QOS_OK;
}

qos_status_t
qos_soup_add_tag(qos_cap_t soup_cap, qos_object_id_t entry_id,
                 const char *tag)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    entry_internal_t       *entry;
    qos_status_t            s;

    if (tag == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }

    entry = entry_find(soup->object_id, entry_id);
    if (entry == NULL) {
        return QOS_ERR_NOT_FOUND;
    }
    if (entry->pub.tag_count >= QOS_SOUP_TAG_MAX_COUNT) {
        return QOS_ERR_LIMIT;
    }

    qos_kstrncpy(entry->pub.tags[entry->pub.tag_count],
                 tag, QOS_SOUP_TAG_MAX_LEN + 1);
    entry->pub.tag_count++;
    return QOS_OK;
}

qos_status_t
qos_soup_find_by_tag(qos_cap_t soup_cap, const char *tag,
                     qos_object_id_t *out_ids, uint32_t max_ids,
                     uint32_t *out_count)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    qos_status_t            s;
    size_t                  i;
    uint32_t                j;
    uint32_t                found = 0;

    if (tag == NULL || out_ids == NULL || out_count == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE && found < max_ids; i++) {
        if (!g_entry_pool[i].in_use ||
            g_entry_pool[i].soup_id != soup->object_id) {
            continue;
        }
        for (j = 0; j < g_entry_pool[i].pub.tag_count; j++) {
            if (qos_kstrncmp(g_entry_pool[i].pub.tags[j],
                             tag, QOS_SOUP_TAG_MAX_LEN) == 0) {
                out_ids[found++] = g_entry_pool[i].pub.entry_id;
                break;
            }
        }
    }

    *out_count = found;
    return QOS_OK;
}

qos_status_t
qos_soup_snapshot(qos_cap_t soup_cap, uint32_t *out_snap_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    soup_snapshot_t        *snap;
    qos_status_t            s;
    size_t                  i;
    uint32_t                n = 0;

    if (out_snap_id == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    /* Find a free snapshot slot. */
    snap = NULL;
    for (i = 0; i < QOS_SOUP_SNAPSHOT_POOL_SIZE; i++) {
        if (!g_snap_pool[i].in_use) {
            snap = &g_snap_pool[i];
            break;
        }
    }
    if (snap == NULL) {
        return QOS_ERR_LIMIT;
    }

    /* Copy current live entries for this soup (up to SNAPSHOT_MAX_ENTRIES). */
    qos_memset(snap, 0, sizeof(*snap));
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE && n < QOS_SOUP_SNAPSHOT_MAX_ENTRIES; i++) {
        if (g_entry_pool[i].in_use &&
            g_entry_pool[i].soup_id == soup->object_id) {
            snap->entries[n++] = g_entry_pool[i];
        }
    }

    snap->soup_id = soup->object_id;
    snap->snap_id = g_next_snap_id++;
    snap->count   = n;
    snap->in_use  = 1;

    *out_snap_id = snap->snap_id;
    return QOS_OK;
}

qos_status_t
qos_soup_rollback(qos_cap_t soup_cap, uint32_t snap_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    soup_snapshot_t        *snap;
    qos_status_t            s;
    size_t                  i;
    uint32_t                n;

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }

    /* Find the matching snapshot. */
    snap = NULL;
    for (i = 0; i < QOS_SOUP_SNAPSHOT_POOL_SIZE; i++) {
        if (g_snap_pool[i].in_use &&
            g_snap_pool[i].soup_id == soup->object_id &&
            g_snap_pool[i].snap_id == snap_id) {
            snap = &g_snap_pool[i];
            break;
        }
    }
    if (snap == NULL) {
        return QOS_ERR_NOT_FOUND;
    }

    /* Clear all current live entries for this soup. */
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE; i++) {
        if (g_entry_pool[i].in_use &&
            g_entry_pool[i].soup_id == soup->object_id) {
            g_entry_pool[i].in_use = 0;
        }
    }

    /* Restore snapshot entries into the global pool. */
    n = 0;
    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE && n < snap->count; i++) {
        if (!g_entry_pool[i].in_use) {
            g_entry_pool[i] = snap->entries[n++];
            g_entry_pool[i].in_use = 1;
        }
    }

    /* Update soup entry_count to reflect restored state. */
    soup->entry_count = soup_live_count(soup->object_id);

    /* Release the snapshot slot (rollback consumes it). */
    snap->in_use = 0;

    return QOS_OK;
}

qos_status_t
qos_soup_query(qos_cap_t soup_cap, qos_schema_id_t schema_id,
               qos_object_id_t *out_ids, uint32_t max_ids,
               uint32_t *out_count)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_soup_state_t       *soup;
    qos_status_t            s;
    size_t                  i;
    uint32_t                found = 0;

    if (out_ids == NULL || out_count == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = soup_lookup_cap(soup_cap, &cap_entry, &soup);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    for (i = 0; i < QOS_SOUP_ENTRY_POOL_SIZE && found < max_ids; i++) {
        if (!g_entry_pool[i].in_use ||
            g_entry_pool[i].soup_id != soup->object_id) {
            continue;
        }
        /* schema_id == 0 means no filter: return all entries. */
        if (schema_id != 0 && g_entry_pool[i].pub.schema_id != schema_id) {
            continue;
        }
        out_ids[found++] = g_entry_pool[i].pub.entry_id;
    }

    *out_count = found;
    return QOS_OK;
}
