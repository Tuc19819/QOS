/*
 * process.c — Process object.
 *
 * Phase 5: static pool; embedded qos_vspace_t per process.
 * Architecture-specific PML4 creation is excluded from host-test builds
 * via #ifndef QOS_HOST_TEST (same guard used by area.c).
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/process.h>
#include <qos/kernel/cell.h>
#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/vmem.h>

#ifndef QOS_HOST_TEST
#include <qos/kernel/x86_64/vmem.h>
#endif

/* ---- Module state ------------------------------------------------------ */

typedef struct {
    qos_process_state_t  pub;      /* MUST be first; used by get_info copy */
    qos_vspace_t         vspace;
    qos_object_id_t      thread_ids[QOS_PROCESS_MAX_THREADS];
    uint8_t              in_use;
} proc_entry_t;

static proc_entry_t g_proc_pool[QOS_PROCESS_MAX_PROCESSES];
static const size_t g_proc_pool_sz = QOS_PROCESS_MAX_PROCESSES;

/* ---- Internal helpers -------------------------------------------------- */

static proc_entry_t *
proc_pool_alloc(size_t *out_idx)
{
    size_t i;
    for (i = 0; i < g_proc_pool_sz; i++) {
        if (!g_proc_pool[i].in_use) {
            g_proc_pool[i].in_use = 1;
            *out_idx = i;
            return &g_proc_pool[i];
        }
    }
    return NULL;
}

static void
proc_pool_free(size_t idx)
{
    if (idx < g_proc_pool_sz) {
        g_proc_pool[idx].in_use = 0;
    }
}

static qos_status_t
proc_lookup_cap(qos_cap_t               proc_cap,
                qos_kernel_cap_entry_t **out_cap_entry,
                proc_entry_t           **out_proc,
                size_t                  *out_idx)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_status_t            s;
    size_t                  i;

    s = qos_cap_lookup(proc_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_PROCESS) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    for (i = 0; i < g_proc_pool_sz; i++) {
        if (g_proc_pool[i].in_use &&
            g_proc_pool[i].pub.object_id == cap_entry->info.target_id) {
            *out_cap_entry = cap_entry;
            *out_proc      = &g_proc_pool[i];
            if (out_idx != NULL) {
                *out_idx = i;
            }
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

/*
 * proc_valid_transition — returns 1 if old → new is a valid state change.
 *
 * Valid transitions:
 *   CREATING  → ALIVE | DESTROYED
 *   ALIVE     → STOPPING
 *   STOPPING  → DESTROYED
 */
static int
proc_valid_transition(uint32_t old_state, uint32_t new_state)
{
    switch (old_state) {
    case QOS_PROCESS_STATE_CREATING:
        return new_state == QOS_PROCESS_STATE_ALIVE ||
               new_state == QOS_PROCESS_STATE_DESTROYED;
    case QOS_PROCESS_STATE_ALIVE:
        return new_state == QOS_PROCESS_STATE_STOPPING;
    case QOS_PROCESS_STATE_STOPPING:
        return new_state == QOS_PROCESS_STATE_DESTROYED;
    default:
        return 0;
    }
}

/* ---- Public API -------------------------------------------------------- */

void
qos_process_table_init(void)
{
    qos_memset(g_proc_pool, 0, sizeof(g_proc_pool));
}

qos_status_t
qos_process_create(qos_cap_t cell_cap, const char *name, qos_cap_t *out_cap)
{
    qos_kernel_cap_entry_t *cell_cap_entry;
    qos_object_id_t         cell_id;
    proc_entry_t           *proc;
    qos_object_id_t         obj_id;
    qos_status_t            s;
    size_t                  idx;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Validate cell capability — requires OWN right. */
    s = qos_cap_lookup(cell_cap, &cell_cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cell_cap_entry->info.target_type != QOS_OBJECT_CELL) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cell_cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    if (!(cell_cap_entry->info.rights & QOS_RIGHT_OWN)) {
        return QOS_ERR_NO_RIGHTS;
    }
    cell_id = cell_cap_entry->info.target_id;

    /* Allocate pool slot. */
    proc = proc_pool_alloc(&idx);
    if (proc == NULL) {
        return QOS_ERR_LIMIT;
    }

    /* Allocate kernel object (parent = cell). */
    s = qos_object_alloc(QOS_OBJECT_PROCESS, cell_id, &obj_id);
    if (s != QOS_OK) {
        proc_pool_free(idx);
        return s;
    }

    /* Initialise virtual address space for user range. */
    s = qos_vspace_init(&proc->vspace,
                        QOS_PROCESS_VSPACE_BASE_PAGE,
                        QOS_PROCESS_VSPACE_PAGE_COUNT);
    if (s != QOS_OK) {
        qos_object_dealloc(obj_id);
        proc_pool_free(idx);
        return s;
    }

    /* Allocate full-rights capability. */
    s = qos_cap_alloc(QOS_OBJECT_PROCESS, obj_id,
                      QOS_RIGHT_INSPECT | QOS_RIGHT_READ | QOS_RIGHT_WRITE |
                      QOS_RIGHT_CONFIGURE | QOS_RIGHT_DESTROY | QOS_RIGHT_OWN |
                      QOS_RIGHT_DELEGATE,
                      out_cap);
    if (s != QOS_OK) {
        qos_object_dealloc(obj_id);
        proc_pool_free(idx);
        return s;
    }

    /* Populate state. */
    qos_memset(&proc->pub, 0, sizeof(proc->pub));
    proc->pub.object_id    = obj_id;
    proc->pub.cell_id      = cell_id;
    proc->pub.state        = QOS_PROCESS_STATE_CREATING;
    proc->pub.thread_count = 0;
    qos_kstrncpy(proc->pub.name, name, QOS_PROCESS_NAME_MAX + 1);

    /* Register with the cell (requires QOS_RIGHT_WRITE on cell_cap — the
     * cell's attach function checks this internally). */
    s = qos_cell_attach_process(cell_cap, obj_id);
    if (s != QOS_OK) {
        proc->pub.state = QOS_PROCESS_STATE_DESTROYED;
        proc_pool_free(idx);
        qos_object_dealloc(obj_id);
        return s;
    }

#ifndef QOS_HOST_TEST
    /* Create architecture-specific page tables. */
    {
        uintptr_t pml4_phys;
        s = qos_x86_64_pml4_create(&pml4_phys);
        if (s != QOS_OK) {
            qos_cell_detach_process_by_id(cell_id, obj_id);
            proc->pub.state = QOS_PROCESS_STATE_DESTROYED;
            proc_pool_free(idx);
            qos_object_dealloc(obj_id);
            return s;
        }
        qos_x86_64_pml4_copy_kernel(pml4_phys);
        proc->vspace.pml4_phys = pml4_phys;
    }
#endif

    return QOS_OK;
}

qos_status_t
qos_process_destroy(qos_cap_t proc_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t           *proc;
    size_t                  idx;
    qos_status_t            s;

    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, &idx);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_DESTROY)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (proc->pub.state == QOS_PROCESS_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }

    /* Detach from cell (no cap needed — uses internal ID lookup). */
    qos_cell_detach_process_by_id(proc->pub.cell_id, proc->pub.object_id);

    /* Release the kernel object slot. */
    qos_object_dealloc(proc->pub.object_id);

    /* Free pool slot. */
    proc->pub.state = QOS_PROCESS_STATE_DESTROYED;
    proc_pool_free(idx);
    return QOS_OK;
}

qos_status_t
qos_process_get_info(qos_cap_t proc_cap, qos_process_state_t *out)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t           *proc;
    qos_status_t            s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, NULL);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out = proc->pub;
    return QOS_OK;
}

qos_status_t
qos_process_set_state(qos_cap_t proc_cap, uint32_t new_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t           *proc;
    qos_status_t            s;

    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, NULL);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (!proc_valid_transition(proc->pub.state, new_state)) {
        return QOS_ERR_BAD_STATE;
    }

    proc->pub.state = new_state;
    return QOS_OK;
}

qos_status_t
qos_process_attach_thread(qos_cap_t proc_cap, qos_object_id_t thread_id)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t           *proc;
    qos_status_t            s;

    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, NULL);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (proc->pub.thread_count >= QOS_PROCESS_MAX_THREADS) {
        return QOS_ERR_LIMIT;
    }

    proc->thread_ids[proc->pub.thread_count++] = thread_id;
    return QOS_OK;
}

void
qos_process_detach_thread_by_id(qos_object_id_t proc_id,
                                 qos_object_id_t thread_id)
{
    size_t i;
    for (i = 0; i < g_proc_pool_sz; i++) {
        if (g_proc_pool[i].in_use &&
            g_proc_pool[i].pub.object_id == proc_id) {
            proc_entry_t *proc = &g_proc_pool[i];
            uint32_t      j;
            for (j = 0; j < proc->pub.thread_count; j++) {
                if (proc->thread_ids[j] == thread_id) {
                    uint32_t k;
                    for (k = j; k + 1 < proc->pub.thread_count; k++) {
                        proc->thread_ids[k] = proc->thread_ids[k + 1];
                    }
                    proc->pub.thread_count--;
                    return;
                }
            }
            return;
        }
    }
}

qos_status_t
qos_process_get_vspace(qos_cap_t proc_cap, qos_vspace_t **out_vspace)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t           *proc;
    qos_status_t            s;

    if (out_vspace == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, NULL);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out_vspace = &proc->vspace;
    return QOS_OK;
}

qos_status_t
qos_process_wait_state_change(qos_cap_t proc_cap, uint32_t observed_state,
    uint32_t *out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    proc_entry_t *proc;
    qos_status_t s;

    if (out_state == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = proc_lookup_cap(proc_cap, &cap_entry, &proc, NULL);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out_state = proc->pub.state;
    if (proc->pub.state == observed_state) {
        return QOS_ERR_TIMEOUT;
    }
    return QOS_OK;
}
