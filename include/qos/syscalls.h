#ifndef QOS_SYSCALLS_H
#define QOS_SYSCALLS_H

#include <stddef.h>

#include <qos/object.h>
#include <qos/types.h>
#include <qos/message.h>
#include <qos/kernel/area.h>
#include <qos/kernel/cell.h>
#include <qos/kernel/process.h>
#include <qos/kernel/thread.h>
#include <qos/kernel/soup.h>
#include <qos/kernel/audit.h>

/* ---- Port ---------------------------------------------------------------- */

typedef struct qos_port_create_args {
    uint32_t    queue_depth;
    qos_flags_t flags;
    qos_cap_t   out_port;
} qos_port_create_args_t;

typedef struct qos_port_send_args {
    qos_cap_t                  port_cap;
    const qos_msg_header_v0_t *header;
    const qos_msg_desc_v0_t   *descs;
    uint32_t                   ndesc;
    const void                *payload;
    uint32_t                   payload_size;
} qos_port_send_args_t;

typedef struct qos_port_recv_args {
    qos_cap_t            port_cap;
    qos_msg_header_v0_t *out_header;
    qos_msg_desc_v0_t   *out_descs;
    uint32_t             max_descs;
    void                *payload_buf;
    uint32_t             payload_buf_size;
    uint32_t            *out_payload_size;
} qos_port_recv_args_t;

typedef struct qos_port_call_args {
    qos_cap_t                  port_cap;
    const qos_msg_header_v0_t *header;
    const qos_msg_desc_v0_t   *descs;
    uint32_t                   ndesc;
    const void                *payload;
    uint32_t                   payload_size;
    qos_cap_t                  out_reply_port_cap;
} qos_port_call_args_t;

typedef struct qos_port_reply_args {
    qos_cap_t                  reply_port_cap;
    const qos_msg_header_v0_t *header;
    const qos_msg_desc_v0_t   *descs;
    uint32_t                   ndesc;
    const void                *payload;
    uint32_t                   payload_size;
} qos_port_reply_args_t;

/* ---- Area ---------------------------------------------------------------- */

typedef struct qos_area_create_args {
    uint64_t    size;
    qos_flags_t protection_flags;
    qos_flags_t mapping_flags;
    qos_cap_t   out_area;
} qos_area_create_args_t;

typedef struct qos_area_map_args {
    qos_cap_t  area_cap;
    qos_cap_t  proc_cap;      /* process whose vspace to map into */
    uintptr_t  hint;          /* advisory virtual address hint (0 = any) */
    uint32_t   map_flags;     /* QOS_VMAP_* flags */
    uintptr_t  out_virt;      /* virtual address where area was mapped */
} qos_area_map_args_t;

typedef struct qos_area_unmap_args {
    qos_cap_t  area_cap;
    qos_cap_t  proc_cap;
} qos_area_unmap_args_t;

typedef struct qos_area_get_info_args {
    qos_cap_t         area_cap;
    qos_area_state_t *out;
} qos_area_get_info_args_t;

/* ---- Store --------------------------------------------------------------- */

typedef struct qos_store_create_args {
    qos_flags_t flags;
    qos_cap_t   out_store;
} qos_store_create_args_t;

typedef struct qos_soup_snapshot_args {
    qos_cap_t soup_cap;
    uint32_t  out_snap_id;
} qos_soup_snapshot_args_t;

typedef struct qos_soup_rollback_args {
    qos_cap_t soup_cap;
    uint32_t  snap_id;
} qos_soup_rollback_args_t;

/* ---- Cell ---------------------------------------------------------------- */

typedef struct qos_cell_create_args {
    qos_cap_t   parent_cap;
    const char *name;
    qos_cap_t   out_cap;
} qos_cell_create_args_t;

typedef struct qos_cell_set_state_args {
    qos_cap_t cell_cap;
    uint32_t  new_state;
} qos_cell_set_state_args_t;

typedef struct qos_cell_get_info_args {
    qos_cap_t         cell_cap;
    qos_cell_state_t *out;
} qos_cell_get_info_args_t;

/* ---- Capability ---------------------------------------------------------- */

typedef struct qos_cap_delegate_args {
    qos_cap_t    src_cap;
    qos_rights_t new_rights;
    qos_cap_t    out_cap;
} qos_cap_delegate_args_t;

typedef struct qos_cap_revoke_args {
    qos_cap_t own_cap;
    qos_cap_t target_cap;
} qos_cap_revoke_args_t;

/* ---- Thread -------------------------------------------------------------- */

typedef struct qos_thread_create_args {
    qos_cap_t   proc_cap;
    const char *name;
    qos_cap_t   out_cap;
} qos_thread_create_args_t;

typedef struct qos_thread_wait_args {
    qos_cap_t thread_cap;
    uint32_t  observed_state;
    uint32_t  out_state;
} qos_thread_wait_args_t;

typedef struct qos_proc_wait_args {
    qos_cap_t proc_cap;
    uint32_t  observed_state;
    uint32_t  out_state;
} qos_proc_wait_args_t;

/* ---- Soup ---------------------------------------------------------------- */

typedef struct qos_soup_create_args {
    qos_cap_t       store_cap;
    const char     *name;
    qos_schema_id_t schema_id;
    qos_cap_t       out_cap;
} qos_soup_create_args_t;

typedef struct qos_soup_insert_args {
    qos_cap_t        soup_cap;
    qos_schema_id_t  schema_id;
    const void      *payload;
    uint32_t         payload_size;
    qos_object_id_t  out_entry_id;
} qos_soup_insert_args_t;

typedef struct qos_soup_update_args {
    qos_cap_t        soup_cap;
    qos_object_id_t  entry_id;
    const void      *payload;
    uint32_t         payload_size;
} qos_soup_update_args_t;

typedef struct qos_soup_get_args {
    qos_cap_t         soup_cap;
    qos_object_id_t   entry_id;
    qos_soup_entry_t *out_entry;
} qos_soup_get_args_t;

typedef struct qos_soup_delete_args {
    qos_cap_t       soup_cap;
    qos_object_id_t entry_id;
} qos_soup_delete_args_t;

typedef struct qos_soup_get_info_args {
    qos_cap_t        soup_cap;
    qos_soup_state_t *out;
} qos_soup_get_info_args_t;

typedef struct qos_soup_query_args {
    qos_cap_t        soup_cap;
    qos_schema_id_t  schema_id;   /* 0 = all entries */
    qos_object_id_t *out_ids;
    uint32_t         max_ids;
    uint32_t         out_count;
} qos_soup_query_args_t;

/* ---- Audit --------------------------------------------------------------- */

typedef struct qos_audit_create_args {
    const char *name;
    qos_cap_t   out_cap;
} qos_audit_create_args_t;

typedef struct qos_audit_append_args {
    qos_cap_t       cap;
    uint32_t        event_type;
    qos_object_id_t subject_id;
    qos_object_id_t actor_id;
    uint32_t        detail_a;
    uint32_t        detail_b;
} qos_audit_append_args_t;

typedef struct qos_audit_read_args {
    qos_cap_t          cap;
    uint32_t           start_index;
    qos_audit_event_t *out_events;
    uint32_t           max_events;
    uint32_t          *out_count;
} qos_audit_read_args_t;

typedef struct qos_audit_get_info_args {
    qos_cap_t                  cap;
    qos_audit_stream_state_t  *out;
} qos_audit_get_info_args_t;

/* ---- Process ------------------------------------------------------------- */

typedef struct qos_proc_create_args {
    qos_cap_t   cell_cap;
    const char *name;
    qos_cap_t   out_cap;
} qos_proc_create_args_t;

typedef struct qos_proc_get_info_args {
    qos_cap_t            proc_cap;
    qos_process_state_t *out;
} qos_proc_get_info_args_t;

typedef struct qos_proc_set_state_args {
    qos_cap_t proc_cap;
    uint32_t  new_state;
} qos_proc_set_state_args_t;

/* ---- Syscall handler declarations --------------------------------------- */

qos_status_t qos_sys_obj_identify(qos_cap_t object, qos_object_info_t *out_info);
qos_status_t qos_sys_cap_query(qos_cap_t cap, qos_cap_info_t *out_info);
qos_status_t qos_sys_thread_yield(void);
qos_status_t qos_sys_thread_create(qos_thread_create_args_t *args);
qos_status_t qos_sys_thread_suspend(qos_cap_t thread_cap);
qos_status_t qos_sys_thread_resume(qos_cap_t thread_cap);
qos_status_t qos_sys_thread_wait(qos_thread_wait_args_t *args);
qos_status_t qos_sys_proc_wait(qos_proc_wait_args_t *args);
qos_status_t qos_sys_time_now(qos_time_ns_t *out_now);
qos_status_t qos_sys_time_sleep(qos_time_ns_t duration_ns);

qos_status_t qos_sys_port_create(qos_port_create_args_t *args);
qos_status_t qos_sys_port_send(qos_port_send_args_t *args);
qos_status_t qos_sys_port_recv(qos_port_recv_args_t *args);
qos_status_t qos_sys_port_call(qos_port_call_args_t *args);
qos_status_t qos_sys_port_reply(qos_port_reply_args_t *args);

qos_status_t qos_sys_area_create(qos_area_create_args_t *args);
qos_status_t qos_sys_area_map(qos_area_map_args_t *args);
qos_status_t qos_sys_area_unmap(qos_area_unmap_args_t *args);
qos_status_t qos_sys_area_get_info(qos_area_get_info_args_t *args);

qos_status_t qos_sys_store_create(qos_store_create_args_t *args);
qos_status_t qos_sys_soup_snapshot(qos_soup_snapshot_args_t *args);
qos_status_t qos_sys_soup_rollback(qos_soup_rollback_args_t *args);

qos_status_t qos_sys_cell_create(qos_cell_create_args_t *args);
qos_status_t qos_sys_cell_set_state(qos_cell_set_state_args_t *args);
qos_status_t qos_sys_cell_get_info(qos_cell_get_info_args_t *args);

qos_status_t qos_sys_cap_delegate(qos_cap_delegate_args_t *args);
qos_status_t qos_sys_cap_revoke(qos_cap_revoke_args_t *args);

qos_status_t qos_sys_soup_create(qos_soup_create_args_t *args);
qos_status_t qos_sys_soup_insert(qos_soup_insert_args_t *args);
qos_status_t qos_sys_soup_update(qos_soup_update_args_t *args);
qos_status_t qos_sys_soup_get(qos_soup_get_args_t *args);
qos_status_t qos_sys_soup_delete(qos_soup_delete_args_t *args);
qos_status_t qos_sys_soup_get_info(qos_soup_get_info_args_t *args);
qos_status_t qos_sys_soup_query(qos_soup_query_args_t *args);

qos_status_t qos_sys_audit_stream_create(qos_audit_create_args_t *args);
qos_status_t qos_sys_audit_append(qos_audit_append_args_t *args);
qos_status_t qos_sys_audit_read(qos_audit_read_args_t *args);
qos_status_t qos_sys_audit_get_info(qos_audit_get_info_args_t *args);

qos_status_t qos_sys_proc_create(qos_proc_create_args_t *args);
qos_status_t qos_sys_proc_destroy(qos_cap_t proc_cap);
qos_status_t qos_sys_proc_get_info(qos_proc_get_info_args_t *args);
qos_status_t qos_sys_proc_set_state(qos_proc_set_state_args_t *args);

#endif
