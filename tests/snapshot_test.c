/*
 * snapshot_test.c — Host-compiled tests for soup snapshot/rollback.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/time.c"
#include "../kernel/src/store.c"
#include "../kernel/src/soup.c"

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

#define SCHEMA_A ((qos_schema_id_t)1)

static qos_cap_t g_store_cap = 0;
static qos_cap_t g_soup_cap  = 0;

static void
reset_all(void)
{
    qos_object_table_init();
    qos_cap_table_init();
    qos_store_table_init();
    qos_soup_table_init();

    qos_store_create("snap-store", &g_store_cap);
    qos_soup_create(g_store_cap, "snap-soup", SCHEMA_A, &g_soup_cap);
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_snapshot_empty_soup(void)
{
    printf("--- test_snapshot_empty_soup\n");
    reset_all();

    uint32_t     snap_id = 0;
    qos_status_t s;

    s = qos_soup_snapshot(g_soup_cap, &snap_id);
    CHECK(s == QOS_OK, "snapshot empty soup succeeds");
    CHECK(snap_id != 0, "snap_id is non-zero");

    /* Insert an entry after snapshot. */
    qos_object_id_t eid;
    qos_soup_insert(g_soup_cap, SCHEMA_A, "x", 1, &eid);

    uint32_t count;
    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 1, "one entry before rollback");

    /* Rollback to empty. */
    s = qos_soup_rollback(g_soup_cap, snap_id);
    CHECK(s == QOS_OK, "rollback to empty succeeds");

    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 0, "soup empty after rollback");
}

static void
test_snapshot_basic_roundtrip(void)
{
    printf("--- test_snapshot_basic_roundtrip\n");
    reset_all();

    qos_object_id_t e1, e2;
    uint32_t        snap_id;
    uint32_t        count;
    qos_status_t    s;

    /* Insert two entries. */
    qos_soup_insert(g_soup_cap, SCHEMA_A, "alpha", 5, &e1);
    qos_soup_insert(g_soup_cap, SCHEMA_A, "beta",  4, &e2);

    /* Snapshot. */
    s = qos_soup_snapshot(g_soup_cap, &snap_id);
    CHECK(s == QOS_OK, "snapshot with 2 entries succeeds");

    /* Modify after snapshot. */
    qos_soup_delete(g_soup_cap, e1);

    qos_object_id_t e3;
    qos_soup_insert(g_soup_cap, SCHEMA_A, "gamma", 5, &e3);

    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 2, "2 entries post-modification");

    /* Rollback restores original 2 entries. */
    s = qos_soup_rollback(g_soup_cap, snap_id);
    CHECK(s == QOS_OK, "rollback succeeds");

    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 2, "2 entries after rollback");

    /* Original entries should be present. */
    qos_soup_entry_t entry;
    s = qos_soup_get(g_soup_cap, e1, &entry);
    CHECK(s == QOS_OK, "e1 exists after rollback");
    CHECK(entry.payload_size == 5, "e1 payload_size correct");

    s = qos_soup_get(g_soup_cap, e2, &entry);
    CHECK(s == QOS_OK, "e2 exists after rollback");

    /* e3 (added after snapshot) should not exist. */
    s = qos_soup_get(g_soup_cap, e3, &entry);
    CHECK(s == QOS_ERR_NOT_FOUND, "e3 absent after rollback");
}

static void
test_snapshot_one_shot(void)
{
    printf("--- test_snapshot_one_shot\n");
    reset_all();

    uint32_t     snap_id;
    qos_status_t s;

    qos_object_id_t eid;
    qos_soup_insert(g_soup_cap, SCHEMA_A, "data", 4, &eid);
    qos_soup_snapshot(g_soup_cap, &snap_id);

    /* First rollback succeeds. */
    s = qos_soup_rollback(g_soup_cap, snap_id);
    CHECK(s == QOS_OK, "first rollback succeeds");

    /* Second rollback with same snap_id fails (slot released). */
    s = qos_soup_rollback(g_soup_cap, snap_id);
    CHECK(s == QOS_ERR_NOT_FOUND, "second rollback returns NOT_FOUND");
}

static void
test_snapshot_multiple(void)
{
    printf("--- test_snapshot_multiple\n");
    reset_all();

    qos_object_id_t e1, e2;
    uint32_t        snap1, snap2;
    uint32_t        count;

    qos_soup_insert(g_soup_cap, SCHEMA_A, "v1", 2, &e1);
    qos_soup_snapshot(g_soup_cap, &snap1);

    qos_soup_insert(g_soup_cap, SCHEMA_A, "v2", 2, &e2);
    qos_soup_snapshot(g_soup_cap, &snap2);

    CHECK(snap1 != snap2, "two snapshots have distinct IDs");

    /* Rollback to snap2 — should have both e1 and e2. */
    qos_soup_rollback(g_soup_cap, snap2);
    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 2, "snap2 rollback: 2 entries");

    /* snap1 is still valid; rollback to it removes e2. */
    qos_soup_rollback(g_soup_cap, snap1);
    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 1, "snap1 rollback: 1 entry");

    qos_soup_entry_t entry;
    qos_status_t s = qos_soup_get(g_soup_cap, e1, &entry);
    CHECK(s == QOS_OK, "e1 present after snap1 rollback");

    s = qos_soup_get(g_soup_cap, e2, &entry);
    CHECK(s == QOS_ERR_NOT_FOUND, "e2 absent after snap1 rollback");
}

static void
test_snapshot_bad_cap(void)
{
    printf("--- test_snapshot_bad_cap\n");
    reset_all();

    uint32_t     snap_id;
    qos_status_t s;

    s = qos_soup_snapshot(0, &snap_id);
    CHECK(s != QOS_OK, "null cap rejected");

    s = qos_soup_snapshot(9999, &snap_id);
    CHECK(s != QOS_OK, "invalid cap rejected");
}

static void
test_snapshot_null_out(void)
{
    printf("--- test_snapshot_null_out\n");
    reset_all();

    qos_status_t s = qos_soup_snapshot(g_soup_cap, NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "null out_snap_id returns BAD_STATE");
}

static void
test_rollback_wrong_snap(void)
{
    printf("--- test_rollback_wrong_snap\n");
    reset_all();

    qos_status_t s = qos_soup_rollback(g_soup_cap, 9999);
    CHECK(s == QOS_ERR_NOT_FOUND, "nonexistent snap_id returns NOT_FOUND");
}

static void
test_snapshot_pool_limit(void)
{
    printf("--- test_snapshot_pool_limit\n");
    reset_all();

    /* Fill the snapshot pool (8 slots). */
    uint32_t snap_ids[8];
    int      i;
    for (i = 0; i < 8; i++) {
        qos_status_t s = qos_soup_snapshot(g_soup_cap, &snap_ids[i]);
        CHECK(s == QOS_OK, "can take snapshot");
    }

    /* Next snapshot should fail. */
    uint32_t snap_id;
    qos_status_t s = qos_soup_snapshot(g_soup_cap, &snap_id);
    CHECK(s == QOS_ERR_LIMIT, "9th snapshot returns LIMIT");

    /* Free one slot; next snapshot should succeed. */
    qos_soup_rollback(g_soup_cap, snap_ids[0]);
    s = qos_soup_snapshot(g_soup_cap, &snap_id);
    CHECK(s == QOS_OK, "snapshot succeeds after freeing a slot");

    /* Clean up. */
    for (i = 1; i < 8; i++) {
        qos_soup_rollback(g_soup_cap, snap_ids[i]);
    }
    qos_soup_rollback(g_soup_cap, snap_id);
}

static void
test_snapshot_no_read_right(void)
{
    printf("--- test_snapshot_no_read_right\n");
    reset_all();

    /* Attenuate to INSPECT-only. */
    qos_cap_t    ro_cap;
    qos_status_t s = qos_cap_attenuate(g_soup_cap, QOS_RIGHT_INSPECT, &ro_cap);
    CHECK(s == QOS_OK, "attenuate to INSPECT succeeds");

    uint32_t snap_id;
    s = qos_soup_snapshot(ro_cap, &snap_id);
    CHECK(s == QOS_ERR_NO_RIGHTS, "snapshot without READ rejected");
}

static void
test_rollback_no_write_right(void)
{
    printf("--- test_rollback_no_write_right\n");
    reset_all();

    uint32_t snap_id;
    qos_soup_snapshot(g_soup_cap, &snap_id);

    /* Attenuate to READ-only. */
    qos_cap_t    ro_cap;
    qos_cap_attenuate(g_soup_cap, QOS_RIGHT_READ, &ro_cap);

    qos_status_t s = qos_soup_rollback(ro_cap, snap_id);
    CHECK(s == QOS_ERR_NO_RIGHTS, "rollback without WRITE rejected");

    /* Clean up the snapshot. */
    qos_soup_rollback(g_soup_cap, snap_id);
}

/* ---- main --------------------------------------------------------------- */

int
main(void)
{
    test_snapshot_empty_soup();
    test_snapshot_basic_roundtrip();
    test_snapshot_one_shot();
    test_snapshot_multiple();
    test_snapshot_bad_cap();
    test_snapshot_null_out();
    test_rollback_wrong_snap();
    test_snapshot_pool_limit();
    test_snapshot_no_read_right();
    test_rollback_no_write_right();

    printf("\n%d/%d tests passed", g_tests_passed, g_tests_run);
    if (g_tests_failed > 0) {
        printf(", %d FAILED\n", g_tests_failed);
        return 1;
    }
    printf("\n");
    return 0;
}
