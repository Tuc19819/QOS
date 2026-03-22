#ifndef QOS_KERNEL_THREAD_H
#define QOS_KERNEL_THREAD_H

#include <qos/kernel/sched.h>

#define QOS_THREAD_MAX_THREADS  64
#define QOS_THREAD_STACK_SIZE   16384
#define QOS_THREAD_NAME_MAX     63

/* Userspace thread lifecycle states */
#define QOS_THREAD_STATE_CREATING   0u
#define QOS_THREAD_STATE_RUNNABLE   1u
#define QOS_THREAD_STATE_SUSPENDED  2u
#define QOS_THREAD_STATE_DESTROYED  3u

typedef void (*qos_thread_entry_t)(void);

typedef struct qos_thread_user_launch {
    uint64_t rip;
    uint64_t rsp;
    uint64_t rflags;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t cr3;
} qos_thread_user_launch_t;

/*
 * Public thread info returned by qos_thread_get_info().
 * proc_id == 0 for kernel threads.
 */
typedef struct qos_thread_info {
    qos_object_id_t  object_id;
    qos_object_id_t  proc_id;
    uint32_t         state;
    uint32_t         user_launch_bound;
    char             name[QOS_THREAD_NAME_MAX + 1];
} qos_thread_info_t;

typedef struct qos_thread {
    qos_sched_thread_t sched;               /* MUST be first */
    qos_object_id_t    object_id;
    qos_thread_entry_t entry;
    uint8_t            in_use;
    /* Userspace thread fields */
    qos_object_id_t    proc_id;             /* 0 for kernel threads */
    uint32_t           state;
    uint32_t           user_launch_bound;
    qos_thread_user_launch_t user_launch;
    char               name[QOS_THREAD_NAME_MAX + 1];
    uint8_t            stack[QOS_THREAD_STACK_SIZE];
} qos_thread_t;

/* ---- Kernel thread API (Codex-owned bootstrap) ------------------------- */

void         qos_thread_table_init(void);
qos_status_t qos_thread_create_kernel(qos_thread_entry_t entry,
                                       int priority_band,
                                       qos_thread_t **out_thread);
void         qos_thread_ready(qos_thread_t *thread);
qos_thread_t *qos_thread_from_sched(qos_sched_thread_t *sched_thread);

/* ---- Userspace thread API ---------------------------------------------- */

/*
 * qos_thread_create_user — create a capability-gated user thread in a process.
 *
 * proc_cap must carry QOS_RIGHT_WRITE.
 * The new thread starts in QOS_THREAD_STATE_CREATING.
 * On success, *out_cap is a full-rights capability for the thread.
 */
qos_status_t qos_thread_create_user(qos_cap_t proc_cap, const char *name,
                                     qos_cap_t *out_cap);

/*
 * qos_thread_destroy — tear down a user thread.
 *
 * Detaches from the owning process, frees the kernel object slot, and
 * auto-cascades (via qos_object_dealloc) revocation of all caps.
 * Requires QOS_RIGHT_DESTROY.
 */
qos_status_t qos_thread_destroy(qos_cap_t thread_cap);

/* Requires QOS_RIGHT_INSPECT. */
qos_status_t qos_thread_get_info(qos_cap_t thread_cap, qos_thread_info_t *out);

/*
 * qos_thread_suspend / qos_thread_resume
 *
 * RUNNABLE → SUSPENDED / SUSPENDED → RUNNABLE.
 * CREATING → RUNNABLE via resume.
 * Requires QOS_RIGHT_CONFIGURE.
 */
qos_status_t qos_thread_suspend(qos_cap_t thread_cap);
qos_status_t qos_thread_resume(qos_cap_t thread_cap);
qos_status_t qos_thread_bind_user_entry(qos_cap_t  thread_cap,
                                         uintptr_t  entry_pc,
                                         uintptr_t  stack_top,
                                         uintptr_t  arg0,
                                         uintptr_t  arg1,
                                         uintptr_t  cr3_phys);
qos_status_t qos_thread_get_user_launch(qos_cap_t thread_cap,
                                         qos_thread_user_launch_t *out);
qos_status_t qos_thread_wait_state_change(qos_cap_t thread_cap,
                                           uint32_t observed_state,
                                           uint32_t *out_state);

#ifndef QOS_HOST_TEST
qos_status_t qos_thread_enter_user(qos_cap_t thread_cap);
#endif

/*
 * qos_thread_detach_by_id — called by process teardown to free all threads
 * owned by a process without a capability.
 */
void qos_thread_detach_by_id(qos_object_id_t proc_id,
                              qos_object_id_t thread_id);

#endif
