/*
 * process_test.c — Host-compiled tests for the process object.
 *
 * Also exercises the qos_cell_detach_process_by_id addition (implicitly
 * tested via qos_process_destroy deregistering from the cell).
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
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_process_create_destroy(void)
{
    printf("--- test_process_create_destroy\n");
    reset_all();

    qos_cap_t            cell_cap = qos_cell_root_cap();
    qos_cap_t            proc_cap = 0;
    qos_process_state_t  info;
    qos_cell_state_t     cell_info;
    qos_status_t         s;

    s = qos_process_create(cell_cap, "init", &proc_cap);
    CHECK(s == QOS_OK, "process_create returns OK");
    CHECK(proc_cap != 0, "cap is non-zero");

    s = qos_process_get_info(proc_cap, &info);
    CHECK(s == QOS_OK, "get_info succeeds");
    CHECK(info.state == QOS_PROCESS_STATE_CREATING, "initial state is CREATING");
    CHECK(info.thread_count == 0, "no threads initially");
    CHECK(info.cell_id != 0, "cell_id is non-zero");
    CHECK(info.object_id != 0, "object_id is non-zero");

    /* Root cell should have recorded this process. */
    s = qos_cell_get_info(cell_cap, &cell_info);
    CHECK(s == QOS_OK, "cell_get_info succeeds");
    CHECK(cell_info.process_count == 1, "cell has 1 process after create");

    s = qos_process_destroy(proc_cap);
    CHECK(s == QOS_OK, "process_destroy returns OK");

    s = qos_cell_get_info(cell_cap, &cell_info);
    CHECK(s == QOS_OK, "cell_get_info after destroy");
    CHECK(cell_info.process_count == 0, "cell has 0 processes after destroy");
}

static void
test_process_name(void)
{
    printf("--- test_process_name\n");
    reset_all();

    qos_cap_t           proc_cap;
    qos_process_state_t info;

    qos_process_create(qos_cell_root_cap(), "test-process-name", &proc_cap);
    qos_process_get_info(proc_cap, &info);
    CHECK(info.name[0] == 't', "name starts with 't'");
    CHECK(info.name[4] == '-', "name[4] is '-'");
    CHECK(info.name[6] == 'r', "name[6] is 'r'");
}

static void
test_process_name_max(void)
{
    printf("--- test_process_name_max\n");
    reset_all();

    /* Name at exactly QOS_PROCESS_NAME_MAX chars should not overflow. */
    char long_name[QOS_PROCESS_NAME_MAX + 2];
    int  i;
    for (i = 0; i < QOS_PROCESS_NAME_MAX; i++) {
        long_name[i] = 'a';
    }
    long_name[QOS_PROCESS_NAME_MAX]     = 'X'; /* would overflow */
    long_name[QOS_PROCESS_NAME_MAX + 1] = '\0';

    qos_cap_t           proc_cap;
    qos_process_state_t info;
    qos_process_create(qos_cell_root_cap(), long_name, &proc_cap);
    qos_process_get_info(proc_cap, &info);
    CHECK(info.name[QOS_PROCESS_NAME_MAX] == '\0', "name is NUL-terminated at max");
}

static void
test_process_state_transitions(void)
{
    printf("--- test_process_state_transitions\n");
    reset_all();

    qos_cap_t           proc_cap;
    qos_process_state_t info;
    qos_status_t        s;

    qos_process_create(qos_cell_root_cap(), "transitions", &proc_cap);

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_ALIVE);
    CHECK(s == QOS_OK, "CREATING -> ALIVE allowed");
    qos_process_get_info(proc_cap, &info);
    CHECK(info.state == QOS_PROCESS_STATE_ALIVE, "state is now ALIVE");

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_STOPPING);
    CHECK(s == QOS_OK, "ALIVE -> STOPPING allowed");
    qos_process_get_info(proc_cap, &info);
    CHECK(info.state == QOS_PROCESS_STATE_STOPPING, "state is STOPPING");

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_DESTROYED);
    CHECK(s == QOS_OK, "STOPPING -> DESTROYED allowed");
    qos_process_get_info(proc_cap, &info);
    CHECK(info.state == QOS_PROCESS_STATE_DESTROYED, "state is DESTROYED");
}

static void
test_process_creating_to_destroyed(void)
{
    printf("--- test_process_creating_to_destroyed\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "abort", &proc_cap);

    /* Direct CREATING -> DESTROYED is valid (aborted creation). */
    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_DESTROYED);
    CHECK(s == QOS_OK, "CREATING -> DESTROYED allowed");
}

static void
test_process_invalid_transitions(void)
{
    printf("--- test_process_invalid_transitions\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "invalid", &proc_cap);

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_STOPPING);
    CHECK(s == QOS_ERR_BAD_STATE, "CREATING -> STOPPING rejected");

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_ALIVE);
    qos_process_set_state(proc_cap, QOS_PROCESS_STATE_STOPPING);

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_ALIVE);
    CHECK(s == QOS_ERR_BAD_STATE, "STOPPING -> ALIVE rejected");

    s = qos_process_set_state(proc_cap, QOS_PROCESS_STATE_CREATING);
    CHECK(s == QOS_ERR_BAD_STATE, "STOPPING -> CREATING rejected");
}

static void
test_process_null_cap(void)
{
    printf("--- test_process_null_cap\n");
    reset_all();

    qos_status_t s = qos_process_create(qos_cell_root_cap(), "x", NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "create with NULL out_cap fails");
}

static void
test_process_wrong_type(void)
{
    printf("--- test_process_wrong_type\n");
    reset_all();

    /* Use the root cell cap as a process cap — should fail. */
    qos_cap_t           cell_cap = qos_cell_root_cap();
    qos_process_state_t info;
    qos_status_t        s;

    s = qos_process_get_info(cell_cap, &info);
    CHECK(s == QOS_ERR_WRONG_TYPE, "get_info with cell cap fails WRONG_TYPE");
}

static void
test_process_cell_wrong_rights(void)
{
    printf("--- test_process_cell_wrong_rights\n");
    reset_all();

    qos_cap_t    ro_cap;
    qos_cap_t    proc_cap;
    qos_status_t s;

    /* Attenuate root cap to READ-only — no OWN right. */
    qos_cap_attenuate(qos_cell_root_cap(), QOS_RIGHT_READ, &ro_cap);

    s = qos_process_create(ro_cap, "x", &proc_cap);
    CHECK(s == QOS_ERR_NO_RIGHTS, "create with read-only cell cap fails");
}

static void
test_process_limit(void)
{
    printf("--- test_process_limit\n");
    reset_all();

    qos_cap_t    cell_cap = qos_cell_root_cap();
    qos_cap_t    cap;
    qos_status_t s;
    int          i;

    for (i = 0; i < QOS_PROCESS_MAX_PROCESSES; i++) {
        s = qos_process_create(cell_cap, "p", &cap);
        CHECK(s == QOS_OK, "create within limit succeeds");
    }

    s = qos_process_create(cell_cap, "over", &cap);
    CHECK(s != QOS_OK, "create beyond limit fails");
}

static void
test_process_double_destroy(void)
{
    printf("--- test_process_double_destroy\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "dd", &proc_cap);
    s = qos_process_destroy(proc_cap);
    CHECK(s == QOS_OK, "first destroy succeeds");

    s = qos_process_destroy(proc_cap);
    CHECK(s != QOS_OK, "double destroy fails");
}

static void
test_process_attach_detach_thread(void)
{
    printf("--- test_process_attach_detach_thread\n");
    reset_all();

    qos_cap_t           proc_cap;
    qos_process_state_t info;
    qos_status_t        s;

    qos_process_create(qos_cell_root_cap(), "threads", &proc_cap);

    s = qos_process_attach_thread(proc_cap, 101);
    CHECK(s == QOS_OK, "attach thread 101 succeeds");

    s = qos_process_attach_thread(proc_cap, 202);
    CHECK(s == QOS_OK, "attach thread 202 succeeds");

    qos_process_get_info(proc_cap, &info);
    CHECK(info.thread_count == 2, "thread_count is 2");

    qos_process_get_info(proc_cap, &info);
    qos_process_detach_thread_by_id(info.object_id, 101);

    qos_process_get_info(proc_cap, &info);
    CHECK(info.thread_count == 1, "thread_count is 1 after detach");
}

static void
test_process_thread_limit(void)
{
    printf("--- test_process_thread_limit\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_status_t s;
    int          i;

    qos_process_create(qos_cell_root_cap(), "tl", &proc_cap);

    for (i = 0; i < QOS_PROCESS_MAX_THREADS; i++) {
        s = qos_process_attach_thread(proc_cap, (qos_object_id_t)(i + 1));
        CHECK(s == QOS_OK, "attach within limit");
    }

    s = qos_process_attach_thread(proc_cap, 999);
    CHECK(s == QOS_ERR_LIMIT, "attach beyond thread limit fails");
}

static void
test_process_vspace_initialized(void)
{
    printf("--- test_process_vspace_initialized\n");
    reset_all();

    qos_cap_t     proc_cap;
    qos_vspace_t *vspace;
    qos_status_t  s;

    qos_process_create(qos_cell_root_cap(), "vspace", &proc_cap);

    s = qos_process_get_vspace(proc_cap, &vspace);
    CHECK(s == QOS_OK, "get_vspace succeeds");
    CHECK(vspace != NULL, "vspace pointer is non-NULL");
    CHECK(qos_vspace_free_page_count(vspace) > 0,
          "vspace has free pages after init");
}

static void
test_process_get_vspace_wrong_rights(void)
{
    printf("--- test_process_get_vspace_wrong_rights\n");
    reset_all();

    qos_cap_t     proc_cap;
    qos_cap_t     ro_proc_cap;
    qos_vspace_t *vspace;
    qos_status_t  s;

    qos_process_create(qos_cell_root_cap(), "vs_rights", &proc_cap);
    qos_cap_attenuate(proc_cap, QOS_RIGHT_INSPECT, &ro_proc_cap);

    s = qos_process_get_vspace(ro_proc_cap, &vspace);
    CHECK(s == QOS_ERR_NO_RIGHTS, "get_vspace with inspect-only cap fails");
}

static void
test_process_set_state_wrong_rights(void)
{
    printf("--- test_process_set_state_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_cap_t    ro_proc_cap;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "sr", &proc_cap);
    qos_cap_attenuate(proc_cap, QOS_RIGHT_INSPECT, &ro_proc_cap);

    s = qos_process_set_state(ro_proc_cap, QOS_PROCESS_STATE_ALIVE);
    CHECK(s == QOS_ERR_NO_RIGHTS, "set_state without CONFIGURE fails");
}

static void
test_process_multiple_in_cell(void)
{
    printf("--- test_process_multiple_in_cell\n");
    reset_all();

    qos_cap_t        cell_cap = qos_cell_root_cap();
    qos_cap_t        p1, p2, p3;
    qos_cell_state_t cell_info;

    qos_process_create(cell_cap, "p1", &p1);
    qos_process_create(cell_cap, "p2", &p2);
    qos_process_create(cell_cap, "p3", &p3);

    qos_cell_get_info(cell_cap, &cell_info);
    CHECK(cell_info.process_count == 3, "cell has 3 processes");

    qos_process_destroy(p2);
    qos_cell_get_info(cell_cap, &cell_info);
    CHECK(cell_info.process_count == 2, "cell has 2 after destroy p2");

    qos_process_destroy(p1);
    qos_process_destroy(p3);
    qos_cell_get_info(cell_cap, &cell_info);
    CHECK(cell_info.process_count == 0, "cell has 0 after all destroyed");
}

static void
test_process_child_cell(void)
{
    printf("--- test_process_child_cell\n");
    reset_all();

    qos_cap_t           root_cap = qos_cell_root_cap();
    qos_cap_t           child_cap;
    qos_cap_t           proc_cap;
    qos_process_state_t info;
    qos_cell_state_t    child_info;
    qos_status_t        s;

    qos_cell_create(root_cap, "child", &child_cap);
    qos_cell_set_state(child_cap, QOS_CELL_STATE_ALIVE);

    s = qos_process_create(child_cap, "proc-in-child", &proc_cap);
    CHECK(s == QOS_OK, "create process in child cell succeeds");

    qos_process_get_info(proc_cap, &info);
    qos_cell_get_info(child_cap, &child_info);

    CHECK(info.cell_id == child_info.object_id, "process cell_id matches child cell");
    CHECK(child_info.process_count == 1, "child cell has 1 process");

    qos_process_destroy(proc_cap);
    qos_cell_get_info(child_cap, &child_info);
    CHECK(child_info.process_count == 0, "child cell is empty after destroy");
}

static void
test_process_null_name(void)
{
    printf("--- test_process_null_name\n");
    reset_all();

    qos_cap_t           proc_cap;
    qos_process_state_t info;

    qos_status_t s = qos_process_create(qos_cell_root_cap(), NULL, &proc_cap);
    CHECK(s == QOS_OK, "create with NULL name succeeds");

    qos_process_get_info(proc_cap, &info);
    CHECK(info.name[0] == '\0', "name is empty string for NULL input");
}

static void
test_process_wait_state_change(void)
{
    printf("--- test_process_wait_state_change\n");
    reset_all();

    qos_cap_t    proc_cap;
    uint32_t     out_state;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "wait", &proc_cap);

    s = qos_process_wait_state_change(proc_cap, QOS_PROCESS_STATE_CREATING, &out_state);
    CHECK(s == QOS_ERR_TIMEOUT, "wait returns TIMEOUT when state unchanged");
    CHECK(out_state == QOS_PROCESS_STATE_CREATING, "out_state reflects current state");

    qos_process_set_state(proc_cap, QOS_PROCESS_STATE_ALIVE);
    s = qos_process_wait_state_change(proc_cap, QOS_PROCESS_STATE_CREATING, &out_state);
    CHECK(s == QOS_OK, "wait returns OK after state change");
    CHECK(out_state == QOS_PROCESS_STATE_ALIVE, "out_state reflects new state");
}

static void
test_process_wait_wrong_rights(void)
{
    printf("--- test_process_wait_wrong_rights\n");
    reset_all();

    qos_cap_t    proc_cap;
    qos_cap_t    noinspect_cap;
    uint32_t     out_state;
    qos_status_t s;

    qos_process_create(qos_cell_root_cap(), "wait-rights", &proc_cap);
    qos_cap_attenuate(proc_cap, QOS_RIGHT_WRITE, &noinspect_cap);

    s = qos_process_wait_state_change(noinspect_cap, QOS_PROCESS_STATE_CREATING, &out_state);
    CHECK(s == QOS_ERR_NO_RIGHTS, "wait without INSPECT fails");
}

/* ---- Main -------------------------------------------------------------- */

int
main(void)
{
    printf("=== process_test ===\n");

    test_process_create_destroy();
    test_process_name();
    test_process_name_max();
    test_process_state_transitions();
    test_process_creating_to_destroyed();
    test_process_invalid_transitions();
    test_process_null_cap();
    test_process_wrong_type();
    test_process_cell_wrong_rights();
    test_process_limit();
    test_process_double_destroy();
    test_process_attach_detach_thread();
    test_process_thread_limit();
    test_process_vspace_initialized();
    test_process_get_vspace_wrong_rights();
    test_process_set_state_wrong_rights();
    test_process_multiple_in_cell();
    test_process_child_cell();
    test_process_null_name();
    test_process_wait_state_change();
    test_process_wait_wrong_rights();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed > 0 ? 1 : 0;
}
