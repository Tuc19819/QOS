#ifndef QOS_KERNEL_PORT_H
#define QOS_KERNEL_PORT_H

/*
 * Port and Message IPC
 *
 * Ports are the primary inter-process coordination primitive in QOS.
 * A port is a kernel-managed bounded FIFO queue of typed messages.
 *
 * Message format (MVP inline store):
 *   header    — qos_msg_header_v0_t (opcode, flags, txid, reply port, …)
 *   descs[]   — up to QOS_PORT_MSG_MAX_DESCS typed descriptors
 *   payload[] — up to QOS_PORT_MSG_INLINE_MAX bytes of inline data
 *
 * Port lifecycle:
 *   qos_port_create  → allocates port object + initial capability
 *   qos_port_send    → enqueue a message (non-blocking MVP; returns
 *                       QOS_ERR_BUSY if queue full)
 *   qos_port_recv    → dequeue a message (non-blocking MVP; returns
 *                       QOS_ERR_TIMEOUT if queue empty)
 *
 * Blocking send/recv will be added in Phase 1 once the scheduler is wired
 * to the timer interrupt.
 *
 * Rights model (MVP):
 *   port_create issues a capability with all rights.
 *   qos_port_send requires QOS_RIGHT_WRITE.
 *   qos_port_recv requires QOS_RIGHT_READ.
 *   Separate send-only / recv-only capabilities should be issued by a
 *   broker in production; the full-rights capability is for bring-up.
 */

#include <qos/message.h>
#include <qos/types.h>

/* ---- Constants --------------------------------------------------------- */

#define QOS_PORT_MAX_QUEUE_DEPTH   64
#define QOS_PORT_MSG_MAX_DESCS      4
#define QOS_PORT_MSG_INLINE_MAX   128

/* ---- Public types ------------------------------------------------------ */

/*
 * Kernel view of a message as stored in the port queue.
 * This replaces the old qos_kernel_message_t that used a pointer payload —
 * inline storage avoids heap dependency during Phase 1 bring-up.
 */
typedef struct qos_port_msg {
    qos_msg_header_v0_t header;
    qos_msg_desc_v0_t   descs[QOS_PORT_MSG_MAX_DESCS];
    uint8_t             payload[QOS_PORT_MSG_INLINE_MAX];
} qos_port_msg_t;

/*
 * Kernel object payload for a port.
 * Stored in g_kernel_object[id].payload.
 */
typedef struct qos_kernel_port {
    qos_object_id_t object_id;
    uint32_t        queue_depth;   /* max messages allowed in queue */
    uint32_t        queued_count;  /* messages currently queued     */
} qos_kernel_port_t;

/* ---- API --------------------------------------------------------------- */

void         qos_port_table_init(void);

/*
 * qos_port_create
 *
 * Allocate a port with at most queue_depth queued messages.
 * On success, *out_cap holds a capability with full rights.
 */
qos_status_t qos_port_create(uint32_t queue_depth, qos_cap_t *out_cap);

/*
 * qos_port_send
 *
 * Enqueue a message on the port identified by port_cap.
 * Requires QOS_RIGHT_WRITE.
 *
 * At most QOS_PORT_MSG_MAX_DESCS descriptors and QOS_PORT_MSG_INLINE_MAX
 * bytes of payload are stored; excess is silently truncated for MVP.
 *
 * Returns QOS_ERR_BUSY if the queue is full.
 */
qos_status_t qos_port_send(qos_cap_t                  port_cap,
                            const qos_msg_header_v0_t *header,
                            const qos_msg_desc_v0_t   *descs,
                            uint32_t                   ndesc,
                            const void                *payload,
                            uint32_t                   payload_size);

/*
 * qos_port_recv
 *
 * Dequeue the oldest message from the port identified by port_cap.
 * Requires QOS_RIGHT_READ.
 *
 * Copies the message header into *out_header, up to max_descs
 * descriptors into out_descs[], and up to payload_buf_size bytes of
 * inline payload into payload_buf.  Sets *out_payload_size to the
 * original payload length (may exceed payload_buf_size if buffer is
 * too small — the message is still consumed).
 *
 * Returns QOS_ERR_TIMEOUT if the queue is empty.
 */
qos_status_t qos_port_recv(qos_cap_t            port_cap,
                            qos_msg_header_v0_t *out_header,
                            qos_msg_desc_v0_t   *out_descs,
                            uint32_t             max_descs,
                            void                *payload_buf,
                            uint32_t             payload_buf_size,
                            uint32_t            *out_payload_size);

/*
 * qos_port_call
 *
 * Synchronous request helper.  Creates a single-slot reply port, embeds
 * its object_id in header->reply_port_id and its capability as a
 * QOS_MSG_DESC_CAPABILITY descriptor appended to the descriptor list,
 * then sends the message to port_cap.
 *
 * On success, *out_reply_port_cap is the reply port the caller should
 * call qos_port_recv on to collect the reply.  The reply port is fully
 * owned by the caller; destroy it after recv if no longer needed.
 *
 * Requires QOS_RIGHT_WRITE on port_cap.
 * Returns QOS_ERR_LIMIT if the global port pool or message pool is full.
 */
qos_status_t qos_port_call(qos_cap_t                  port_cap,
                            const qos_msg_header_v0_t *header,
                            const qos_msg_desc_v0_t   *descs,
                            uint32_t                   ndesc,
                            const void                *payload,
                            uint32_t                   payload_size,
                            qos_cap_t                 *out_reply_port_cap);

/*
 * qos_port_reply
 *
 * Send a reply to a reply port obtained from a QOS_MSG_DESC_CAPABILITY
 * descriptor in a received call message.  Forces QOS_MSG_FLAG_REPLY on
 * the outgoing header and clears QOS_MSG_FLAG_REQUEST.
 *
 * Requires QOS_RIGHT_WRITE on reply_port_cap.
 */
qos_status_t qos_port_reply(qos_cap_t                  reply_port_cap,
                             const qos_msg_header_v0_t *header,
                             const qos_msg_desc_v0_t   *descs,
                             uint32_t                   ndesc,
                             const void                *payload,
                             uint32_t                   payload_size);

#endif /* QOS_KERNEL_PORT_H */
