/*
 * thread_test_process_stubs.c — Minimal stubs for process.h functions
 * referenced by the userspace thread API in thread.c.
 *
 * Used only by the original thread_test (kernel thread tests) which doesn't
 * include the full process subsystem.  The userspace thread tests
 * (thread_userspace_test.c) include the full process.c directly.
 */

#include <qos/types.h>
#include <qos/kernel/process.h>

qos_status_t
qos_process_attach_thread(qos_cap_t proc_cap, qos_object_id_t thread_id)
{
    (void)proc_cap;
    (void)thread_id;
    return QOS_OK;
}

void
qos_process_detach_thread_by_id(qos_object_id_t proc_id,
                                 qos_object_id_t thread_id)
{
    (void)proc_id;
    (void)thread_id;
}
