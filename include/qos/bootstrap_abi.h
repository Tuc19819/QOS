#ifndef QOS_BOOTSTRAP_ABI_H
#define QOS_BOOTSTRAP_ABI_H

#include <stdint.h>

#include <qos/boot_info.h>
#include <qos/types.h>

#define QOS_BOOTSTRAP_ABI_V0 1u
#define QOS_BOOTSTRAP_FLAG_MANIFEST_USER_MAPPED  (1u << 0)
#define QOS_BOOTSTRAP_FLAG_STACK_USER_MAPPED     (1u << 1)
#define QOS_BOOTSTRAP_FLAG_BOOT_INFO_RAW_PTRS    (1u << 2)

enum {
    QOS_BOOTSTRAP_CAP_PROC_SELF = 0,
    QOS_BOOTSTRAP_CAP_ROOT_CELL_OBSERVE = 1,
    QOS_BOOTSTRAP_CAP_BOOT_AUDIT = 2,
    QOS_BOOTSTRAP_CAP_BOOT_STORE = 3,
    QOS_BOOTSTRAP_CAP_BOOTSTRAP_PORT = 4,
    QOS_BOOTSTRAP_CAP_COUNT = 5
};

typedef struct qos_bootstrap_cap_slot_v0 {
    uint32_t slot;
    uint32_t reserved0;
    qos_cap_t cap;
    qos_rights_t rights;
    uint32_t reserved1;
} qos_bootstrap_cap_slot_v0_t;

typedef struct qos_bootstrap_manifest_v0 {
    uint32_t abi_version;
    uint32_t flags;
    uint32_t cap_count;
    uint32_t reserved0;
    qos_object_id_t bootstrap_process_id;
    qos_object_id_t bootstrap_thread_id;
    uint64_t entry_arg0;
    uint64_t entry_arg1;
    uint64_t user_stack_top;
    uint64_t reserved1;
    qos_boot_info_t boot_info;
    qos_bootstrap_cap_slot_v0_t caps[QOS_BOOTSTRAP_CAP_COUNT];
} qos_bootstrap_manifest_v0_t;

#endif
