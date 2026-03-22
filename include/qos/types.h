#ifndef QOS_TYPES_H
#define QOS_TYPES_H

#include <stdint.h>

typedef int64_t qos_status_t;
typedef uint64_t qos_cap_t;
typedef uint64_t qos_object_id_t;
typedef uint64_t qos_tx_id_t;
typedef uint64_t qos_time_ns_t;
typedef uint32_t qos_rights_t;
typedef uint32_t qos_flags_t;
typedef uint32_t qos_object_type_t;
typedef uint32_t qos_state_t;

enum {
    QOS_OK = 0,
    QOS_ERR_INVALID_CAP = -1,
    QOS_ERR_WRONG_TYPE = -2,
    QOS_ERR_NO_RIGHTS = -3,
    QOS_ERR_NOT_FOUND = -4,
    QOS_ERR_BAD_STATE = -5,
    QOS_ERR_ALREADY_EXISTS = -6,
    QOS_ERR_LIMIT = -7,
    QOS_ERR_TIMEOUT = -8,
    QOS_ERR_BUSY = -9,
    QOS_ERR_UNSUPPORTED = -10,
    QOS_ERR_IO = -11,
    QOS_ERR_CORRUPT = -12
};

enum {
    QOS_OBJECT_NONE = 0,
    QOS_OBJECT_CELL = 1,
    QOS_OBJECT_PROCESS = 2,
    QOS_OBJECT_THREAD = 3,
    QOS_OBJECT_TASK = 4,
    QOS_OBJECT_PORT = 5,
    QOS_OBJECT_AREA = 6,
    QOS_OBJECT_STORE = 7,
    QOS_OBJECT_SOUP = 8,
    QOS_OBJECT_KOBJECT = 9,
    QOS_OBJECT_PROJECTION = 10,
    QOS_OBJECT_DEVICE = 11,
    QOS_OBJECT_PRINCIPAL = 12,
    QOS_OBJECT_CAPABILITY = 13,
    QOS_OBJECT_POLICY_SET = 14,
    QOS_OBJECT_AUDIT_STREAM = 15
};

enum {
    QOS_RIGHT_DISCOVER = 1u << 0,
    QOS_RIGHT_INSPECT = 1u << 1,
    QOS_RIGHT_READ = 1u << 2,
    QOS_RIGHT_WRITE = 1u << 3,
    QOS_RIGHT_CONFIGURE = 1u << 4,
    QOS_RIGHT_SIGNAL = 1u << 5,
    QOS_RIGHT_SUSPEND = 1u << 6,
    QOS_RIGHT_RESUME = 1u << 7,
    QOS_RIGHT_ATTACH = 1u << 8,
    QOS_RIGHT_DESTROY = 1u << 9,
    QOS_RIGHT_DELEGATE = 1u << 10,
    QOS_RIGHT_OWN = 1u << 11
};

#endif
