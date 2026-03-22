/*
 * cell_test.c — Host-compiled tests for the cell lifecycle.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/cell.c"

/* ---- Helpers ------------------------------------------------------------ */

static int g_tests_run    = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define CHECK(cond, msg) do {                                          \
    g_tests_run++;                                                     \
    if (cond) {                                                        \
        g_tests_passed++;                                              \
        printf("  PASS: %s\n", msg);                                   \
    } else {                                                           \
        g_tests_failed++;                                              \
        printf("  FAIL: %s  (line %d)\n", msg, __LINE__);             \
    }                                                                  \
} while (0)

static void
reset_all(void)
{
    qos_object_table_init();
    qos_cap_table_init();
    qos_cell_table_init();
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_root_cell(void)
{
    printf("--- test_root_cell\n");
    reset_all();

    qos_cap_t root = qos_cell_root_cap();
    CHECK(root != 0, "root cell cap is valid");

    qos_cell_state_t info;
    qos_status_t s = qos_cell_get_info(root, &info);
    CHECK(s == QOS_OK, "get_info on root cell succeeds");
    CHECK(info.state == QOS_CELL_STATE_ALIVE, "root cell is ALIVE");
    CHECK(info.parent_cell_id == 0, "root cell has no parent");
    CHECK(info.process_count == 0, "root cell has no processes initially");

    /* Name should be "root". */
    CHECK(info.name[0] == 'r', "root cell name starts with 'r'");
}

static void
test_create_child(void)
{
    printf("--- test_create_child\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_status_t s  = qos_cell_create(root, "web-frontend", &child);
    CHECK(s == QOS_OK, "create child cell succeeds");
    CHECK(child != 0, "child cap is non-zero");
    CHECK(child != root, "child cap differs from parent cap");

    qos_cell_state_t info;
    qos_cell_get_info(child, &info);
    CHECK(info.state == QOS_CELL_STATE_CREATING, "child starts in CREATING state");
    CHECK(info.parent_cell_id != 0, "child has a non-zero parent_cell_id");

    /* Name check. */
    int name_ok = (info.name[0] == 'w' && info.name[1] == 'e');
    CHECK(name_ok, "child cell name set correctly");
}

static void
test_state_transitions(void)
{
    printf("--- test_state_transitions\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_cell_create(root, "svc", &child);

    /* CREATING → ALIVE */
    qos_status_t s = qos_cell_set_state(child, QOS_CELL_STATE_ALIVE);
    CHECK(s == QOS_OK, "CREATING -> ALIVE allowed");

    qos_cell_state_t info;
    qos_cell_get_info(child, &info);
    CHECK(info.state == QOS_CELL_STATE_ALIVE, "state is now ALIVE");

    /* ALIVE → FROZEN */
    s = qos_cell_set_state(child, QOS_CELL_STATE_FROZEN);
    CHECK(s == QOS_OK, "ALIVE -> FROZEN allowed");

    /* FROZEN → ALIVE */
    s = qos_cell_set_state(child, QOS_CELL_STATE_ALIVE);
    CHECK(s == QOS_OK, "FROZEN -> ALIVE allowed");

    /* ALIVE → STOPPING */
    s = qos_cell_set_state(child, QOS_CELL_STATE_STOPPING);
    CHECK(s == QOS_OK, "ALIVE -> STOPPING allowed");

    /* STOPPING → DESTROYED */
    s = qos_cell_set_state(child, QOS_CELL_STATE_DESTROYED);
    CHECK(s == QOS_OK, "STOPPING -> DESTROYED allowed");
}

static void
test_invalid_transitions(void)
{
    printf("--- test_invalid_transitions\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_cell_create(root, "test", &child);

    /* CREATING → STOPPING is invalid. */
    qos_status_t s = qos_cell_set_state(child, QOS_CELL_STATE_STOPPING);
    CHECK(s == QOS_ERR_BAD_STATE, "CREATING -> STOPPING rejected");

    /* CREATING → DESTROYED is invalid. */
    s = qos_cell_set_state(child, QOS_CELL_STATE_DESTROYED);
    CHECK(s == QOS_ERR_BAD_STATE, "CREATING -> DESTROYED rejected");

    /* Move to ALIVE then try to go to DESTROYED directly. */
    qos_cell_set_state(child, QOS_CELL_STATE_ALIVE);
    s = qos_cell_set_state(child, QOS_CELL_STATE_DESTROYED);
    CHECK(s == QOS_ERR_BAD_STATE, "ALIVE -> DESTROYED rejected");
}

static void
test_attach_detach_process(void)
{
    printf("--- test_attach_detach_process\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_cell_create(root, "worker", &child);
    qos_cell_set_state(child, QOS_CELL_STATE_ALIVE);

    qos_status_t s = qos_cell_attach_process(child, 101);
    CHECK(s == QOS_OK, "attach process 101 succeeds");

    s = qos_cell_attach_process(child, 202);
    CHECK(s == QOS_OK, "attach process 202 succeeds");

    qos_cell_state_t info;
    qos_cell_get_info(child, &info);
    CHECK(info.process_count == 2, "process_count is 2");

    s = qos_cell_detach_process(child, 101);
    CHECK(s == QOS_OK, "detach process 101 succeeds");

    qos_cell_get_info(child, &info);
    CHECK(info.process_count == 1, "process_count is 1 after detach");
    CHECK(info.process_ids[0] == 202, "remaining process is 202");

    s = qos_cell_detach_process(child, 999);
    CHECK(s == QOS_ERR_NOT_FOUND, "detach non-existent process fails");
}

static void
test_max_processes(void)
{
    printf("--- test_max_processes\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_cell_create(root, "heavy", &child);
    qos_cell_set_state(child, QOS_CELL_STATE_ALIVE);

    uint32_t i;
    for (i = 0; i < QOS_CELL_MAX_PROCESSES; i++) {
        CHECK(qos_cell_attach_process(child, (qos_object_id_t)(i + 1)) == QOS_OK,
              "attach up to max succeeds");
    }

    qos_status_t s = qos_cell_attach_process(child, QOS_CELL_MAX_PROCESSES + 1);
    CHECK(s == QOS_ERR_LIMIT, "attach beyond max fails");
}

static void
test_destroy(void)
{
    printf("--- test_destroy\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_cell_create(root, "temp", &child);

    qos_status_t s = qos_cell_destroy(child);
    CHECK(s == QOS_OK, "destroy CREATING cell succeeds");

    /* Second destroy should fail. */
    s = qos_cell_destroy(child);
    CHECK(s != QOS_OK, "double destroy fails");
}

static void
test_wrong_type(void)
{
    printf("--- test_wrong_type\n");
    reset_all();

    /* Try cell operations on a non-cell cap (just use cap 0 as a dummy). */
    qos_cell_state_t info;
    qos_status_t s = qos_cell_get_info(0, &info);
    CHECK(s != QOS_OK, "cell_get_info on invalid cap fails");
}

static void
test_null_name(void)
{
    printf("--- test_null_name\n");
    reset_all();

    qos_cap_t root  = qos_cell_root_cap();
    qos_cap_t child = 0;
    qos_status_t s  = qos_cell_create(root, NULL, &child);
    CHECK(s == QOS_OK, "create cell with NULL name succeeds");

    qos_cell_state_t info;
    qos_cell_get_info(child, &info);
    CHECK(info.name[0] == '\0', "name is empty string for NULL input");
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    printf("=== cell_test ===\n");

    test_root_cell();
    test_create_child();
    test_state_transitions();
    test_invalid_transitions();
    test_attach_detach_process();
    test_max_processes();
    test_destroy();
    test_wrong_type();
    test_null_name();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed == 0 ? 0 : 1;
}
