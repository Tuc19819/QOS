#ifndef QOS_OBJECT_H
#define QOS_OBJECT_H

#include <qos/types.h>

typedef struct qos_object_info {
    qos_object_type_t type;
    qos_object_id_t object_id;
    qos_state_t state;
    qos_object_id_t parent_id;
} qos_object_info_t;

typedef struct qos_cap_info {
    qos_cap_t cap;
    qos_object_type_t target_type;
    qos_object_id_t target_id;
    qos_rights_t rights;
    qos_flags_t flags;
} qos_cap_info_t;

#endif
