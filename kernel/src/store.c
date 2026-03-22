/*
 * store.c — Store object lifecycle.
 *
 * Phase 3: memory-backed only.  The interface is designed so that a
 * persistent (journalled, block-backed) implementation can be substituted
 * in Phase 4 without changing callers.
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/store.h>

/* ---- Module state ------------------------------------------------------ */

static qos_store_state_t g_store_pool[QOS_STORE_MAX_STORES];
static uint8_t           g_store_in_use[QOS_STORE_MAX_STORES];
static const size_t      g_store_pool_sz =
    sizeof(g_store_pool) / sizeof(g_store_pool[0]);

/* ---- Internal helpers -------------------------------------------------- */

static qos_store_state_t *
store_pool_alloc(void)
{
    size_t i;
    for (i = 0; i < g_store_pool_sz; i++) {
        if (!g_store_in_use[i]) {
            g_store_in_use[i] = 1;
            return &g_store_pool[i];
        }
    }
    return NULL;
}

static void
store_pool_free(qos_store_state_t *st)
{
    size_t i = (size_t)(st - g_store_pool);
    if (i < g_store_pool_sz) {
        g_store_in_use[i] = 0;
    }
}

/* ---- Public API -------------------------------------------------------- */

void
qos_store_table_init(void)
{
    qos_memset(g_store_pool,  0, sizeof(g_store_pool));
    qos_memset(g_store_in_use, 0, sizeof(g_store_in_use));
}

qos_status_t
qos_store_lookup_cap(qos_cap_t store_cap, qos_store_state_t **out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_status_t            s;
    size_t                  i;

    s = qos_cap_lookup(store_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_STORE) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    for (i = 0; i < g_store_pool_sz; i++) {
        if (g_store_in_use[i] &&
            g_store_pool[i].object_id == cap_entry->info.target_id) {
            *out_state = &g_store_pool[i];
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

qos_status_t
qos_store_create(const char *name, qos_cap_t *out_cap)
{
    qos_store_state_t *st;
    qos_object_id_t    object_id;
    qos_cap_t          cap;
    qos_status_t       s;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    st = store_pool_alloc();
    if (st == NULL) {
        return QOS_ERR_LIMIT;
    }

    s = qos_object_alloc(QOS_OBJECT_STORE, 0, &object_id);
    if (s != QOS_OK) {
        store_pool_free(st);
        return s;
    }

    s = qos_cap_alloc(QOS_OBJECT_STORE, object_id,
        QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_CONFIGURE |
        QOS_RIGHT_INSPECT | QOS_RIGHT_OWN | QOS_RIGHT_DESTROY,
        &cap);
    if (s != QOS_OK) {
        store_pool_free(st);
        return s;
    }

    qos_memset(st, 0, sizeof(*st));
    st->object_id  = object_id;
    st->state      = QOS_STORE_STATE_ALIVE;
    st->soup_count = 0;
    qos_kstrncpy(st->name, name, QOS_STORE_NAME_MAX + 1);

    *out_cap = cap;
    return QOS_OK;
}

qos_status_t
qos_store_destroy(qos_cap_t store_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_store_state_t      *st;
    qos_status_t            s;

    s = qos_cap_lookup(store_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_STORE) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_DESTROY)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }

    s = qos_store_lookup_cap(store_cap, &st);
    if (s != QOS_OK) {
        return s;
    }
    if (st->state == QOS_STORE_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }
    if (st->soup_count > 0) {
        /* Cannot destroy a store while it still catalogues soups. */
        return QOS_ERR_BAD_STATE;
    }

    st->state = QOS_STORE_STATE_DESTROYED;
    store_pool_free(st);
    return QOS_OK;
}

qos_status_t
qos_store_get_info(qos_cap_t store_cap, qos_store_state_t *out)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_store_state_t      *st;
    qos_status_t            s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = qos_cap_lookup(store_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_STORE) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    s = qos_store_lookup_cap(store_cap, &st);
    if (s != QOS_OK) {
        return s;
    }

    *out = *st;
    return QOS_OK;
}

qos_status_t
qos_store_register_soup(qos_cap_t store_cap, qos_object_id_t soup_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_store_state_t      *st;
    qos_status_t            s;

    s = qos_cap_lookup(store_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_STORE) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }

    s = qos_store_lookup_cap(store_cap, &st);
    if (s != QOS_OK) {
        return s;
    }
    if (st->state != QOS_STORE_STATE_ALIVE) {
        return QOS_ERR_BAD_STATE;
    }
    if (st->soup_count >= QOS_STORE_MAX_SOUPS) {
        return QOS_ERR_LIMIT;
    }

    st->soup_ids[st->soup_count++] = soup_id;
    return QOS_OK;
}

qos_status_t
qos_store_unregister_soup_by_id(qos_object_id_t store_id,
                                  qos_object_id_t soup_id)
{
    size_t   i;
    uint32_t j;

    for (i = 0; i < g_store_pool_sz; i++) {
        if (!g_store_in_use[i] ||
            g_store_pool[i].object_id != store_id) {
            continue;
        }
        for (j = 0; j < g_store_pool[i].soup_count; j++) {
            if (g_store_pool[i].soup_ids[j] == soup_id) {
                /* Compact: move last entry to this slot. */
                g_store_pool[i].soup_ids[j] =
                    g_store_pool[i].soup_ids[--g_store_pool[i].soup_count];
                return QOS_OK;
            }
        }
        return QOS_ERR_NOT_FOUND;
    }
    return QOS_ERR_NOT_FOUND;
}
