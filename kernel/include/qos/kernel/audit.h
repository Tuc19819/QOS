#ifndef QOS_KERNEL_AUDIT_H
#define QOS_KERNEL_AUDIT_H

/*
 * audit.h — Audit stream object.
 *
 * An audit stream is a named, bounded ring buffer of typed events.
 * Every mutation that matters for agent accountability, rollback, and
 * compliance should append an event.  Callers hold a capability with
 * QOS_RIGHT_WRITE to append, QOS_RIGHT_READ to read.
 *
 * Phase 4 implementation: memory-backed ring buffer.  On-disk persistence
 * and replication are Phase 5+.
 *
 * Phase 4 limits:
 *   - Up to QOS_AUDIT_MAX_STREAMS streams system-wide.
 *   - Up to QOS_AUDIT_MAX_EVENTS events per stream (ring; oldest overwritten).
 *
 * Event types are 32-bit codes grouped by subsystem:
 *   0x0001-0x000F  kernel object lifecycle (create, destroy)
 *   0x0010-0x001F  capability lifecycle (issue, attenuate, revoke)
 *   0x0020-0x002F  storage (soup insert, update, delete)
 *   0x0030-0x003F  cell/process lifecycle
 *   0x0040-0x004F  agent actions (task start, pause, complete, rollback)
 *   0xFF00         generic / caller-defined
 *
 * Rights used:
 *   QOS_RIGHT_INSPECT  — qos_audit_get_info
 *   QOS_RIGHT_READ     — qos_audit_read
 *   QOS_RIGHT_WRITE    — qos_audit_append
 *   QOS_RIGHT_DESTROY  — qos_audit_stream_destroy
 */

#include <qos/types.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_AUDIT_MAX_STREAMS     8
#define QOS_AUDIT_MAX_EVENTS    128   /* ring buffer depth per stream */
#define QOS_AUDIT_NAME_MAX       63

/* Event type groups. */
#define QOS_AUDIT_EVENT_OBJ_CREATE      0x0001u
#define QOS_AUDIT_EVENT_OBJ_DESTROY     0x0002u
#define QOS_AUDIT_EVENT_CAP_ISSUE       0x0010u
#define QOS_AUDIT_EVENT_CAP_ATTENUATE   0x0011u
#define QOS_AUDIT_EVENT_CAP_REVOKE      0x0012u
#define QOS_AUDIT_EVENT_SOUP_INSERT     0x0020u
#define QOS_AUDIT_EVENT_SOUP_UPDATE     0x0021u
#define QOS_AUDIT_EVENT_SOUP_DELETE     0x0022u
#define QOS_AUDIT_EVENT_CELL_STATE      0x0030u
#define QOS_AUDIT_EVENT_AGENT_START     0x0040u
#define QOS_AUDIT_EVENT_AGENT_PAUSE     0x0041u
#define QOS_AUDIT_EVENT_AGENT_COMPLETE  0x0042u
#define QOS_AUDIT_EVENT_AGENT_ROLLBACK  0x0043u
#define QOS_AUDIT_EVENT_GENERIC         0xFF00u

#define QOS_AUDIT_STATE_ALIVE     0u
#define QOS_AUDIT_STATE_DESTROYED 1u

/* ---- Types ------------------------------------------------------------- */

/*
 * A single audit event record.
 *
 *  subject_id   — the object being acted on (cell, soup entry, cap, …)
 *  actor_id     — who performed the action (process object_id, agent id)
 *  timestamp_ns — nanoseconds since boot; 0 until the kernel clock is wired
 *  detail_a/b   — event-specific payload (rights mask, state value, etc.)
 */
typedef struct qos_audit_event {
    uint32_t        event_type;
    qos_object_id_t subject_id;
    qos_object_id_t actor_id;
    uint64_t        timestamp_ns;
    uint32_t        detail_a;
    uint32_t        detail_b;
} qos_audit_event_t;

/*
 * Audit stream metadata, returned by qos_audit_get_info().
 */
typedef struct qos_audit_stream_state {
    qos_object_id_t object_id;
    uint32_t        state;
    uint32_t        total_appended;   /* monotonic; never resets   */
    uint32_t        buffered;         /* events currently in ring  */
    char            name[QOS_AUDIT_NAME_MAX + 1];
} qos_audit_stream_state_t;

/* ---- API --------------------------------------------------------------- */

void qos_audit_table_init(void);

/*
 * qos_audit_stream_create — allocate a named audit stream.
 * On success, *out_cap has full rights on the new stream.
 */
qos_status_t qos_audit_stream_create(const char *name, qos_cap_t *out_cap);

/*
 * qos_audit_stream_destroy — free the stream.
 * Requires QOS_RIGHT_DESTROY.
 */
qos_status_t qos_audit_stream_destroy(qos_cap_t audit_cap);

/*
 * qos_audit_append — append one event to the stream.
 *
 * If the ring is full, the oldest event is silently overwritten
 * (total_appended still increments so callers can detect overflow).
 * Requires QOS_RIGHT_WRITE.
 */
qos_status_t qos_audit_append(qos_cap_t audit_cap,
                               uint32_t event_type,
                               qos_object_id_t subject_id,
                               qos_object_id_t actor_id,
                               uint32_t detail_a, uint32_t detail_b);

/*
 * qos_audit_read — read up to max_events events from the ring.
 *
 * Events are returned oldest-first starting at position start_index
 * (relative to the oldest buffered event, 0-based).
 * Sets *out_count to the number of events actually copied.
 * Requires QOS_RIGHT_READ.
 */
qos_status_t qos_audit_read(qos_cap_t audit_cap,
                             uint32_t start_index,
                             qos_audit_event_t *out_events,
                             uint32_t max_events,
                             uint32_t *out_count);

/* Requires QOS_RIGHT_INSPECT. */
qos_status_t qos_audit_get_info(qos_cap_t audit_cap,
                                 qos_audit_stream_state_t *out);

/*
 * qos_audit_append_internal — kernel-internal append by object_id.
 *
 * Used by subsystems (soup, cell, cap table) that hold the stream's
 * object_id but not a capability.  Silently does nothing if stream_id
 * is 0 or not found (safe to call unconditionally).
 */
void qos_audit_append_internal(qos_object_id_t stream_id,
                                uint32_t event_type,
                                qos_object_id_t subject_id,
                                qos_object_id_t actor_id,
                                uint32_t detail_a, uint32_t detail_b);

#endif /* QOS_KERNEL_AUDIT_H */
