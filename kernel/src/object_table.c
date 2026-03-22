#include <stddef.h>

#include <qos/kernel/object_table.h>

/* ---- Capability table (forward declarations for auto-cascade) ----------- */

static qos_kernel_cap_entry_t g_caps[QOS_KERNEL_MAX_CAPS];
static qos_cap_t              g_next_cap = 1;

/* ---- Object table ------------------------------------------------------ */

static qos_kernel_object_t g_objects[QOS_KERNEL_MAX_OBJECTS];
static qos_object_id_t     g_next_object_id = 1;

/*
 * Free list: a LIFO stack of recycled object slot IDs.
 * Avoids exhausting the 4096-slot table under sustained create/destroy cycles.
 */
static qos_object_id_t g_object_free[QOS_KERNEL_MAX_OBJECTS];
static uint32_t        g_object_free_count = 0;

void
qos_object_table_init(void)
{
    g_next_object_id  = 1;
    g_object_free_count = 0;
}

qos_status_t
qos_object_alloc(qos_object_type_t type, qos_object_id_t parent_id,
                 qos_object_id_t *out_id)
{
    qos_object_id_t id;

    if (out_id == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Prefer recycled slots before advancing the high-water mark. */
    if (g_object_free_count > 0) {
        id = g_object_free[--g_object_free_count];
    } else {
        if (g_next_object_id >= QOS_KERNEL_MAX_OBJECTS) {
            return QOS_ERR_LIMIT;
        }
        id = g_next_object_id++;
    }

    g_objects[id].info.type      = type;
    g_objects[id].info.object_id = id;
    g_objects[id].info.state     = 0;
    g_objects[id].info.parent_id = parent_id;
    g_objects[id].payload        = NULL;
    *out_id = id;
    return QOS_OK;
}

qos_status_t
qos_object_lookup(qos_object_id_t id, qos_kernel_object_t **out_object)
{
    if (out_object == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    if (id == 0 || id >= g_next_object_id) {
        return QOS_ERR_NOT_FOUND;
    }
    if (g_objects[id].info.type == QOS_OBJECT_NONE) {
        return QOS_ERR_NOT_FOUND;   /* slot was deallocated */
    }
    *out_object = &g_objects[id];
    return QOS_OK;
}

qos_status_t
qos_object_dealloc(qos_object_id_t id)
{
    if (id == 0 || id >= g_next_object_id) {
        return QOS_ERR_NOT_FOUND;
    }
    if (g_objects[id].info.type == QOS_OBJECT_NONE) {
        return QOS_ERR_BAD_STATE;   /* already freed */
    }
    if (g_object_free_count >= QOS_KERNEL_MAX_OBJECTS) {
        return QOS_ERR_LIMIT;       /* free list full (cannot happen in practice) */
    }

    /*
     * Auto-cascade: revoke all capabilities that target this object_id.
     * Callers no longer need to manually revoke caps before deallocation.
     */
    {
        qos_cap_t i;
        for (i = 1; i < g_next_cap; i++) {
            if (g_caps[i].info.target_id == id) {
                g_caps[i].revocation_state = 1;
            }
        }
    }

    g_objects[id].info.type    = QOS_OBJECT_NONE;
    g_objects[id].info.state   = 0;
    g_objects[id].payload      = NULL;
    g_object_free[g_object_free_count++] = id;
    return QOS_OK;
}

/* ---- Capability table -------------------------------------------------- */

void
qos_cap_table_init(void)
{
    g_next_cap = 1;
}

qos_status_t
qos_cap_alloc(qos_object_type_t target_type, qos_object_id_t target_id,
              qos_rights_t rights, qos_cap_t *out_cap)
{
    qos_cap_t cap;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    if (g_next_cap >= QOS_KERNEL_MAX_CAPS) {
        return QOS_ERR_LIMIT;
    }

    cap = g_next_cap++;
    g_caps[cap].info.cap         = cap;
    g_caps[cap].info.target_type = target_type;
    g_caps[cap].info.target_id   = target_id;
    g_caps[cap].info.rights      = rights;
    g_caps[cap].info.flags       = 0;
    g_caps[cap].revocation_state = 0;
    *out_cap = cap;
    return QOS_OK;
}

qos_status_t
qos_cap_lookup(qos_cap_t cap, qos_kernel_cap_entry_t **out_entry)
{
    if (out_entry == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    if (cap == 0 || cap >= g_next_cap) {
        return QOS_ERR_INVALID_CAP;
    }
    *out_entry = &g_caps[cap];
    return QOS_OK;
}

qos_status_t
qos_cap_attenuate(qos_cap_t src_cap, qos_rights_t new_rights, qos_cap_t *out_cap)
{
    qos_kernel_cap_entry_t *src;
    qos_status_t            s;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    if (new_rights == 0) {
        return QOS_ERR_BAD_STATE;   /* empty rights set is not useful */
    }

    s = qos_cap_lookup(src_cap, &src);
    if (s != QOS_OK) {
        return s;
    }
    if (src->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }

    /* new_rights must be a non-strict or strict subset of src's rights. */
    if ((new_rights & src->info.rights) != new_rights) {
        return QOS_ERR_NO_RIGHTS;
    }

    return qos_cap_alloc(src->info.target_type, src->info.target_id,
                         new_rights, out_cap);
}

qos_status_t
qos_cap_revoke(qos_cap_t own_cap, qos_cap_t target_cap)
{
    qos_kernel_cap_entry_t *own;
    qos_kernel_cap_entry_t *target;
    qos_status_t            s;

    s = qos_cap_lookup(own_cap, &own);
    if (s != QOS_OK) {
        return s;
    }
    if (own->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    if (!(own->info.rights & QOS_RIGHT_OWN)) {
        return QOS_ERR_NO_RIGHTS;
    }

    s = qos_cap_lookup(target_cap, &target);
    if (s != QOS_OK) {
        return s;
    }
    if (target->revocation_state != 0) {
        return QOS_ERR_BAD_STATE;   /* already revoked */
    }

    /* own_cap and target_cap must refer to the same object. */
    if (own->info.target_id != target->info.target_id ||
        own->info.target_type != target->info.target_type) {
        return QOS_ERR_NO_RIGHTS;
    }

    target->revocation_state = 1;
    return QOS_OK;
}
