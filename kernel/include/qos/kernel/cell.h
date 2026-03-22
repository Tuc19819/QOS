/*
 * cell.h — Cell lifecycle and state.
 *
 * The cell is the top-level administrative isolation boundary in QOS.
 * A cell owns processes, ports, stores, and policies.  Cells form a
 * parent-child hierarchy; the root cell is created at boot.
 *
 * Phase 2 cell model:
 *   - Static pool of QOS_CELL_MAX_CELLS cells.
 *   - Each cell tracks up to QOS_CELL_MAX_PROCESSES process object IDs.
 *   - Full lifecycle state machine: CREATING → ALIVE → STOPPING → DESTROYED.
 *   - Parent/child hierarchy (parent_cell_id == 0 means root cell).
 */

#ifndef QOS_KERNEL_CELL_H
#define QOS_KERNEL_CELL_H

#include <stddef.h>
#include <stdint.h>

#include <qos/types.h>

/* ---- Limits ------------------------------------------------------------ */

#define QOS_CELL_MAX_CELLS      32
#define QOS_CELL_MAX_PROCESSES  64
#define QOS_CELL_NAME_MAX       63   /* max bytes in name, not incl. NUL     */

/* ---- Cell states ------------------------------------------------------- */

#define QOS_CELL_STATE_CREATING   0u
#define QOS_CELL_STATE_ALIVE      1u
#define QOS_CELL_STATE_STOPPING   2u
#define QOS_CELL_STATE_FROZEN     3u
#define QOS_CELL_STATE_DESTROYED  4u

/* ---- Cell state record ------------------------------------------------- */

typedef struct qos_cell_state {
    qos_object_id_t  object_id;
    qos_object_id_t  parent_cell_id;    /* 0 = root cell                    */
    uint32_t         state;             /* QOS_CELL_STATE_*                  */
    char             name[QOS_CELL_NAME_MAX + 1];

    /* Processes belonging to this cell (object IDs, not caps). */
    qos_object_id_t  process_ids[QOS_CELL_MAX_PROCESSES];
    uint32_t         process_count;
} qos_cell_state_t;

/* ---- Public API --------------------------------------------------------- */

/*
 * qos_cell_table_init — zero the cell state pool and create the root cell.
 * Must be called once at kernel init.
 */
void qos_cell_table_init(void);

/*
 * qos_cell_root_cap — return the capability for the root cell.
 * Valid only after qos_cell_table_init().
 */
qos_cap_t qos_cell_root_cap(void);

/*
 * qos_cell_create — create a child cell under |parent_cap|.
 *
 * parent_cap must include QOS_RIGHT_OWN (own right on the parent cell).
 * name:        human-readable label (up to QOS_CELL_NAME_MAX bytes).
 * out_cap:     receives a full-rights capability to the new cell.
 *
 * The new cell starts in CREATING state; caller should transition it to
 * ALIVE when setup is complete (Phase 3 will add an explicit transition call).
 */
qos_status_t qos_cell_create(qos_cap_t   parent_cap,
                              const char *name,
                              qos_cap_t  *out_cap);

/*
 * qos_cell_destroy — transition the cell to DESTROYED, detach all processes,
 * and free the kernel object.  Fails if any process is still in the cell
 * and QOS_RIGHT_DESTROY was not in the cap's rights.
 *
 * In Phase 2 this is a hard destroy (no graceful stop).
 */
qos_status_t qos_cell_destroy(qos_cap_t cell_cap);

/*
 * qos_cell_attach_process — record |process_id| as belonging to |cell_cap|.
 * Called by process creation code (Codex's thread.c / process.c).
 */
qos_status_t qos_cell_attach_process(qos_cap_t       cell_cap,
                                      qos_object_id_t process_id);

/*
 * qos_cell_detach_process — remove |process_id| from |cell_cap|'s process list.
 * Called when a process terminates.
 */
qos_status_t qos_cell_detach_process(qos_cap_t       cell_cap,
                                      qos_object_id_t process_id);

/*
 * qos_cell_detach_process_by_id — internal variant of detach that looks up
 * the cell by object_id rather than capability.  Used by qos_process_destroy
 * which holds the process cap (not the cell cap) at teardown time.
 * No-op if cell_id or process_id is not found.
 */
void qos_cell_detach_process_by_id(qos_object_id_t cell_id,
                                    qos_object_id_t process_id);

/*
 * qos_cell_get_info — copy cell state into *out.
 */
qos_status_t qos_cell_get_info(qos_cap_t        cell_cap,
                                qos_cell_state_t *out);

/*
 * qos_cell_set_state — transition cell to a new state.
 * Enforces valid transitions; returns QOS_ERR_BAD_STATE on invalid transition.
 */
qos_status_t qos_cell_set_state(qos_cap_t cell_cap, uint32_t new_state);

#endif /* QOS_KERNEL_CELL_H */
