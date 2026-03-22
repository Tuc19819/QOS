/*
 * time_test.c — Host-compiled tests for qos_time_monotonic_ns and its
 * integration with audit and soup timestamps.
 */

#include <stdio.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/time.c"
#include "../kernel/src/store.c"
#include "../kernel/src/soup.c"
#include "../kernel/src/audit.c"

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

/* ---- Tests -------------------------------------------------------------- */

static void
test_monotonic_counter(void)
{
    printf("--- test_monotonic_counter\n");

    /* Each call returns a strictly-increasing value. */
    uint64_t t0 = qos_time_monotonic_ns();
    uint64_t t1 = qos_time_monotonic_ns();
    uint64_t t2 = qos_time_monotonic_ns();

    CHECK(t1 > t0, "second call > first call");
    CHECK(t2 > t1, "third call > second call");
    CHECK(t1 == t0 + 1, "increments by exactly 1");
    CHECK(t2 == t0 + 2, "second increment also 1");
}

static void
test_soup_insert_timestamp(void)
{
    printf("--- test_soup_insert_timestamp\n");

    qos_object_table_init();
    qos_cap_table_init();
    qos_store_table_init();
    qos_soup_table_init();

    qos_cap_t       store_cap, soup_cap;
    qos_object_id_t entry_id;
    qos_soup_entry_t entry;
    qos_status_t    s;

    qos_store_create("ts-store", &store_cap);
    qos_soup_create(store_cap, "ts-soup", 1, &soup_cap);

    uint64_t before = qos_time_monotonic_ns();
    s = qos_soup_insert(soup_cap, 1, "data", 4, &entry_id);
    uint64_t after = qos_time_monotonic_ns();

    CHECK(s == QOS_OK, "insert succeeds");

    s = qos_soup_get(soup_cap, entry_id, &entry);
    CHECK(s == QOS_OK, "get succeeds");
    CHECK(entry.created_ns >= before, "created_ns >= before insert");
    CHECK(entry.created_ns < after,   "created_ns < after insert");
    CHECK(entry.updated_ns == entry.created_ns, "updated_ns == created_ns on insert");
}

static void
test_soup_update_timestamp(void)
{
    printf("--- test_soup_update_timestamp\n");

    qos_object_table_init();
    qos_cap_table_init();
    qos_store_table_init();
    qos_soup_table_init();

    qos_cap_t        store_cap, soup_cap;
    qos_object_id_t  entry_id;
    qos_soup_entry_t e1, e2;

    qos_store_create("upd-store", &store_cap);
    qos_soup_create(store_cap, "upd-soup", 1, &soup_cap);
    qos_soup_insert(soup_cap, 1, "v1", 2, &entry_id);
    qos_soup_get(soup_cap, entry_id, &e1);

    qos_soup_update(soup_cap, entry_id, "v2", 2);
    qos_soup_get(soup_cap, entry_id, &e2);

    CHECK(e2.updated_ns >= e1.updated_ns, "updated_ns advances on update");
    CHECK(e2.created_ns == e1.created_ns, "created_ns unchanged on update");
    CHECK(e2.version == 2, "version incremented");
}

static void
test_audit_timestamp(void)
{
    printf("--- test_audit_timestamp\n");

    qos_object_table_init();
    qos_cap_table_init();
    qos_audit_table_init();

    qos_cap_t          audit_cap;
    qos_audit_event_t  ev;
    uint32_t           count;
    qos_status_t       s;

    s = qos_audit_stream_create("ts-stream", &audit_cap);
    CHECK(s == QOS_OK, "stream create succeeds");

    uint64_t before = qos_time_monotonic_ns();
    qos_audit_append(audit_cap, 1, 10, 20, 0, 0);
    uint64_t after = qos_time_monotonic_ns();

    s = qos_audit_read(audit_cap, 0, &ev, 1, &count);
    CHECK(s == QOS_OK && count == 1, "read returns one event");
    CHECK(ev.timestamp_ns >= before,  "timestamp >= before append");
    CHECK(ev.timestamp_ns < after,    "timestamp < after append");
}

static void
test_two_events_ordered(void)
{
    printf("--- test_two_events_ordered\n");

    qos_object_table_init();
    qos_cap_table_init();
    qos_audit_table_init();

    qos_cap_t         audit_cap;
    qos_audit_event_t evs[2];
    uint32_t          count;

    qos_audit_stream_create("ord-stream", &audit_cap);
    qos_audit_append(audit_cap, 1, 1, 1, 0, 0);
    qos_audit_append(audit_cap, 2, 2, 2, 0, 0);

    qos_audit_read(audit_cap, 0, evs, 2, &count);
    CHECK(count == 2, "two events returned");
    CHECK(evs[1].timestamp_ns > evs[0].timestamp_ns,
          "second event has later timestamp");
}

/* ---- main --------------------------------------------------------------- */

int
main(void)
{
    test_monotonic_counter();
    test_soup_insert_timestamp();
    test_soup_update_timestamp();
    test_audit_timestamp();
    test_two_events_ordered();

    printf("\n%d/%d tests passed", g_tests_passed, g_tests_run);
    if (g_tests_failed > 0) {
        printf(", %d FAILED\n", g_tests_failed);
        return 1;
    }
    printf("\n");
    return 0;
}
