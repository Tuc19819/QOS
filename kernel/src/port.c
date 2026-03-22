#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/port.h>

/*
 * Port implementation — Phase 1 MVP
 *
 * Data structures
 * ───────────────
 *
 * g_port_states[]   — static pool of per-port state structs.
 *                     Indexed 0..QOS_PORT_MAX_PORTS-1.
 *                     Slot 0 is reserved (invalid).
 *
 * g_msg_pool[]      — global pool of message slots shared across all ports.
 *                     A port's circular queue stores indices into this pool.
 *
 * Per-port circular queue
 * ───────────────────────
 *   head            — index of the oldest message (next to recv)
 *   tail            — index of the next free queue slot (next to send)
 *   count           — number of messages currently queued
 *
 *   The queue array holds QOS_PORT_MAX_QUEUE_DEPTH entries.
 *   Each entry is an index into g_msg_pool[] (plus 1; 0 = empty sentinel).
 *
 * Blocking
 * ────────
 * This implementation is non-blocking.  qos_port_send returns QOS_ERR_BUSY
 * when the queue is full; qos_port_recv returns QOS_ERR_TIMEOUT when empty.
 * Blocking will be added in Phase 1.5 after the scheduler is wired to the
 * timer interrupt.
 */

/* ---- Pool sizes -------------------------------------------------------- */

#define QOS_PORT_MAX_PORTS    64
#define QOS_PORT_MSG_POOL_SZ  512   /* shared across all ports */

/* Sentinel: pool slot 0 is never used so index 0 means "no message". */
#define MSG_SLOT_NONE 0u

/* ---- Internal port state ---------------------------------------------- */

typedef struct {
    /* Back-reference to kernel object id. */
    qos_object_id_t object_id;

    /* Queue parameters. */
    uint32_t        queue_depth;  /* configured maximum */
    uint32_t        count;        /* messages currently queued */
    uint32_t        head;         /* dequeue position */
    uint32_t        tail;         /* enqueue position */

    /* Circular buffer of pool indices (1-based; 0 = empty). */
    uint16_t        queue[QOS_PORT_MAX_QUEUE_DEPTH];

    /* Is this slot in use? */
    uint8_t         in_use;
} port_state_t;

/* ---- Static pools ------------------------------------------------------ */

static port_state_t  g_port_states[QOS_PORT_MAX_PORTS];
static qos_port_msg_t g_msg_pool[QOS_PORT_MSG_POOL_SZ];
static uint8_t        g_msg_in_use[QOS_PORT_MSG_POOL_SZ];

/* ---- Helpers ----------------------------------------------------------- */

/*
 * Allocate a slot from the global message pool.
 * Returns 1-based index on success, 0 on failure.
 */
static uint16_t
msg_slot_alloc(void)
{
    /* Start at 1: slot 0 is the "none" sentinel. */
    for (uint16_t i = 1; i < QOS_PORT_MSG_POOL_SZ; i++) {
        if (!g_msg_in_use[i]) {
            g_msg_in_use[i] = 1;
            qos_memset(&g_msg_pool[i], 0, sizeof(qos_port_msg_t));
            return i;
        }
    }
    return MSG_SLOT_NONE;
}

static void
msg_slot_free(uint16_t idx)
{
    if (idx == MSG_SLOT_NONE || idx >= QOS_PORT_MSG_POOL_SZ) {
        return;
    }
    g_msg_in_use[idx] = 0;
}

/*
 * Allocate a port_state slot.  Returns pointer on success, NULL on failure.
 */
static port_state_t *
port_state_alloc(void)
{
    /* Slot 0 reserved. */
    for (uint32_t i = 1; i < QOS_PORT_MAX_PORTS; i++) {
        if (!g_port_states[i].in_use) {
            qos_memset(&g_port_states[i], 0, sizeof(port_state_t));
            g_port_states[i].in_use = 1;
            return &g_port_states[i];
        }
    }
    return NULL;
}

/*
 * Look up the port_state for a given capability.
 * Validates capability type and required rights.
 */
static qos_status_t
port_state_from_cap(qos_cap_t     port_cap,
                    qos_rights_t  required_rights,
                    port_state_t **out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_kernel_object_t    *obj;
    qos_status_t            status;

    status = qos_cap_lookup(port_cap, &cap_entry);
    if (status != QOS_OK) {
        return status;
    }

    if (cap_entry->info.target_type != QOS_OBJECT_PORT) {
        return QOS_ERR_WRONG_TYPE;
    }

    if ((cap_entry->info.rights & required_rights) != required_rights) {
        return QOS_ERR_NO_RIGHTS;
    }

    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }

    status = qos_object_lookup(cap_entry->info.target_id, &obj);
    if (status != QOS_OK) {
        return status;
    }

    *out_state = (port_state_t *)obj->payload;
    if (*out_state == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    return QOS_OK;
}

/* Copy min(a, b) bytes. */
static uint32_t
u32_min(uint32_t a, uint32_t b)
{
    return (a < b) ? a : b;
}

/* ---- Public API ------------------------------------------------------- */

void
qos_port_table_init(void)
{
    qos_memset(g_port_states, 0, sizeof(g_port_states));
    qos_memset(g_msg_pool,    0, sizeof(g_msg_pool));
    qos_memset(g_msg_in_use,  0, sizeof(g_msg_in_use));
}

qos_status_t
qos_port_create(uint32_t queue_depth, qos_cap_t *out_cap)
{
    qos_object_id_t   object_id;
    qos_kernel_object_t *obj;
    port_state_t      *state;
    qos_status_t       status;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    if (queue_depth == 0 || queue_depth > QOS_PORT_MAX_QUEUE_DEPTH) {
        return QOS_ERR_LIMIT;
    }

    /* Allocate kernel object. */
    status = qos_object_alloc(QOS_OBJECT_PORT, 0, &object_id);
    if (status != QOS_OK) {
        return status;
    }

    /* Allocate and wire the port state payload. */
    state = port_state_alloc();
    if (state == NULL) {
        return QOS_ERR_LIMIT;
    }

    state->object_id   = object_id;
    state->queue_depth = queue_depth;
    state->count       = 0;
    state->head        = 0;
    state->tail        = 0;

    /* Attach state to the kernel object. */
    status = qos_object_lookup(object_id, &obj);
    if (status != QOS_OK) {
        return status;
    }
    obj->payload = (void *)state;

    /* Issue a capability with all MVP rights. */
    return qos_cap_alloc(QOS_OBJECT_PORT, object_id,
                         QOS_RIGHT_INSPECT  |
                         QOS_RIGHT_READ     |
                         QOS_RIGHT_WRITE    |
                         QOS_RIGHT_CONFIGURE|
                         QOS_RIGHT_DESTROY  |
                         QOS_RIGHT_DELEGATE,
                         out_cap);
}

qos_status_t
qos_port_send(qos_cap_t                  port_cap,
              const qos_msg_header_v0_t *header,
              const qos_msg_desc_v0_t   *descs,
              uint32_t                   ndesc,
              const void                *payload,
              uint32_t                   payload_size)
{
    port_state_t  *state;
    qos_status_t   status;
    uint16_t       slot_idx;
    qos_port_msg_t *slot;
    uint32_t        copy_descs;
    uint32_t        copy_payload;

    if (header == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    status = port_state_from_cap(port_cap, QOS_RIGHT_WRITE, &state);
    if (status != QOS_OK) {
        return status;
    }

    if (state->count >= state->queue_depth) {
        return QOS_ERR_BUSY;
    }

    /* Grab a message pool slot. */
    slot_idx = msg_slot_alloc();
    if (slot_idx == MSG_SLOT_NONE) {
        return QOS_ERR_LIMIT;
    }

    slot = &g_msg_pool[slot_idx];

    /* Copy header. */
    qos_memcpy(&slot->header, header, sizeof(qos_msg_header_v0_t));

    /* Copy descriptors (capped at QOS_PORT_MSG_MAX_DESCS). */
    copy_descs = u32_min(ndesc, QOS_PORT_MSG_MAX_DESCS);
    if (copy_descs > 0 && descs != NULL) {
        qos_memcpy(slot->descs, descs,
                   copy_descs * sizeof(qos_msg_desc_v0_t));
    }
    slot->header.descriptor_count = copy_descs;

    /* Copy inline payload (capped at QOS_PORT_MSG_INLINE_MAX). */
    copy_payload = u32_min(payload_size, QOS_PORT_MSG_INLINE_MAX);
    if (copy_payload > 0 && payload != NULL) {
        qos_memcpy(slot->payload, payload, copy_payload);
    }
    slot->header.payload_size = copy_payload;

    /* Enqueue. */
    state->queue[state->tail] = slot_idx;
    state->tail = (state->tail + 1) % state->queue_depth;
    state->count++;

    return QOS_OK;
}

qos_status_t
qos_port_call(qos_cap_t                  port_cap,
              const qos_msg_header_v0_t *header,
              const qos_msg_desc_v0_t   *descs,
              uint32_t                   ndesc,
              const void                *payload,
              uint32_t                   payload_size,
              qos_cap_t                 *out_reply_port_cap)
{
    qos_cap_t            reply_port_cap;
    port_state_t        *reply_state;
    qos_msg_header_v0_t  call_header;
    qos_msg_desc_v0_t    call_descs[QOS_PORT_MSG_MAX_DESCS];
    uint32_t             copy_descs;
    qos_status_t         s;

    if (header == NULL || out_reply_port_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Create a single-slot reply port. */
    s = qos_port_create(1, &reply_port_cap);
    if (s != QOS_OK) {
        return s;
    }

    /* Look up reply port's object_id to embed in header. */
    s = port_state_from_cap(reply_port_cap, 0, &reply_state);
    if (s != QOS_OK) {
        return s;
    }

    /* Build the outgoing header. */
    call_header = *header;
    call_header.reply_port_id = reply_state->object_id;
    call_header.flags |= QOS_MSG_FLAG_REQUEST;

    /* Copy caller's descriptors, leaving room for the reply cap descriptor. */
    copy_descs = ndesc;
    if (copy_descs > QOS_PORT_MSG_MAX_DESCS - 1u) {
        copy_descs = QOS_PORT_MSG_MAX_DESCS - 1u;
    }
    if (copy_descs > 0 && descs != NULL) {
        qos_memcpy(call_descs, descs, copy_descs * sizeof(qos_msg_desc_v0_t));
    }

    /* Append reply port cap as final capability descriptor. */
    call_descs[copy_descs].type  = QOS_MSG_DESC_CAPABILITY;
    call_descs[copy_descs].size  = 0;
    call_descs[copy_descs].flags = 0;
    call_descs[copy_descs].a0   = (uint64_t)reply_port_cap;
    call_descs[copy_descs].a1   = 0;
    call_descs[copy_descs].a2   = 0;
    copy_descs++;

    call_header.descriptor_count = copy_descs;

    s = qos_port_send(port_cap, &call_header, call_descs, copy_descs,
                      payload, payload_size);
    if (s != QOS_OK) {
        return s;
    }

    *out_reply_port_cap = reply_port_cap;
    return QOS_OK;
}

qos_status_t
qos_port_reply(qos_cap_t                  reply_port_cap,
               const qos_msg_header_v0_t *header,
               const qos_msg_desc_v0_t   *descs,
               uint32_t                   ndesc,
               const void                *payload,
               uint32_t                   payload_size)
{
    qos_msg_header_v0_t reply_header;

    if (header == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    reply_header = *header;
    reply_header.flags = (reply_header.flags & ~(uint32_t)QOS_MSG_FLAG_REQUEST)
                       | QOS_MSG_FLAG_REPLY;
    return qos_port_send(reply_port_cap, &reply_header, descs, ndesc,
                         payload, payload_size);
}

qos_status_t
qos_port_recv(qos_cap_t            port_cap,
              qos_msg_header_v0_t *out_header,
              qos_msg_desc_v0_t   *out_descs,
              uint32_t             max_descs,
              void                *payload_buf,
              uint32_t             payload_buf_size,
              uint32_t            *out_payload_size)
{
    port_state_t  *state;
    qos_status_t   status;
    uint16_t       slot_idx;
    qos_port_msg_t *slot;
    uint32_t        copy_descs;
    uint32_t        copy_payload;

    if (out_header == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    status = port_state_from_cap(port_cap, QOS_RIGHT_READ, &state);
    if (status != QOS_OK) {
        return status;
    }

    if (state->count == 0) {
        return QOS_ERR_TIMEOUT;
    }

    /* Dequeue oldest message. */
    slot_idx = state->queue[state->head];
    state->head  = (state->head + 1) % state->queue_depth;
    state->count--;

    if (slot_idx == MSG_SLOT_NONE || slot_idx >= QOS_PORT_MSG_POOL_SZ) {
        return QOS_ERR_CORRUPT;
    }

    slot = &g_msg_pool[slot_idx];

    /* Copy header to caller. */
    qos_memcpy(out_header, &slot->header, sizeof(qos_msg_header_v0_t));

    /* Copy descriptors. */
    copy_descs = u32_min(slot->header.descriptor_count, max_descs);
    if (copy_descs > 0 && out_descs != NULL) {
        qos_memcpy(out_descs, slot->descs,
                   copy_descs * sizeof(qos_msg_desc_v0_t));
    }

    /* Copy inline payload. */
    copy_payload = u32_min(slot->header.payload_size, payload_buf_size);
    if (copy_payload > 0 && payload_buf != NULL) {
        qos_memcpy(payload_buf, slot->payload, copy_payload);
    }

    if (out_payload_size != NULL) {
        *out_payload_size = slot->header.payload_size; /* original size */
    }

    /* Release pool slot. */
    msg_slot_free(slot_idx);

    return QOS_OK;
}
