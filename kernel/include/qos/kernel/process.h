/*
 * process.h — Process object.
 *
 * A process is a kernel object that lives inside a cell and owns:
 *   - a virtual address space (qos_vspace_t)
 *   - a set of kernel threads (by object_id)
 *   - a name for diagnostics
 *
 * Processes are the principal for audit events — the actor_id in audit
 * records is the process's object_id.
 *
 * Phase 5 implementation: static pool.  Each process owns an embedded
 * qos_vspace_t.  Architecture-specific PML4 creation is guarded by
 * #ifndef QOS_HOST_TEST, matching the pattern used by area.c.
 *
 * State machine:
 *   CREATING  → ALIVE       (start accepted)
 *   CREATING  → DESTROYED   (abort during setup)
 *   ALIVE     → STOPPING    (shutdown requested)
 *   STOPPING  → DESTROYED   (teardown complete)
 *
 * Rights used:
 *   QOS_RIGHT_INSPECT   — qos_process_get_info
 *   QOS_RIGHT_READ      — qos_process_get_vspace (read-only map queries)
 *   QOS_RIGHT_WRITE     — qos_process_attach_thread, qos_process_get_vspace
 *   QOS_RIGHT_CONFIGURE — qos_process_set_state
 *   QOS_RIGHT_DESTROY   — qos_process_destroy
 */

#ifndef QOS_KERNEL_PROCESS_H
#define QOS_KERNEL_PROCESS_H

#include <stddef.h>
#include <stdint.h>

#include <qos/types.h>
#include <qos/kernel/vmem.h>

/* ---- Limits ------------------------------------------------------------ */

#define QOS_PROCESS_MAX_PROCESSES  32
#define QOS_PROCESS_MAX_THREADS    16
#define QOS_PROCESS_NAME_MAX       63

/* ---- States ------------------------------------------------------------ */

#define QOS_PROCESS_STATE_CREATING   0u
#define QOS_PROCESS_STATE_ALIVE      1u
#define QOS_PROCESS_STATE_STOPPING   2u
#define QOS_PROCESS_STATE_DESTROYED  3u

/* ---- User virtual address space range ---------------------------------- */

/*
 * User space: skip the null page; extend through roughly the lower 128 TiB.
 * Stored as page numbers, not byte addresses.
 */
#define QOS_PROCESS_VSPACE_BASE_PAGE   1UL
#define QOS_PROCESS_VSPACE_PAGE_COUNT  0x7FFFFFFEUL

/* ---- Public state record ----------------------------------------------- */

typedef struct qos_process_state {
    qos_object_id_t  object_id;
    qos_object_id_t  cell_id;
    uint32_t         state;           /* QOS_PROCESS_STATE_* */
    uint32_t         thread_count;    /* threads currently attached */
    char             name[QOS_PROCESS_NAME_MAX + 1];
} qos_process_state_t;

/* ---- API --------------------------------------------------------------- */

/*
 * qos_process_table_init — zero the process pool.
 * Must be called once at kernel init.
 */
void qos_process_table_init(void);

/*
 * qos_process_create — create a new process inside |cell_cap|'s cell.
 *
 * cell_cap must have QOS_RIGHT_OWN.  The cell must be ALIVE or CREATING.
 * On success, *out_cap has full rights on the new process (state CREATING).
 * The process is registered in the cell's process list.
 *
 * Returns QOS_ERR_LIMIT if the process pool or cell process list is full.
 */
qos_status_t qos_process_create(qos_cap_t   cell_cap,
                                 const char *name,
                                 qos_cap_t  *out_cap);

/*
 * qos_process_destroy — free the process, deregister it from its cell,
 * and release the kernel object slot.
 * Requires QOS_RIGHT_DESTROY.  Fails if state is already DESTROYED.
 */
qos_status_t qos_process_destroy(qos_cap_t proc_cap);

/*
 * qos_process_get_info — copy process state into *out.
 * Requires QOS_RIGHT_INSPECT.
 */
qos_status_t qos_process_get_info(qos_cap_t            proc_cap,
                                   qos_process_state_t *out);

/*
 * qos_process_set_state — transition the process to |new_state|.
 * Enforces valid transitions (see state machine above).
 * Requires QOS_RIGHT_CONFIGURE.
 */
qos_status_t qos_process_set_state(qos_cap_t proc_cap, uint32_t new_state);

/*
 * qos_process_attach_thread — record |thread_id| as belonging to this
 * process.  Fails if QOS_PROCESS_MAX_THREADS is already reached.
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_process_attach_thread(qos_cap_t       proc_cap,
                                        qos_object_id_t thread_id);

/*
 * qos_process_detach_thread_by_id — remove |thread_id| from the process's
 * thread list.  No capability check; called by thread teardown code which
 * may not have the process cap but knows both object IDs.
 */
void qos_process_detach_thread_by_id(qos_object_id_t proc_id,
                                      qos_object_id_t thread_id);

/*
 * qos_process_get_vspace — return a pointer to the process's virtual
 * address space for use by qos_area_map / qos_area_unmap.
 * Requires QOS_RIGHT_WRITE (mapping is a mutating operation).
 */
qos_status_t qos_process_get_vspace(qos_cap_t     proc_cap,
                                     qos_vspace_t **out_vspace);

/*
 * qos_process_wait_state_change — polling groundwork for proc_wait.
 *
 * Returns QOS_OK and stores the current process state in *out_state if the
 * process state differs from observed_state. Returns QOS_ERR_TIMEOUT when the
 * state has not changed yet.
 * Requires QOS_RIGHT_INSPECT.
 */
qos_status_t qos_process_wait_state_change(qos_cap_t proc_cap,
                                            uint32_t observed_state,
                                            uint32_t *out_state);

#endif /* QOS_KERNEL_PROCESS_H */
