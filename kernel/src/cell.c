/*
 * cell.c — Cell lifecycle and state.
 *
 * Cells are the primary isolation boundary in QOS.  Each cell owns a set
 * of processes, has a parent/child relationship, and progresses through a
 * well-defined state machine.
 *
 * Phase 2 implementation: static pool of QOS_CELL_MAX_CELLS cells.
 * The root cell (cell_id == 1) is created by qos_cell_table_init().
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/cell.h>
#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>

/* ---- Module state ------------------------------------------------------ */

static qos_cell_state_t g_cell_pool[QOS_CELL_MAX_CELLS];
static uint8_t          g_cell_in_use[QOS_CELL_MAX_CELLS];
static const size_t     g_cell_pool_sz =
    sizeof(g_cell_pool) / sizeof(g_cell_pool[0]);

static qos_cap_t g_root_cell_cap = 0;

/* ---- Internal helpers -------------------------------------------------- */

/*
 * kstrncpy — copy at most |n| bytes from |src| to |dst|, always NUL-terminate.
 * (Avoids a libc dependency in freestanding build.)
 */
static void
kstrncpy(char *dst, const char *src, size_t n)
{
    size_t i = 0;
    if (src != NULL) {
        while (i < n && src[i] != '\0') {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i < n ? i : n - 1] = '\0';
}

static qos_cell_state_t *
cell_pool_alloc(void)
{
    size_t i;
    for (i = 0; i < g_cell_pool_sz; i++) {
        if (!g_cell_in_use[i]) {
            g_cell_in_use[i] = 1;
            qos_memset(&g_cell_pool[i], 0, sizeof(g_cell_pool[i]));
            return &g_cell_pool[i];
        }
    }
    return NULL;
}

static void
cell_pool_free(qos_cell_state_t *st)
{
    size_t i;
    for (i = 0; i < g_cell_pool_sz; i++) {
        if (&g_cell_pool[i] == st) {
            g_cell_in_use[i] = 0;
            return;
        }
    }
}

/*
 * cell_state_from_cap — resolve a cap to a live cell_state_t.
 */
static qos_status_t
cell_state_from_cap(qos_cap_t cap, qos_rights_t required,
                    qos_cell_state_t **out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_kernel_object_t    *obj;
    qos_status_t            s;

    s = qos_cap_lookup(cap, &cap_entry);
    if (s != QOS_OK) { return s; }

    if (cap_entry->info.target_type != QOS_OBJECT_CELL) {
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

    *out_state = (qos_cell_state_t *)obj->payload;
    if (*out_state == NULL) { return QOS_ERR_BAD_STATE; }
    return QOS_OK;
}

/*
 * cell_valid_transition — returns 1 if |old| → |new| is a valid state
 * transition, 0 otherwise.
 *
 * Valid transitions:
 *   CREATING  → ALIVE
 *   ALIVE     → STOPPING | FROZEN
 *   FROZEN    → ALIVE | STOPPING
 *   STOPPING  → DESTROYED
 */
static int
cell_valid_transition(uint32_t old_state, uint32_t new_state)
{
    switch (old_state) {
    case QOS_CELL_STATE_CREATING:
        return new_state == QOS_CELL_STATE_ALIVE;
    case QOS_CELL_STATE_ALIVE:
        return new_state == QOS_CELL_STATE_STOPPING ||
               new_state == QOS_CELL_STATE_FROZEN;
    case QOS_CELL_STATE_FROZEN:
        return new_state == QOS_CELL_STATE_ALIVE ||
               new_state == QOS_CELL_STATE_STOPPING;
    case QOS_CELL_STATE_STOPPING:
        return new_state == QOS_CELL_STATE_DESTROYED;
    default:
        return 0;
    }
}

/* ---- Public API --------------------------------------------------------- */

void
qos_cell_table_init(void)
{
    qos_object_id_t  root_id;
    qos_cell_state_t *st;
    qos_kernel_object_t *obj;
    qos_status_t      s;

    qos_memset(g_cell_pool,   0, sizeof(g_cell_pool));
    qos_memset(g_cell_in_use, 0, sizeof(g_cell_in_use));
    g_root_cell_cap = 0;

    /* Create root cell. */
    st = cell_pool_alloc();
    if (st == NULL) { return; }

    s = qos_object_alloc(QOS_OBJECT_CELL, 0, &root_id);
    if (s != QOS_OK) { cell_pool_free(st); return; }

    s = qos_object_lookup(root_id, &obj);
    if (s != QOS_OK) { cell_pool_free(st); return; }
    obj->payload = st;

    st->object_id      = root_id;
    st->parent_cell_id = 0;
    st->state          = QOS_CELL_STATE_ALIVE; /* root starts alive */
    st->process_count  = 0;
    kstrncpy(st->name, "root", QOS_CELL_NAME_MAX);

    s = qos_cap_alloc(QOS_OBJECT_CELL, root_id,
        QOS_RIGHT_INSPECT | QOS_RIGHT_READ | QOS_RIGHT_WRITE |
        QOS_RIGHT_CONFIGURE | QOS_RIGHT_DESTROY | QOS_RIGHT_OWN |
        QOS_RIGHT_DELEGATE,
        &g_root_cell_cap);
    if (s != QOS_OK) { cell_pool_free(st); return; }
}

qos_cap_t
qos_cell_root_cap(void)
{
    return g_root_cell_cap;
}

qos_status_t
qos_cell_create(qos_cap_t parent_cap, const char *name, qos_cap_t *out_cap)
{
    qos_cell_state_t    *parent_st;
    qos_cell_state_t    *new_st;
    qos_object_id_t      obj_id;
    qos_kernel_object_t *obj;
    qos_status_t         s;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Parent must be owned. */
    s = cell_state_from_cap(parent_cap, QOS_RIGHT_OWN, &parent_st);
    if (s != QOS_OK) { return s; }

    if (parent_st->state != QOS_CELL_STATE_ALIVE) {
        return QOS_ERR_BAD_STATE;
    }

    new_st = cell_pool_alloc();
    if (new_st == NULL) { return QOS_ERR_LIMIT; }

    s = qos_object_alloc(QOS_OBJECT_CELL, parent_st->object_id, &obj_id);
    if (s != QOS_OK) { cell_pool_free(new_st); return s; }

    s = qos_object_lookup(obj_id, &obj);
    if (s != QOS_OK) { cell_pool_free(new_st); return s; }
    obj->payload = new_st;

    new_st->object_id      = obj_id;
    new_st->parent_cell_id = parent_st->object_id;
    new_st->state          = QOS_CELL_STATE_CREATING;
    new_st->process_count  = 0;
    kstrncpy(new_st->name, name != NULL ? name : "", QOS_CELL_NAME_MAX);

    s = qos_cap_alloc(QOS_OBJECT_CELL, obj_id,
        QOS_RIGHT_INSPECT | QOS_RIGHT_READ | QOS_RIGHT_WRITE |
        QOS_RIGHT_CONFIGURE | QOS_RIGHT_DESTROY | QOS_RIGHT_OWN |
        QOS_RIGHT_DELEGATE,
        out_cap);
    if (s != QOS_OK) {
        cell_pool_free(new_st);
        return s;
    }

    return QOS_OK;
}

qos_status_t
qos_cell_destroy(qos_cap_t cell_cap)
{
    qos_cell_state_t *st;
    qos_status_t      s;

    s = cell_state_from_cap(cell_cap, QOS_RIGHT_DESTROY, &st);
    if (s != QOS_OK) { return s; }

    if (st->state == QOS_CELL_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }

    st->state         = QOS_CELL_STATE_DESTROYED;
    st->process_count = 0;
    cell_pool_free(st);
    return QOS_OK;
}

qos_status_t
qos_cell_attach_process(qos_cap_t cell_cap, qos_object_id_t process_id)
{
    qos_cell_state_t *st;
    qos_status_t      s;

    s = cell_state_from_cap(cell_cap, QOS_RIGHT_WRITE, &st);
    if (s != QOS_OK) { return s; }

    if (st->state != QOS_CELL_STATE_ALIVE &&
        st->state != QOS_CELL_STATE_CREATING) {
        return QOS_ERR_BAD_STATE;
    }
    if (st->process_count >= QOS_CELL_MAX_PROCESSES) {
        return QOS_ERR_LIMIT;
    }

    st->process_ids[st->process_count++] = process_id;
    return QOS_OK;
}

qos_status_t
qos_cell_detach_process(qos_cap_t cell_cap, qos_object_id_t process_id)
{
    qos_cell_state_t *st;
    qos_status_t      s;
    uint32_t          i;

    s = cell_state_from_cap(cell_cap, QOS_RIGHT_WRITE, &st);
    if (s != QOS_OK) { return s; }

    for (i = 0; i < st->process_count; i++) {
        if (st->process_ids[i] == process_id) {
            uint32_t j;
            for (j = i; j + 1 < st->process_count; j++) {
                st->process_ids[j] = st->process_ids[j + 1];
            }
            st->process_count--;
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

void
qos_cell_detach_process_by_id(qos_object_id_t cell_id,
                               qos_object_id_t process_id)
{
    size_t i;
    for (i = 0; i < g_cell_pool_sz; i++) {
        if (g_cell_in_use[i] && g_cell_pool[i].object_id == cell_id) {
            qos_cell_state_t *st = &g_cell_pool[i];
            uint32_t          j;
            for (j = 0; j < st->process_count; j++) {
                if (st->process_ids[j] == process_id) {
                    uint32_t k;
                    for (k = j; k + 1 < st->process_count; k++) {
                        st->process_ids[k] = st->process_ids[k + 1];
                    }
                    st->process_count--;
                    return;
                }
            }
            return; /* cell found but process not in list */
        }
    }
}

qos_status_t
qos_cell_get_info(qos_cap_t cell_cap, qos_cell_state_t *out)
{
    qos_cell_state_t *st;
    qos_status_t      s;

    if (out == NULL) { return QOS_ERR_BAD_STATE; }

    s = cell_state_from_cap(cell_cap, QOS_RIGHT_INSPECT, &st);
    if (s != QOS_OK) { return s; }

    *out = *st;
    return QOS_OK;
}

qos_status_t
qos_cell_set_state(qos_cap_t cell_cap, uint32_t new_state)
{
    qos_cell_state_t *st;
    qos_status_t      s;

    s = cell_state_from_cap(cell_cap, QOS_RIGHT_CONFIGURE, &st);
    if (s != QOS_OK) { return s; }

    if (!cell_valid_transition(st->state, new_state)) {
        return QOS_ERR_BAD_STATE;
    }

    st->state = new_state;
    return QOS_OK;
}
