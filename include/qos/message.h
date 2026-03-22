#ifndef QOS_MESSAGE_H
#define QOS_MESSAGE_H

#include <qos/types.h>

enum {
    QOS_MSG_FLAG_ASYNC = 1u << 0,
    QOS_MSG_FLAG_REQUEST = 1u << 1,
    QOS_MSG_FLAG_REPLY = 1u << 2,
    QOS_MSG_FLAG_EVENT = 1u << 3,
    QOS_MSG_FLAG_KERNEL = 1u << 4
};

enum {
    QOS_MSG_DESC_CAPABILITY = 1,
    QOS_MSG_DESC_AREA = 2,
    QOS_MSG_DESC_INLINE_BLOB = 3
};

typedef struct qos_msg_header_v0 {
    uint16_t version;
    uint16_t header_size;
    uint32_t flags;
    uint64_t txid;
    uint64_t opcode;
    uint64_t source_port_id;
    uint64_t reply_port_id;
    uint32_t descriptor_count;
    uint32_t payload_size;
} qos_msg_header_v0_t;

typedef struct qos_msg_desc_v0 {
    uint16_t type;
    uint16_t size;
    uint32_t flags;
    uint64_t a0;
    uint64_t a1;
    uint64_t a2;
} qos_msg_desc_v0_t;

#endif
