#include <qos/kernel/cell.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/port.h>
#include <qos/kernel/syscall_dispatch.h>
#include <qos/kernel/thread.h>
#include <qos/syscall_numbers.h>
#include <qos/syscalls.h>

qos_status_t
qos_syscall_dispatch(uint64_t nr, uint64_t arg0, uint64_t arg1,
    uint64_t arg2, uint64_t arg3, uint64_t arg4, uint64_t arg5)
{
    (void)arg2;
    (void)arg3;
    (void)arg4;
    (void)arg5;

    switch (nr) {
    /* ---- Object / Capability ------------------------------------------- */
    case QOS_SYS_OBJ_IDENTIFY:
        return qos_sys_obj_identify((qos_cap_t)arg0, (qos_object_info_t *)arg1);
    case QOS_SYS_CAP_QUERY:
        return qos_sys_cap_query((qos_cap_t)arg0, (qos_cap_info_t *)arg1);
    case QOS_SYS_CAP_DELEGATE:
        return qos_sys_cap_delegate((qos_cap_delegate_args_t *)arg0);
    case QOS_SYS_CAP_REVOKE:
        return qos_sys_cap_revoke((qos_cap_revoke_args_t *)arg0);

    /* ---- Thread / Time -------------------------------------------------- */
    case QOS_SYS_THREAD_CREATE:
        return qos_sys_thread_create((qos_thread_create_args_t *)arg0);
    case QOS_SYS_THREAD_YIELD:
        return qos_sys_thread_yield();
    case QOS_SYS_THREAD_SUSPEND:
        return qos_sys_thread_suspend((qos_cap_t)arg0);
    case QOS_SYS_THREAD_RESUME:
        return qos_sys_thread_resume((qos_cap_t)arg0);
    case QOS_SYS_THREAD_WAIT:
        return qos_sys_thread_wait((qos_thread_wait_args_t *)arg0);
    case QOS_SYS_TIME_NOW:
        return qos_sys_time_now((qos_time_ns_t *)arg0);
    case QOS_SYS_TIME_SLEEP:
        return qos_sys_time_sleep((qos_time_ns_t)arg0);

    /* ---- Port ----------------------------------------------------------- */
    case QOS_SYS_PORT_CREATE:
        return qos_sys_port_create((qos_port_create_args_t *)arg0);
    case QOS_SYS_PORT_SEND:
        return qos_sys_port_send((qos_port_send_args_t *)arg0);
    case QOS_SYS_PORT_RECV:
        return qos_sys_port_recv((qos_port_recv_args_t *)arg0);
    case QOS_SYS_PORT_CALL:
        return qos_sys_port_call((qos_port_call_args_t *)arg0);
    case QOS_SYS_PORT_REPLY:
        return qos_sys_port_reply((qos_port_reply_args_t *)arg0);

    /* ---- Area ----------------------------------------------------------- */
    case QOS_SYS_AREA_CREATE:
        return qos_sys_area_create((qos_area_create_args_t *)arg0);
    case QOS_SYS_AREA_MAP:
        return qos_sys_area_map((qos_area_map_args_t *)arg0);
    case QOS_SYS_AREA_UNMAP:
        return qos_sys_area_unmap((qos_area_unmap_args_t *)arg0);

    /* ---- Store ---------------------------------------------------------- */
    case QOS_SYS_STORE_CREATE:
        return qos_sys_store_create((qos_store_create_args_t *)arg0);
    case QOS_SYS_STORE_SNAPSHOT:
        return qos_sys_soup_snapshot((qos_soup_snapshot_args_t *)arg0);
    case QOS_SYS_STORE_ROLLBACK:
        return qos_sys_soup_rollback((qos_soup_rollback_args_t *)arg0);

    /* ---- Cell ----------------------------------------------------------- */
    case QOS_SYS_CELL_CREATE:
        return qos_sys_cell_create((qos_cell_create_args_t *)arg0);
    case QOS_SYS_CELL_START:
        {
            qos_cell_set_state_args_t a;
            a.cell_cap  = (qos_cap_t)arg0;
            a.new_state = QOS_CELL_STATE_ALIVE;
            return qos_sys_cell_set_state(&a);
        }
    case QOS_SYS_CELL_STOP:
        {
            qos_cell_set_state_args_t a;
            a.cell_cap  = (qos_cap_t)arg0;
            a.new_state = QOS_CELL_STATE_STOPPING;
            return qos_sys_cell_set_state(&a);
        }
    case QOS_SYS_CELL_FREEZE:
        {
            qos_cell_set_state_args_t a;
            a.cell_cap  = (qos_cap_t)arg0;
            a.new_state = QOS_CELL_STATE_FROZEN;
            return qos_sys_cell_set_state(&a);
        }
    case QOS_SYS_CELL_THAW:
        {
            qos_cell_set_state_args_t a;
            a.cell_cap  = (qos_cap_t)arg0;
            a.new_state = QOS_CELL_STATE_ALIVE;
            return qos_sys_cell_set_state(&a);
        }

    /* ---- Soup ----------------------------------------------------------- */
    case QOS_SYS_SOUP_CREATE:
        return qos_sys_soup_create((qos_soup_create_args_t *)arg0);
    case QOS_SYS_SOUP_INSERT:
        return qos_sys_soup_insert((qos_soup_insert_args_t *)arg0);
    case QOS_SYS_SOUP_UPDATE:
        return qos_sys_soup_update((qos_soup_update_args_t *)arg0);
    case QOS_SYS_SOUP_GET:
        return qos_sys_soup_get((qos_soup_get_args_t *)arg0);
    case QOS_SYS_SOUP_DELETE:
        return qos_sys_soup_delete((qos_soup_delete_args_t *)arg0);
    case QOS_SYS_SOUP_QUERY:
        return qos_sys_soup_query((qos_soup_query_args_t *)arg0);

    /* ---- Audit ---------------------------------------------------------- */
    case QOS_SYS_AUDIT_SUBSCRIBE:
        return qos_sys_audit_stream_create((qos_audit_create_args_t *)arg0);
    case QOS_SYS_AUDIT_READ:
        return qos_sys_audit_read((qos_audit_read_args_t *)arg0);
    case QOS_SYS_AUDIT_EMIT_USER:
        return qos_sys_audit_append((qos_audit_append_args_t *)arg0);

    /* ---- Process -------------------------------------------------------- */
    case QOS_SYS_PROC_SPAWN:
        return qos_sys_proc_create((qos_proc_create_args_t *)arg0);
    case QOS_SYS_PROC_EXIT:
        return qos_sys_proc_destroy((qos_cap_t)arg0);
    case QOS_SYS_PROC_WAIT:
        return qos_sys_proc_wait((qos_proc_wait_args_t *)arg0);

    default:
        return QOS_ERR_UNSUPPORTED;
    }
}
