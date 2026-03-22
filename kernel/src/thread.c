#include <stddef.h>
#include <stdint.h>

#include <qos/kernel/kstring.h>
#include <qos/kernel/object_table.h>
#include <qos/kernel/process.h>
#include <qos/kernel/thread.h>

#ifndef QOS_HOST_TEST
#include <qos/kernel/x86_64/gdt.h>
#endif

static qos_thread_t g_threads[QOS_THREAD_MAX_THREADS];

static void
qos_thread_exit_trap(void)
{
    for (;;) {
        __asm__ volatile("" : : : "memory");
    }
}

static void
qos_thread_stack_init(qos_thread_t *thread)
{
    uint64_t *sp;

    sp = (uint64_t *)(thread->stack + QOS_THREAD_STACK_SIZE);

    /*
     * Stack shape expected by qos_arch_context_switch():
     *   r15 r14 r13 r12 rbx rbp entry return_after_entry
     */
    *(--sp) = (uint64_t)(uintptr_t)qos_thread_exit_trap;
    *(--sp) = (uint64_t)(uintptr_t)thread->entry;
    *(--sp) = 0; /* rbp */
    *(--sp) = 0; /* rbx */
    *(--sp) = 0; /* r12 */
    *(--sp) = 0; /* r13 */
    *(--sp) = 0; /* r14 */
    *(--sp) = 0; /* r15 */

    qos_memset(&thread->sched.ctx, 0, sizeof(thread->sched.ctx));
    thread->sched.ctx.rsp = (uint64_t)(uintptr_t)sp;
}

void
qos_thread_table_init(void)
{
    qos_memset(g_threads, 0, sizeof(g_threads));
}

qos_status_t
qos_thread_create_kernel(qos_thread_entry_t entry, int priority_band,
    qos_thread_t **out_thread)
{
    qos_object_id_t object_id;
    qos_kernel_object_t *object;
    uint32_t i;
    qos_status_t status;

    if (entry == NULL || out_thread == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    for (i = 0; i < QOS_THREAD_MAX_THREADS; ++i) {
        if (!g_threads[i].in_use) {
            break;
        }
    }
    if (i == QOS_THREAD_MAX_THREADS) {
        return QOS_ERR_LIMIT;
    }

    status = qos_object_alloc(QOS_OBJECT_THREAD, 0, &object_id);
    if (status != QOS_OK) {
        return status;
    }
    status = qos_object_lookup(object_id, &object);
    if (status != QOS_OK) {
        return status;
    }

    qos_memset(&g_threads[i], 0, sizeof(g_threads[i]));
    g_threads[i].in_use = 1;
    g_threads[i].object_id = object_id;
    g_threads[i].entry = entry;
    g_threads[i].sched.priority_band = priority_band;
    g_threads[i].sched.state = QOS_SCHED_STATE_RUNNABLE;
    g_threads[i].sched.thread_id = object_id;
    qos_thread_stack_init(&g_threads[i]);

    object->payload = &g_threads[i];
    *out_thread = &g_threads[i];
    return QOS_OK;
}

void
qos_thread_ready(qos_thread_t *thread)
{
    if (thread == NULL) {
        return;
    }
#ifndef QOS_HOST_TEST
    qos_sched_thread_ready(&thread->sched);
#else
    (void)thread;
#endif
}

qos_thread_t *
qos_thread_from_sched(qos_sched_thread_t *sched_thread)
{
    if (sched_thread == NULL) {
        return NULL;
    }
    return (qos_thread_t *)sched_thread;
}

/* ---- Userspace thread helpers ------------------------------------------ */

static qos_status_t
thread_lookup_cap(qos_cap_t cap, qos_kernel_cap_entry_t **out_cap_entry,
                  qos_thread_t **out_thread)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_status_t            s;
    uint32_t                i;

    s = qos_cap_lookup(cap, &cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (cap_entry->info.target_type != QOS_OBJECT_THREAD) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    for (i = 0; i < QOS_THREAD_MAX_THREADS; i++) {
        if (g_threads[i].in_use &&
            g_threads[i].object_id == cap_entry->info.target_id) {
            *out_cap_entry = cap_entry;
            *out_thread    = &g_threads[i];
            return QOS_OK;
        }
    }
    return QOS_ERR_NOT_FOUND;
}

static int
thread_valid_transition(uint32_t old_state, uint32_t new_state)
{
    switch (old_state) {
    case QOS_THREAD_STATE_CREATING:
        return new_state == QOS_THREAD_STATE_RUNNABLE ||
               new_state == QOS_THREAD_STATE_DESTROYED;
    case QOS_THREAD_STATE_RUNNABLE:
        return new_state == QOS_THREAD_STATE_SUSPENDED ||
               new_state == QOS_THREAD_STATE_DESTROYED;
    case QOS_THREAD_STATE_SUSPENDED:
        return new_state == QOS_THREAD_STATE_RUNNABLE ||
               new_state == QOS_THREAD_STATE_DESTROYED;
    default:
        return 0;
    }
}

#ifndef QOS_HOST_TEST
__attribute__((noreturn)) static void
qos_x86_64_enter_user_launch(const qos_thread_user_launch_t *launch)
{
    __asm__ volatile(
        "pushq %[user_ss]\n"
        "pushq %[user_rsp]\n"
        "pushq %[user_rflags]\n"
        "pushq %[user_cs]\n"
        "pushq %[user_rip]\n"
        "movq %[user_arg0], %%rdi\n"
        "movq %[user_arg1], %%rsi\n"
        "movq %[user_cr3], %%rax\n"
        "movq %%rax, %%cr3\n"
        "iretq\n"
        :
        : [user_ss] "r" ((uint64_t)QOS_X86_64_SELECTOR_USER_DATA),
          [user_rsp] "r" (launch->rsp),
          [user_rflags] "r" (launch->rflags),
          [user_cs] "r" ((uint64_t)QOS_X86_64_SELECTOR_USER_CODE),
          [user_rip] "r" (launch->rip),
          [user_arg0] "r" (launch->rdi),
          [user_arg1] "r" (launch->rsi),
          [user_cr3] "r" (launch->cr3)
        : "rax", "rdi", "rsi", "memory");
    __builtin_unreachable();
}
#endif

/* ---- Userspace thread API ---------------------------------------------- */

qos_status_t
qos_thread_create_user(qos_cap_t proc_cap, const char *name, qos_cap_t *out_cap)
{
    qos_kernel_cap_entry_t *proc_cap_entry;
    qos_object_id_t         proc_obj_id;
    qos_object_id_t         thread_obj_id;
    qos_status_t            s;
    uint32_t                i;

    if (out_cap == NULL) {
        return QOS_ERR_BAD_STATE;
    }

    /* Validate process capability — requires WRITE right. */
    s = qos_cap_lookup(proc_cap, &proc_cap_entry);
    if (s != QOS_OK) {
        return s;
    }
    if (proc_cap_entry->info.target_type != QOS_OBJECT_PROCESS) {
        return QOS_ERR_WRONG_TYPE;
    }
    if (proc_cap_entry->revocation_state != 0) {
        return QOS_ERR_INVALID_CAP;
    }
    if (!(proc_cap_entry->info.rights & QOS_RIGHT_WRITE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    proc_obj_id = proc_cap_entry->info.target_id;

    /* Find a free thread slot. */
    for (i = 0; i < QOS_THREAD_MAX_THREADS; i++) {
        if (!g_threads[i].in_use) {
            break;
        }
    }
    if (i == QOS_THREAD_MAX_THREADS) {
        return QOS_ERR_LIMIT;
    }

    /* Allocate kernel object (parent = process). */
    s = qos_object_alloc(QOS_OBJECT_THREAD, proc_obj_id, &thread_obj_id);
    if (s != QOS_OK) {
        return s;
    }

    /* Allocate full-rights capability. */
    s = qos_cap_alloc(QOS_OBJECT_THREAD, thread_obj_id,
                      QOS_RIGHT_INSPECT | QOS_RIGHT_READ | QOS_RIGHT_WRITE |
                      QOS_RIGHT_CONFIGURE | QOS_RIGHT_DESTROY | QOS_RIGHT_OWN |
                      QOS_RIGHT_DELEGATE,
                      out_cap);
    if (s != QOS_OK) {
        qos_object_dealloc(thread_obj_id);
        return s;
    }

    /* Initialize the slot. */
    qos_memset(&g_threads[i], 0, sizeof(g_threads[i]));
    g_threads[i].in_use    = 1;
    g_threads[i].object_id = thread_obj_id;
    g_threads[i].proc_id   = proc_obj_id;
    g_threads[i].state     = QOS_THREAD_STATE_CREATING;
    g_threads[i].user_launch_bound = 0;
    qos_kstrncpy(g_threads[i].name,
                 name != NULL ? name : "",
                 QOS_THREAD_NAME_MAX + 1);

    /* Register with the owning process. */
    s = qos_process_attach_thread(proc_cap, thread_obj_id);
    if (s != QOS_OK) {
        g_threads[i].in_use = 0;
        qos_object_dealloc(thread_obj_id);
        return s;
    }

    return QOS_OK;
}

qos_status_t
qos_thread_destroy(qos_cap_t thread_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t           *thread;
    qos_status_t            s;

    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_DESTROY)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (thread->state == QOS_THREAD_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }

    /* Detach from owning process. */
    if (thread->proc_id != 0) {
        qos_process_detach_thread_by_id(thread->proc_id, thread->object_id);
    }

    /* Free kernel object slot (auto-cascades cap revocations). */
    qos_object_dealloc(thread->object_id);

    thread->state  = QOS_THREAD_STATE_DESTROYED;
    thread->in_use = 0;
    return QOS_OK;
}

qos_status_t
qos_thread_get_info(qos_cap_t thread_cap, qos_thread_info_t *out)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t           *thread;
    qos_status_t            s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    out->object_id = thread->object_id;
    out->proc_id   = thread->proc_id;
    out->state     = thread->state;
    out->user_launch_bound = thread->user_launch_bound;
    qos_kstrncpy(out->name, thread->name, QOS_THREAD_NAME_MAX + 1);
    return QOS_OK;
}

qos_status_t
qos_thread_suspend(qos_cap_t thread_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t           *thread;
    qos_status_t            s;

    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (!thread_valid_transition(thread->state, QOS_THREAD_STATE_SUSPENDED)) {
        return QOS_ERR_BAD_STATE;
    }
    thread->state = QOS_THREAD_STATE_SUSPENDED;
    return QOS_OK;
}

qos_status_t
qos_thread_resume(qos_cap_t thread_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t           *thread;
    qos_status_t            s;

    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (!thread_valid_transition(thread->state, QOS_THREAD_STATE_RUNNABLE)) {
        return QOS_ERR_BAD_STATE;
    }
    thread->state = QOS_THREAD_STATE_RUNNABLE;
    return QOS_OK;
}

qos_status_t
qos_thread_bind_user_entry(qos_cap_t  thread_cap,
    uintptr_t entry_pc,
    uintptr_t stack_top,
    uintptr_t arg0,
    uintptr_t arg1,
    uintptr_t cr3_phys)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t *thread;
    qos_status_t s;

    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (thread->proc_id == 0 || thread->state == QOS_THREAD_STATE_DESTROYED) {
        return QOS_ERR_BAD_STATE;
    }
    if (entry_pc == 0 || stack_top == 0 || cr3_phys == 0) {
        return QOS_ERR_BAD_STATE;
    }

    thread->user_launch.rip = entry_pc;
    thread->user_launch.rsp = stack_top & ~0xFULL;
    thread->user_launch.rflags = 0x202u;
    thread->user_launch.rdi = arg0;
    thread->user_launch.rsi = arg1;
    thread->user_launch.cr3 = cr3_phys;
    thread->user_launch_bound = 1;
    return QOS_OK;
}

qos_status_t
qos_thread_get_user_launch(qos_cap_t thread_cap, qos_thread_user_launch_t *out)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t *thread;
    qos_status_t s;

    if (out == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (!thread->user_launch_bound) {
        return QOS_ERR_BAD_STATE;
    }

    *out = thread->user_launch;
    return QOS_OK;
}

qos_status_t
qos_thread_wait_state_change(qos_cap_t thread_cap, uint32_t observed_state,
    uint32_t *out_state)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t *thread;
    qos_status_t s;

    if (out_state == NULL) {
        return QOS_ERR_BAD_STATE;
    }
    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_INSPECT)) {
        return QOS_ERR_NO_RIGHTS;
    }

    *out_state = thread->state;
    if (thread->state == observed_state) {
        return QOS_ERR_TIMEOUT;
    }
    return QOS_OK;
}

#ifndef QOS_HOST_TEST
qos_status_t
qos_thread_enter_user(qos_cap_t thread_cap)
{
    qos_kernel_cap_entry_t *cap_entry;
    qos_thread_t *thread;
    qos_status_t s;

    s = thread_lookup_cap(thread_cap, &cap_entry, &thread);
    if (s != QOS_OK) {
        return s;
    }
    if (!(cap_entry->info.rights & QOS_RIGHT_CONFIGURE)) {
        return QOS_ERR_NO_RIGHTS;
    }
    if (thread->state != QOS_THREAD_STATE_RUNNABLE || !thread->user_launch_bound) {
        return QOS_ERR_BAD_STATE;
    }

    qos_x86_64_enter_user_launch(&thread->user_launch);
}
#endif

void
qos_thread_detach_by_id(qos_object_id_t proc_id, qos_object_id_t thread_id)
{
    uint32_t i;
    for (i = 0; i < QOS_THREAD_MAX_THREADS; i++) {
        if (g_threads[i].in_use &&
            g_threads[i].proc_id   == proc_id &&
            g_threads[i].object_id == thread_id) {
            g_threads[i].state  = QOS_THREAD_STATE_DESTROYED;
            g_threads[i].in_use = 0;
            return;
        }
    }
}
