#include <qos/kernel/area.h>
#include <qos/kernel/audit.h>
#include <qos/kernel/cell.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/port.h>
#include <qos/kernel/process.h>
#include <qos/kernel/sched.h>
#include <qos/kernel/thread.h>
#include <qos/kernel/soup.h>
#include <qos/kernel/store.h>
#include <qos/syscalls.h>

/* ---- Object / Capability ----------------------------------------------- */

qos_status_t
qos_sys_obj_identify(qos_cap_t object, qos_object_info_t *out_info)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_kernel_object_t *object_entry;
    qos_status_t status;

    status = qos_cap_lookup(object, &cap_entry);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_object_lookup(cap_entry->info.target_id, &object_entry);
    if (status != QOS_OK) {
        return status;
    }
    if (out_info == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    *out_info = object_entry->info;
    return QOS_OK;
}

qos_status_t
qos_sys_cap_query(qos_cap_t cap, qos_cap_info_t *out_info)
{
    qos_kernel_cap_entry_t *entry;
    qos_status_t status;

    status = qos_cap_lookup(cap, &entry);
    if (status != QOS_OK) {
        return status;
    }
    if (out_info == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    *out_info = entry->info;
    return QOS_OK;
}

qos_status_t
qos_sys_cap_delegate(qos_cap_delegate_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_cap_attenuate(args->src_cap, args->new_rights, &args->out_cap);
}

qos_status_t
qos_sys_cap_revoke(qos_cap_revoke_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_cap_revoke(args->own_cap, args->target_cap);
}

/* ---- Thread / Time ------------------------------------------------------ */

qos_status_t
qos_sys_thread_create(qos_thread_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_thread_create_user(args->proc_cap, args->name, &args->out_cap);
}

qos_status_t
qos_sys_thread_suspend(qos_cap_t thread_cap)
{
    return qos_thread_suspend(thread_cap);
}

qos_status_t
qos_sys_thread_resume(qos_cap_t thread_cap)
{
    return qos_thread_resume(thread_cap);
}

qos_status_t
qos_sys_thread_wait(qos_thread_wait_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_thread_wait_state_change(args->thread_cap, args->observed_state,
                                        &args->out_state);
}

qos_status_t
qos_sys_proc_wait(qos_proc_wait_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_process_wait_state_change(args->proc_cap, args->observed_state,
                                         &args->out_state);
}

qos_status_t
qos_sys_thread_yield(void)
{
#ifndef QOS_HOST_TEST
    qos_sched_yield();
#endif
    return QOS_OK;
}

qos_status_t
qos_sys_time_now(qos_time_ns_t *out_now)
{
    if (out_now == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    *out_now = 0;
    return QOS_OK;
}

qos_status_t
qos_sys_time_sleep(qos_time_ns_t duration_ns)
{
    (void)duration_ns;
    return QOS_OK;
}

/* ---- Port --------------------------------------------------------------- */

qos_status_t
qos_sys_port_create(qos_port_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_port_create(args->queue_depth, &args->out_port);
}

qos_status_t
qos_sys_port_send(qos_port_send_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_port_send(args->port_cap, args->header, args->descs,
                         args->ndesc, args->payload, args->payload_size);
}

qos_status_t
qos_sys_port_recv(qos_port_recv_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_port_recv(args->port_cap, args->out_header, args->out_descs,
                         args->max_descs, args->payload_buf,
                         args->payload_buf_size, args->out_payload_size);
}

qos_status_t
qos_sys_port_call(qos_port_call_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_port_call(args->port_cap, args->header, args->descs,
                         args->ndesc, args->payload, args->payload_size,
                         &args->out_reply_port_cap);
}

qos_status_t
qos_sys_port_reply(qos_port_reply_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_port_reply(args->reply_port_cap, args->header, args->descs,
                          args->ndesc, args->payload, args->payload_size);
}

/* ---- Area --------------------------------------------------------------- */

qos_status_t
qos_sys_area_create(qos_area_create_args_t *args)
{
    qos_status_t status;

    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    status = qos_area_create((size_t)(args->size / 4096),
                             (uint32_t)args->protection_flags,
                             QOS_AREA_BACKING_ANON,
                             &args->out_area);
    return status;
}

qos_status_t
qos_sys_area_map(qos_area_map_args_t *args)
{
    qos_vspace_t *vspace;
    qos_status_t  s;

    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = qos_process_get_vspace(args->proc_cap, &vspace);
    if (s != QOS_OK) {
        return s;
    }
    return qos_area_map(args->area_cap, vspace, args->hint,
                        args->map_flags, &args->out_virt);
}

qos_status_t
qos_sys_area_unmap(qos_area_unmap_args_t *args)
{
    qos_vspace_t *vspace;
    qos_status_t  s;

    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = qos_process_get_vspace(args->proc_cap, &vspace);
    if (s != QOS_OK) {
        return s;
    }
    return qos_area_unmap(args->area_cap, vspace);
}

qos_status_t
qos_sys_area_get_info(qos_area_get_info_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_area_get_info(args->area_cap, args->out);
}

/* ---- Store -------------------------------------------------------------- */

qos_status_t
qos_sys_store_create(qos_store_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_store_create(NULL, &args->out_store);
}

qos_status_t
qos_sys_soup_snapshot(qos_soup_snapshot_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_snapshot(args->soup_cap, &args->out_snap_id);
}

qos_status_t
qos_sys_soup_rollback(qos_soup_rollback_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_rollback(args->soup_cap, args->snap_id);
}

/* ---- Cell --------------------------------------------------------------- */

qos_status_t
qos_sys_cell_create(qos_cell_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_cell_create(args->parent_cap, args->name, &args->out_cap);
}

qos_status_t
qos_sys_cell_set_state(qos_cell_set_state_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_cell_set_state(args->cell_cap, args->new_state);
}

qos_status_t
qos_sys_cell_get_info(qos_cell_get_info_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_cell_get_info(args->cell_cap, args->out);
}

/* ---- Soup --------------------------------------------------------------- */

qos_status_t
qos_sys_soup_create(qos_soup_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_create(args->store_cap, args->name, args->schema_id,
                           &args->out_cap);
}

qos_status_t
qos_sys_soup_insert(qos_soup_insert_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_insert(args->soup_cap, args->schema_id, args->payload,
                           args->payload_size, &args->out_entry_id);
}

qos_status_t
qos_sys_soup_update(qos_soup_update_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_update(args->soup_cap, args->entry_id, args->payload,
                           args->payload_size);
}

qos_status_t
qos_sys_soup_get(qos_soup_get_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_get(args->soup_cap, args->entry_id, args->out_entry);
}

qos_status_t
qos_sys_soup_delete(qos_soup_delete_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_delete(args->soup_cap, args->entry_id);
}

qos_status_t
qos_sys_soup_get_info(qos_soup_get_info_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_get_info(args->soup_cap, args->out);
}

qos_status_t
qos_sys_soup_query(qos_soup_query_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_soup_query(args->soup_cap, args->schema_id,
                          args->out_ids, args->max_ids, &args->out_count);
}

/* ---- Audit -------------------------------------------------------------- */

qos_status_t
qos_sys_audit_stream_create(qos_audit_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_audit_stream_create(args->name, &args->out_cap);
}

qos_status_t
qos_sys_audit_append(qos_audit_append_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_audit_append(args->cap, args->event_type, args->subject_id,
                            args->actor_id, args->detail_a, args->detail_b);
}

qos_status_t
qos_sys_audit_read(qos_audit_read_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_audit_read(args->cap, args->start_index, args->out_events,
                          args->max_events, args->out_count);
}

qos_status_t
qos_sys_audit_get_info(qos_audit_get_info_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_audit_get_info(args->cap, args->out);
}

/* ---- Process ------------------------------------------------------------ */

qos_status_t
qos_sys_proc_create(qos_proc_create_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_process_create(args->cell_cap, args->name, &args->out_cap);
}

qos_status_t
qos_sys_proc_destroy(qos_cap_t proc_cap)
{
    return qos_process_destroy(proc_cap);
}

qos_status_t
qos_sys_proc_get_info(qos_proc_get_info_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_process_get_info(args->proc_cap, args->out);
}

qos_status_t
qos_sys_proc_set_state(qos_proc_set_state_args_t *args)
{
    if (args == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    return qos_process_set_state(args->proc_cap, args->new_state);
}
