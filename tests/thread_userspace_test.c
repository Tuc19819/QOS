/*
 * thread_userspace_test.c — Host-compiled tests for the userspace thread API.
 *
 * Tests qos_thread_create_user, qos_thread_destroy, qos_thread_get_info,
 * qos_thread_suspend, qos_thread_resume, and the capability auto-cascade
 * behaviour added to qos_object_dealloc.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/vmem.c"
#include "../kernel/src/cell.c"
#include "../kernel/src/process.c"

/*
 * Stub for the scheduler enqueue call used by qos_thread_ready (kernel threads
 * only).  Userspace thread tests do not exercise the scheduler run queues.
 */
#include <qos/kernel/sched.h>
void qos_sched_thread_ready(qos_sched_thread_t *t) { (void)t; }

#include "../kernel/src/thread.c"

/* ---- Test harness ------------------------------------------------------- */

static int g_tests_run    = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define CHECK(cond, msg) do {                                              \
    g_tests_run++;                                                         \
    if (cond) {                                                            \
        g_tests_passed++;                                                  \
        printf("  PASS: %s\n", msg);                                       \
    } else {                                                               \
        g_tests_failed++;                                                  \
        printf("  FAIL: %s  (line %d)\n", msg, __LINE__);                 \
    }                                                                      \
} while (0)

static void
reset_all(void)
{
    qos_object_table_init();
    qos_cap_table_init();
    qos_cell_table_init();
    qos_process_table_init();
    qos_thread_table_init();
}

/* Helper: create a process in the root cell */
static qos_cap_t
make_proc(const char *name)
{
    qos_cap_t proc_cap = 0;
    qos_process_create(qos_cell_root_cap(), name, &proc_cap);
    return proc_cap;
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_thread_create_destroy(void)
{
    printf("--- test_thread_create_destroy\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;
    qos_status_t     s;

    s = qos_thread_create_user(proc_cap, "worker", &thread_cap);
    CHECK(s == QOS_OK, "create returns OK");
    CHECK(thread_cap != 0, "out_cap is non-zero");

    s = qos_thread_get_info(thread_cap, &info);
    CHECK(s == QOS_OK, "get_info after create");
    CHECK(info.state == QOS_THREAD_STATE_CREATING, "initial state is CREATING");

    s = qos_thread_destroy(thread_cap);
    CHECK(s == QOS_OK, "destroy returns OK");
}

static void
test_thread_name(void)
{
    printf("--- test_thread_name\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;

    qos_thread_create_user(proc_cap, "my-thread", &thread_cap);
    qos_thread_get_info(thread_cap, &info);
    CHECK(strcmp(info.name, "my-thread") == 0, "name matches");
}

static void
test_thread_name_null(void)
{
    printf("--- test_thread_name_null\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;

    qos_thread_create_user(proc_cap, NULL, &thread_cap);
    qos_thread_get_info(thread_cap, &info);
    CHECK(info.name[0] == '\0', "null name stored as empty string");
}

static void
test_thread_name_max(void)
{
    printf("--- test_thread_name_max\n");
    reset_all();

    /* Build a name exactly QOS_THREAD_NAME_MAX + 1 chars long. */
    char long_name[QOS_THREAD_NAME_MAX + 2];
    int  i;
    for (i = 0; i <= QOS_THREAD_NAME_MAX; i++) {
        long_name[i] = 'a';
    }
    long_name[QOS_THREAD_NAME_MAX + 1] = '\0';

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;

    qos_thread_create_user(proc_cap, long_name, &thread_cap);
    qos_thread_get_info(thread_cap, &info);
    CHECK((int)strlen(info.name) == QOS_THREAD_NAME_MAX,
          "name truncated to QOS_THREAD_NAME_MAX");
    CHECK(info.name[QOS_THREAD_NAME_MAX] == '\0', "name is null-terminated");
}

static void
test_thread_state_creating(void)
{
    printf("--- test_thread_state_creating\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    qos_thread_get_info(thread_cap, &info);
    CHECK(info.state == QOS_THREAD_STATE_CREATING, "new thread is CREATING");
}

static void
test_thread_resume_from_creating(void)
{
    printf("--- test_thread_resume_from_creating\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;
    qos_status_t     s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    s = qos_thread_resume(thread_cap);
    CHECK(s == QOS_OK, "resume from CREATING returns OK");
    qos_thread_get_info(thread_cap, &info);
    CHECK(info.state == QOS_THREAD_STATE_RUNNABLE, "state is RUNNABLE after resume");
}

static void
test_thread_suspend_from_runnable(void)
{
    printf("--- test_thread_suspend_from_runnable\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;
    qos_status_t     s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    qos_thread_resume(thread_cap);   /* CREATING → RUNNABLE */
    s = qos_thread_suspend(thread_cap);
    CHECK(s == QOS_OK, "suspend from RUNNABLE returns OK");
    qos_thread_get_info(thread_cap, &info);
    CHECK(info.state == QOS_THREAD_STATE_SUSPENDED, "state is SUSPENDED");
}

static void
test_thread_resume_from_suspended(void)
{
    printf("--- test_thread_resume_from_suspended\n");
    reset_all();

    qos_cap_t        proc_cap   = make_proc("proc");
    qos_cap_t        thread_cap = 0;
    qos_thread_info_t info;
    qos_status_t     s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    qos_thread_resume(thread_cap);   /* CREATING → RUNNABLE */
    qos_thread_suspend(thread_cap);  /* RUNNABLE → SUSPENDED */
    s = qos_thread_resume(thread_cap);
    CHECK(s == QOS_OK, "resume from SUSPENDED returns OK");
    qos_thread_get_info(thread_cap, &info);
    CHECK(info.state == QOS_THREAD_STATE_RUNNABLE, "state is RUNNABLE after re-resume");
}

static void
test_thread_invalid_transitions(void)
{
    printf("--- test_thread_invalid_transitions\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);

    /* CREATING → SUSPENDED is invalid (must go through RUNNABLE first). */
    s = qos_thread_suspend(thread_cap);
    CHECK(s == QOS_ERR_BAD_STATE, "suspend from CREATING fails");

    /* Advance to RUNNABLE, then try double-resume. */
    qos_thread_resume(thread_cap); /* → RUNNABLE */
    s = qos_thread_resume(thread_cap);
    CHECK(s == QOS_ERR_BAD_STATE, "resume from RUNNABLE fails");
}

static void
test_thread_get_info_fields(void)
{
    printf("--- test_thread_get_info_fields\n");
    reset_all();

    qos_cap_t            proc_cap   = make_proc("myproc");
    qos_cap_t            thread_cap = 0;
    qos_thread_info_t    tinfo;
    qos_process_state_t  pinfo;

    qos_thread_create_user(proc_cap, "worker", &thread_cap);
    qos_thread_get_info(thread_cap, &tinfo);
    qos_process_get_info(proc_cap, &pinfo);

    CHECK(tinfo.proc_id == pinfo.object_id, "thread proc_id matches process object_id");
    CHECK(tinfo.object_id != 0, "thread object_id is non-zero");
    CHECK(strcmp(tinfo.name, "worker") == 0, "thread name is correct");
    CHECK(tinfo.user_launch_bound == 0, "launch is unbound initially");
}

static void
test_thread_bind_user_entry(void)
{
    printf("--- test_thread_bind_user_entry\n");
    reset_all();

    qos_cap_t proc_cap = make_proc("proc");
    qos_cap_t thread_cap = 0;
    qos_thread_user_launch_t launch;
    qos_thread_info_t info;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);
    s = qos_thread_bind_user_entry(thread_cap,
        0x400000u, 0x800000u, 0x1111u, 0x2222u, 0x1000u);
    CHECK(s == QOS_OK, "bind user entry returns OK");

    s = qos_thread_get_user_launch(thread_cap, &launch);
    CHECK(s == QOS_OK, "get_user_launch returns OK");
    CHECK(launch.rip == 0x400000u, "launch rip matches");
    CHECK(launch.rsp == 0x800000u, "launch rsp matches");
    CHECK(launch.rdi == 0x1111u, "launch arg0 matches");
    CHECK(launch.rsi == 0x2222u, "launch arg1 matches");
    CHECK(launch.cr3 == 0x1000u, "launch cr3 matches");
    CHECK(launch.rflags == 0x202u, "launch rflags initialized");

    s = qos_thread_get_info(thread_cap, &info);
    CHECK(s == QOS_OK, "get_info after bind");
    CHECK(info.user_launch_bound == 1, "launch bound is reflected in info");
}

static void
test_thread_bind_user_entry_wrong_rights(void)
{
    printf("--- test_thread_bind_user_entry_wrong_rights\n");
    reset_all();

    qos_cap_t proc_cap = make_proc("proc");
    qos_cap_t thread_cap = 0;
    qos_cap_t inspect_cap = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);
    s = qos_cap_attenuate(thread_cap, QOS_RIGHT_INSPECT, &inspect_cap);
    CHECK(s == QOS_OK, "attenuation to INSPECT-only OK");
    s = qos_thread_bind_user_entry(inspect_cap,
        0x400000u, 0x800000u, 1u, 2u, 0x1000u);
    CHECK(s == QOS_ERR_NO_RIGHTS, "bind without CONFIGURE right fails");
}

static void
test_thread_bind_user_entry_invalid_args(void)
{
    printf("--- test_thread_bind_user_entry_invalid_args\n");
    reset_all();

    qos_cap_t proc_cap = make_proc("proc");
    qos_cap_t thread_cap = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);

    s = qos_thread_bind_user_entry(thread_cap, 0, 0x800000u, 1u, 2u, 0x1000u);
    CHECK(s == QOS_ERR_BAD_STATE, "zero rip rejected");
    s = qos_thread_bind_user_entry(thread_cap, 0x400000u, 0, 1u, 2u, 0x1000u);
    CHECK(s == QOS_ERR_BAD_STATE, "zero stack rejected");
    s = qos_thread_bind_user_entry(thread_cap, 0x400000u, 0x800000u, 1u, 2u, 0);
    CHECK(s == QOS_ERR_BAD_STATE, "zero cr3 rejected");
}

static void
test_thread_get_user_launch_unbound(void)
{
    printf("--- test_thread_get_user_launch_unbound\n");
    reset_all();

    qos_cap_t proc_cap = make_proc("proc");
    qos_cap_t thread_cap = 0;
    qos_thread_user_launch_t launch;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);
    s = qos_thread_get_user_launch(thread_cap, &launch);
    CHECK(s == QOS_ERR_BAD_STATE, "get_user_launch on unbound thread fails");
}

static void
test_thread_wait_state_change(void)
{
    printf("--- test_thread_wait_state_change\n");
    reset_all();

    qos_cap_t    proc_cap = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    uint32_t     out_state;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);

    s = qos_thread_wait_state_change(thread_cap, QOS_THREAD_STATE_CREATING, &out_state);
    CHECK(s == QOS_ERR_TIMEOUT, "wait returns TIMEOUT when thread state unchanged");
    CHECK(out_state == QOS_THREAD_STATE_CREATING, "wait reports current thread state");

    qos_thread_resume(thread_cap);
    s = qos_thread_wait_state_change(thread_cap, QOS_THREAD_STATE_CREATING, &out_state);
    CHECK(s == QOS_OK, "wait returns OK after thread state change");
    CHECK(out_state == QOS_THREAD_STATE_RUNNABLE, "wait reports new thread state");
}

static void
test_thread_wait_wrong_rights(void)
{
    printf("--- test_thread_wait_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_cap_t    write_only_cap = 0;
    uint32_t     out_state;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "u", &thread_cap);
    s = qos_cap_attenuate(thread_cap, QOS_RIGHT_WRITE, &write_only_cap);
    CHECK(s == QOS_OK, "attenuation to WRITE-only OK");

    s = qos_thread_wait_state_change(write_only_cap, QOS_THREAD_STATE_CREATING, &out_state);
    CHECK(s == QOS_ERR_NO_RIGHTS, "wait without INSPECT right fails");
}

static void
test_thread_null_out_cap(void)
{
    printf("--- test_thread_null_out_cap\n");
    reset_all();

    qos_cap_t    proc_cap = make_proc("proc");
    qos_status_t s;

    s = qos_thread_create_user(proc_cap, "t", NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "null out_cap returns BAD_STATE");
}

static void
test_thread_null_cap(void)
{
    printf("--- test_thread_null_cap\n");
    reset_all();

    qos_cap_t         thread_cap = 0;
    qos_thread_info_t info;
    qos_status_t      s;

    s = qos_thread_create_user(0, "t", &thread_cap);
    CHECK(s != QOS_OK, "zero proc_cap rejected");

    s = qos_thread_get_info(0, &info);
    CHECK(s != QOS_OK, "zero thread cap for get_info rejected");
}

static void
test_thread_wrong_type(void)
{
    printf("--- test_thread_wrong_type\n");
    reset_all();

    qos_cap_t         proc_cap   = make_proc("proc");
    qos_thread_info_t info;
    qos_status_t      s;

    /* Pass a process cap where a thread cap is expected. */
    s = qos_thread_get_info(proc_cap, &info);
    CHECK(s == QOS_ERR_WRONG_TYPE, "process cap rejected as thread cap");

    /* Pass a process cap as the proc_cap for create — should succeed (it IS a proc). */
    qos_cap_t thread_cap = 0;
    s = qos_thread_create_user(proc_cap, "t", &thread_cap);
    CHECK(s == QOS_OK, "valid process cap accepted for create");
}

static void
test_thread_proc_wrong_type(void)
{
    printf("--- test_thread_proc_wrong_type\n");
    reset_all();

    /* Use the root cell cap (which is a cell cap, not a process cap). */
    qos_cap_t    cell_cap  = qos_cell_root_cap();
    qos_cap_t    thread_cap = 0;
    qos_status_t s;

    s = qos_thread_create_user(cell_cap, "t", &thread_cap);
    CHECK(s == QOS_ERR_WRONG_TYPE, "cell cap rejected as proc_cap for thread create");
}

static void
test_thread_proc_no_write_right(void)
{
    printf("--- test_thread_proc_no_write_right\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    ro_cap     = 0;
    qos_cap_t    thread_cap = 0;
    qos_status_t s;

    /* Attenuate to INSPECT-only (no WRITE). */
    s = qos_cap_attenuate(proc_cap, QOS_RIGHT_INSPECT, &ro_cap);
    CHECK(s == QOS_OK, "attenuation to INSPECT-only OK");

    s = qos_thread_create_user(ro_cap, "t", &thread_cap);
    CHECK(s == QOS_ERR_NO_RIGHTS, "INSPECT-only cap rejected for thread create");
}

static void
test_thread_process_registration(void)
{
    printf("--- test_thread_process_registration\n");
    reset_all();

    qos_cap_t           proc_cap   = make_proc("proc");
    qos_cap_t           thread_cap = 0;
    qos_process_state_t pinfo;

    qos_process_get_info(proc_cap, &pinfo);
    int count_before = (int)pinfo.thread_count;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    qos_process_get_info(proc_cap, &pinfo);
    CHECK((int)pinfo.thread_count == count_before + 1, "thread_count increments on create");

    qos_thread_destroy(thread_cap);
    qos_process_get_info(proc_cap, &pinfo);
    CHECK((int)pinfo.thread_count == count_before, "thread_count decrements on destroy");
}

static void
test_thread_multiple_in_process(void)
{
    printf("--- test_thread_multiple_in_process\n");
    reset_all();

    qos_cap_t           proc_cap = make_proc("proc");
    qos_cap_t           t1 = 0, t2 = 0, t3 = 0;
    qos_process_state_t pinfo;
    qos_status_t        s;

    s = qos_thread_create_user(proc_cap, "t1", &t1);
    CHECK(s == QOS_OK, "create thread 1");
    s = qos_thread_create_user(proc_cap, "t2", &t2);
    CHECK(s == QOS_OK, "create thread 2");
    s = qos_thread_create_user(proc_cap, "t3", &t3);
    CHECK(s == QOS_OK, "create thread 3");

    qos_process_get_info(proc_cap, &pinfo);
    CHECK(pinfo.thread_count == 3, "3 threads registered in process");

    qos_thread_destroy(t2);
    qos_process_get_info(proc_cap, &pinfo);
    CHECK(pinfo.thread_count == 2, "thread_count after destroying middle thread");
}

static void
test_thread_double_destroy(void)
{
    printf("--- test_thread_double_destroy\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    s = qos_thread_destroy(thread_cap);
    CHECK(s == QOS_OK, "first destroy OK");
    /* After destroy, cap is auto-revoked; lookup returns INVALID_CAP. */
    s = qos_thread_destroy(thread_cap);
    CHECK(s == QOS_ERR_INVALID_CAP, "second destroy returns INVALID_CAP");
}

static void
test_thread_cap_auto_cascade(void)
{
    printf("--- test_thread_cap_auto_cascade\n");
    reset_all();

    qos_cap_t              proc_cap    = make_proc("proc");
    qos_cap_t              thread_cap  = 0;
    qos_cap_t              attenuated  = 0;
    qos_kernel_cap_entry_t *entry      = NULL;
    qos_status_t           s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);

    /* Derive a read-only capability. */
    s = qos_cap_attenuate(thread_cap, QOS_RIGHT_INSPECT, &attenuated);
    CHECK(s == QOS_OK, "attenuation OK");

    /* Destroy thread — should auto-revoke both thread_cap and attenuated. */
    qos_thread_destroy(thread_cap);

    /* Both caps should now have revocation_state set. */
    s = qos_cap_lookup(thread_cap, &entry);
    CHECK(s == QOS_OK && entry->revocation_state != 0,
          "original cap auto-revoked after destroy");

    s = qos_cap_lookup(attenuated, &entry);
    CHECK(s == QOS_OK && entry->revocation_state != 0,
          "attenuated cap auto-revoked after destroy");
}

static void
test_thread_get_info_null_out(void)
{
    printf("--- test_thread_get_info_null_out\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    s = qos_thread_get_info(thread_cap, NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "null out for get_info returns BAD_STATE");
}

static void
test_thread_get_info_wrong_rights(void)
{
    printf("--- test_thread_get_info_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_cap_t    write_only = 0;
    qos_thread_info_t info;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    /* Attenuate to WRITE-only (no INSPECT). */
    qos_cap_attenuate(thread_cap, QOS_RIGHT_WRITE, &write_only);
    s = qos_thread_get_info(write_only, &info);
    CHECK(s == QOS_ERR_NO_RIGHTS, "WRITE-only cap rejected for get_info");
}

static void
test_thread_suspend_wrong_rights(void)
{
    printf("--- test_thread_suspend_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_cap_t    ro_cap     = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    qos_thread_resume(thread_cap);  /* → RUNNABLE */

    /* Attenuate to INSPECT-only (no CONFIGURE). */
    qos_cap_attenuate(thread_cap, QOS_RIGHT_INSPECT, &ro_cap);
    s = qos_thread_suspend(ro_cap);
    CHECK(s == QOS_ERR_NO_RIGHTS, "INSPECT-only cap rejected for suspend");
}

static void
test_thread_limit(void)
{
    printf("--- test_thread_limit\n");
    reset_all();

    qos_cap_t proc_cap = make_proc("proc");
    qos_cap_t thread_caps[QOS_THREAD_MAX_THREADS];
    qos_status_t s;
    int i;

    /* Fill all thread slots (process allows up to QOS_PROCESS_MAX_THREADS per
     * process, but the global pool has QOS_THREAD_MAX_THREADS).  Use multiple
     * processes to avoid hitting per-process thread limit first. */
    int created = 0;
    for (i = 0; i < QOS_THREAD_MAX_THREADS; i++) {
        s = qos_thread_create_user(proc_cap, "t", &thread_caps[i]);
        if (s != QOS_OK) {
            break;
        }
        created++;
    }
    /* Should have created at least one and hit a limit (process or pool). */
    CHECK(created > 0, "at least one thread created");

    /* The next create should fail with LIMIT or similar error. */
    qos_cap_t overflow = 0;
    s = qos_thread_create_user(proc_cap, "overflow", &overflow);
    CHECK(s != QOS_OK, "creating beyond limit fails");
}

static void
test_thread_destroy_wrong_rights(void)
{
    printf("--- test_thread_destroy_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap   = make_proc("proc");
    qos_cap_t    thread_cap = 0;
    qos_cap_t    no_destroy = 0;
    qos_status_t s;

    qos_thread_create_user(proc_cap, "t", &thread_cap);
    /* Attenuate to INSPECT-only (no DESTROY). */
    qos_cap_attenuate(thread_cap, QOS_RIGHT_INSPECT, &no_destroy);
    s = qos_thread_destroy(no_destroy);
    CHECK(s == QOS_ERR_NO_RIGHTS, "cap without DESTROY right rejected");
}

static void
test_thread_object_id_unique(void)
{
    printf("--- test_thread_object_id_unique\n");
    reset_all();

    qos_cap_t         proc_cap = make_proc("proc");
    qos_cap_t         t1 = 0, t2 = 0;
    qos_thread_info_t i1, i2;

    qos_thread_create_user(proc_cap, "t1", &t1);
    qos_thread_create_user(proc_cap, "t2", &t2);
    qos_thread_get_info(t1, &i1);
    qos_thread_get_info(t2, &i2);
    CHECK(i1.object_id != i2.object_id, "two threads have distinct object IDs");
    CHECK(i1.object_id != 0 && i2.object_id != 0, "both IDs are non-zero");
}

/* ---- main -------------------------------------------------------------- */

int
main(void)
{
    printf("=== thread_userspace_test ===\n");

    test_thread_create_destroy();
    test_thread_name();
    test_thread_name_null();
    test_thread_name_max();
    test_thread_state_creating();
    test_thread_resume_from_creating();
    test_thread_suspend_from_runnable();
    test_thread_resume_from_suspended();
    test_thread_invalid_transitions();
    test_thread_get_info_fields();
    test_thread_bind_user_entry();
    test_thread_bind_user_entry_wrong_rights();
    test_thread_bind_user_entry_invalid_args();
    test_thread_get_user_launch_unbound();
    test_thread_wait_state_change();
    test_thread_wait_wrong_rights();
    test_thread_null_out_cap();
    test_thread_null_cap();
    test_thread_wrong_type();
    test_thread_proc_wrong_type();
    test_thread_proc_no_write_right();
    test_thread_process_registration();
    test_thread_multiple_in_process();
    test_thread_double_destroy();
    test_thread_cap_auto_cascade();
    test_thread_get_info_null_out();
    test_thread_get_info_wrong_rights();
    test_thread_suspend_wrong_rights();
    test_thread_limit();
    test_thread_destroy_wrong_rights();
    test_thread_object_id_unique();

    printf("\n=== Results: %d run, %d passed, %d failed ===\n",
           g_tests_run, g_tests_passed, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
