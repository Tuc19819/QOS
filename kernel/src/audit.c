/*
 * audit.c — Audit stream object.
 *
 * Phase 4: memory-backed ring buffer.  Each stream is a fixed-depth
 * circular buffer of qos_audit_event_t records.
 *
 * Ring layout:
 *   g_ring_head[i]  — index of the next slot to write (mod DEPTH)
 *   g_ring_fill[i]  — count of valid events currently in the ring
 *   Reading starts at slot (head - fill + DEPTH) % DEPTH (oldest).
 */

#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/audit.h>
#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/time.h>

/* ---- Module state ------------------------------------------------------ */

/*
 * The ring buffer for each stream is stored separately from the state
 * metadata to keep the state struct small (audit_get_info copies it).
 */
typedef struct {
    qos_audit_event_t events[QOS_AUDIT_MAX_EVENTS];
} audit_ring_t;

static qos_audit_stream_state_t g_stream_pool[QOS_AUDIT_MAX_STREAMS];
static audit_ring_t             g_ring_pool[QOS_AUDIT_MAX_STREAMS];
static uint32_t                 g_ring_head[QOS_AUDIT_MAX_STREAMS];
static uint32_t                 g_ring_fill[QOS_AUDIT_MAX_STREAMS];
static uint8_t                  g_stream_in_use[QOS_AUDIT_MAX_STREAMS];
static const size_t             g_pool_sz =
    sizeof(g_stream_pool) / sizeof(g_stream_pool[0]);

/* ---- Internal helpers -------------------------------------------------- */

static qos_audit_stream_state_t *
stream_pool_alloc(size_t *out_idx)
{
    size_t i;
    for (i = 0; i < g_pool_sz; i++) {
        if (!g_stream_in_use[i]) {
            g_stream_in_use[i] = 1;
            *out_idx = i;
            return &g_stream_pool[i];
        }
    }
    return NULL;
}

static void
stream_pool_free(size_t idx)
{
    if (idx < g_pool_sz) {
        g_stream_in_use[idx] = 0;
    }
}

static qos_status_t
stream_lookup_cap(qos_cap_t audit_cap,
                  qos_kernel_cap_entry_t       **out_cap_entry,
                  qos_audit_stream_state_t     **out_state,
                  size_t                        *out_idx)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_status_t            s;
    size_t                  i;

    s = qos_cap_lookup(audit_cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_AUDIT_STREAM) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    for (i = 0; i < g_pool_sz; i++) {
        if (g_stream_in_use[i] &&
            g_stream_pool[i].object_id == cap_entry->info.target_id) {
            *out_cap_entry = cap_entry;
            *out_state     = &g_stream_pool[i];
            *out_idx       = i;
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

static void
ring_append(size_t idx, const qos_audit_event_t *ev)
{
    uint32_t slot = g_ring_head[idx] % QOS_AUDIT_MAX_EVENTS;

    g_ring_pool[idx].events[slot] = *ev;
    g_ring_head[idx] = (g_ring_head[idx] + 1) % QOS_AUDIT_MAX_EVENTS;

    if (g_ring_fill[idx] < QOS_AUDIT_MAX_EVENTS) {
        g_ring_fill[idx]++;
    }
    /* If fill == MAX_EVENTS, head has just overwritten the oldest — no
       adjustment to fill needed; it stays at MAX_EVENTS. */
}

/* ---- Public API -------------------------------------------------------- */

void
qos_audit_table_init(void)
{
    qos_memset(g_stream_pool,  0, sizeof(g_stream_pool));
    qos_memset(g_ring_pool,    0, sizeof(g_ring_pool));
    qos_memset(g_ring_head,    0, sizeof(g_ring_head));
    qos_memset(g_ring_fill,    0, sizeof(g_ring_fill));
    qos_memset(g_stream_in_use, 0, sizeof(g_stream_in_use));
}

qos_status_t
qos_audit_stream_create(const char *name, qos_cap_t *out_cap)
{
    qos_audit_stream_state_t *st;
    qos_object_id_t           object_id;
    qos_cap_t                 cap;
    qos_status_t              s;
    size_t                    idx;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    st = stream_pool_alloc(&idx);
    if (st == NULL) {
        return QOS_ERR_LIMIT;
    }

    s = qos_object_alloc(QOS_OBJECT_AUDIT_STREAM, 0, &object_id);
    if (s != QOS_OK) {
        stream_pool_free(idx);
        return s;
    }

    s = qos_cap_alloc(QOS_OBJECT_AUDIT_STREAM, object_id,
                      QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_INSPECT |
                      QOS_RIGHT_OWN  | QOS_RIGHT_DESTROY,
                      &cap);
    if (s != QOS_OK) {
        stream_pool_free(idx);
        return s;
    }

    qos_memset(st, 0, sizeof(*st));
    st->object_id      = object_id;
    st->state          = QOS_AUDIT_STATE_ALIVE;
    st->total_appended = 0;
    st->buffered       = 0;
    qos_kstrncpy(st->name, name, QOS_AUDIT_NAME_MAX + 1);

    g_ring_head[idx] = 0;
    g_ring_fill[idx] = 0;

    *out_cap = cap;
    return QOS_OK;
}

qos_status_t
qos_audit_stream_destroy(qos_cap_t audit_cap)
{
    qos_kernel_cap_entry_t   *cap_entry;
    qos_audit_stream_state_t *st;
    size_t                    idx;
    qos_status_t              s;

    s = stream_lookup_cap(audit_cap, &cap_entry, &st, &idx);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_DESTROY)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (st->state == QOS_AUDIT_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }

    st->state = QOS_AUDIT_STATE_DESTROYED;
    stream_pool_free(idx);
    return QOS_OK;
}

qos_status_t
qos_audit_append(qos_cap_t audit_cap,
                 uint32_t event_type,
                 qos_object_id_t subject_id,
                 qos_object_id_t actor_id,
                 uint32_t detail_a, uint32_t detail_b)
{
    qos_kernel_cap_entry_t   *cap_entry;
    qos_audit_stream_state_t *st;
    size_t                    idx;
    qos_audit_event_t         ev;
    qos_status_t              s;

    s = stream_lookup_cap(audit_cap, &cap_entry, &st, &idx);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (st->state != QOS_AUDIT_STATE_ALIVE) {
        return QOS_ERR_BAD_STATE;
    }

    ev.event_type    = event_type;
    ev.subject_id    = subject_id;
    ev.actor_id      = actor_id;
    ev.timestamp_ns  = qos_time_monotonic_ns();
    ev.detail_a      = detail_a;
    ev.detail_b      = detail_b;

    ring_append(idx, &ev);
    st->total_appended++;
    st->buffered = g_ring_fill[idx];
    return QOS_OK;
}

qos_status_t
qos_audit_read(qos_cap_t audit_cap,
               uint32_t start_index,
               qos_audit_event_t *out_events,
               uint32_t max_events,
               uint32_t *out_count)
{
    qos_kernel_cap_entry_t   *cap_entry;
    qos_audit_stream_state_t *st;
    size_t                    idx;
    qos_status_t              s;
    uint32_t                  fill;
    uint32_t                  head;
    uint32_t                  oldest_slot;
    uint32_t                  n;
    uint32_t                  i;

    if (out_events == NULL || out_count == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    s = stream_lookup_cap(audit_cap, &cap_entry, &st, &idx);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_READ)) {
        return QOS_ERR_NO_RIGHTS;
    }

    fill = g_ring_fill[idx];
    head = g_ring_head[idx];

    if (start_index >= fill || fill == 0) {
        *out_count = 0;
        return QOS_OK;
    }

    /*
     * oldest_slot: the slot index in the ring array holding the oldest event.
     * When fill < MAX_EVENTS the ring is not yet wrapped:
     *   oldest = 0, events are in slots [0 .. fill-1] in order.
     * When fill == MAX_EVENTS (ring wrapped):
     *   oldest = head (head points to the slot that will be overwritten next,
     *   which is currently the oldest surviving event).
     */
    if (fill < QOS_AUDIT_MAX_EVENTS) {
        oldest_slot = 0;
    } else {
        oldest_slot = head;
    }

    n = fill - start_index;
    if (n > max_events) {
        n = max_events;
    }

    for (i = 0; i < n; i++) {
        uint32_t slot = (oldest_slot + start_index + i) % QOS_AUDIT_MAX_EVENTS;
        out_events[i] = g_ring_pool[idx].events[slot];
    }

    *out_count = n;
    return QOS_OK;
}

qos_status_t
qos_audit_get_info(qos_cap_t audit_cap, qos_audit_stream_state_t *out)
{
    qos_kernel_cap_entry_t   *cap_entry;
    qos_audit_stream_state_t *st;
    size_t                    idx;
    qos_status_t              s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = stream_lookup_cap(audit_cap, &cap_entry, &st, &idx);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out = *st;
    out->buffered = g_ring_fill[idx];
    return QOS_OK;
}

void
qos_audit_append_internal(qos_object_id_t stream_id,
                           uint32_t event_type,
                           qos_object_id_t subject_id,
                           qos_object_id_t actor_id,
                           uint32_t detail_a, uint32_t detail_b)
{
    size_t            i;
    qos_audit_event_t ev;

    if (stream_id == 0) {
        return;
    }
    for (i = 0; i < g_pool_sz; i++) {
        if (!g_stream_in_use[i] ||
            g_stream_pool[i].object_id != stream_id ||
            g_stream_pool[i].state != QOS_AUDIT_STATE_ALIVE) {
            continue;
        }
        ev.event_type   = event_type;
        ev.subject_id   = subject_id;
        ev.actor_id     = actor_id;
        ev.timestamp_ns = qos_time_monotonic_ns();
        ev.detail_a     = detail_a;
        ev.detail_b     = detail_b;
        ring_append(i, &ev);
        g_stream_pool[i].total_appended++;
        g_stream_pool[i].buffered = g_ring_fill[i];
        return;
    }
}
