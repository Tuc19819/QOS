/*
 * audit_test.c — Host-compiled tests for capability attenuation, revocation,
 *                object deallocation, and the audit stream.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/time.c"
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

static void
reset_all(void)
{
    qos_object_table_init();
    qos_cap_table_init();
    qos_audit_table_init();
}

/* ---- Capability attenuation tests -------------------------------------- */

static void
test_cap_attenuate_basic(void)
{
    printf("--- test_cap_attenuate_basic\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t full_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id,
                  QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_OWN,
                  &full_cap);

    qos_cap_t read_only;
    qos_status_t s = qos_cap_attenuate(full_cap, QOS_RIGHT_READ, &read_only);
    CHECK(s == QOS_OK, "attenuate to read-only succeeds");
    CHECK(read_only != 0, "attenuated cap is non-zero");
    CHECK(read_only != full_cap, "attenuated cap is a new token");

    qos_kernel_cap_entry_t *entry;
    qos_cap_lookup(read_only, &entry);
    CHECK(entry->info.rights == QOS_RIGHT_READ, "attenuated cap has only READ");
    CHECK(entry->info.target_id == obj_id, "attenuated cap targets same object");
}

static void
test_cap_attenuate_subset(void)
{
    printf("--- test_cap_attenuate_subset\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);
    qos_cap_t cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id,
                  QOS_RIGHT_READ | QOS_RIGHT_WRITE, &cap);

    /* Cannot attenuate to rights not in the source. */
    qos_cap_t out;
    qos_status_t s = qos_cap_attenuate(cap,
                                        QOS_RIGHT_READ | QOS_RIGHT_OWN, &out);
    CHECK(s == QOS_ERR_NO_RIGHTS, "attenuate with extra rights fails");

    /* Exact same rights is allowed. */
    s = qos_cap_attenuate(cap, QOS_RIGHT_READ | QOS_RIGHT_WRITE, &out);
    CHECK(s == QOS_OK, "attenuate to same rights succeeds");

    /* Single right subset. */
    s = qos_cap_attenuate(cap, QOS_RIGHT_WRITE, &out);
    CHECK(s == QOS_OK, "attenuate to write-only succeeds");

    qos_kernel_cap_entry_t *e;
    qos_cap_lookup(out, &e);
    CHECK(e->info.rights == QOS_RIGHT_WRITE, "write-only cap correct");
}

static void
test_cap_attenuate_empty_rights(void)
{
    printf("--- test_cap_attenuate_empty_rights\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);
    qos_cap_t cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_READ | QOS_RIGHT_OWN, &cap);

    qos_cap_t out;
    qos_status_t s = qos_cap_attenuate(cap, 0, &out);
    CHECK(s == QOS_ERR_BAD_STATE, "attenuate to empty rights fails");
}

static void
test_cap_attenuate_chain(void)
{
    printf("--- test_cap_attenuate_chain\n");
    reset_all();

    /* You can attenuate an already-attenuated cap. */
    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_CELL, 0, &obj_id);
    qos_cap_t full;
    qos_cap_alloc(QOS_OBJECT_CELL, obj_id,
                  QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_CONFIGURE |
                  QOS_RIGHT_OWN, &full);

    qos_cap_t mid;
    qos_cap_attenuate(full, QOS_RIGHT_READ | QOS_RIGHT_WRITE, &mid);

    qos_cap_t narrow;
    qos_status_t s = qos_cap_attenuate(mid, QOS_RIGHT_READ, &narrow);
    CHECK(s == QOS_OK, "chain attenuation succeeds");

    qos_kernel_cap_entry_t *e;
    qos_cap_lookup(narrow, &e);
    CHECK(e->info.rights == QOS_RIGHT_READ, "chain-attenuated cap is read-only");

    /* Cannot widen from the narrow cap. */
    qos_cap_t wider;
    s = qos_cap_attenuate(narrow, QOS_RIGHT_READ | QOS_RIGHT_WRITE, &wider);
    CHECK(s == QOS_ERR_NO_RIGHTS, "cannot widen from narrow cap");
}

/* ---- Capability revocation tests --------------------------------------- */

static void
test_cap_revoke_basic(void)
{
    printf("--- test_cap_revoke_basic\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t own_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id,
                  QOS_RIGHT_READ | QOS_RIGHT_WRITE | QOS_RIGHT_OWN, &own_cap);

    qos_cap_t delegate;
    qos_cap_attenuate(own_cap, QOS_RIGHT_READ, &delegate);

    /* Revoke the delegated cap using the OWN cap as authority. */
    qos_status_t s = qos_cap_revoke(own_cap, delegate);
    CHECK(s == QOS_OK, "revoke delegated cap succeeds");

    /* Subsequent lookup returns INVALID_CAP. */
    qos_kernel_cap_entry_t *e;
    qos_cap_lookup(delegate, &e);
    CHECK(e->revocation_state != 0, "revoked cap has non-zero revocation_state");
}

static void
test_cap_revoke_self(void)
{
    printf("--- test_cap_revoke_self\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t own_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_OWN, &own_cap);

    qos_status_t s = qos_cap_revoke(own_cap, own_cap);
    CHECK(s == QOS_OK, "self-revocation succeeds");

    qos_kernel_cap_entry_t *e;
    qos_cap_lookup(own_cap, &e);
    CHECK(e->revocation_state != 0, "self-revoked cap is marked revoked");
}

static void
test_cap_revoke_no_own_right(void)
{
    printf("--- test_cap_revoke_no_own_right\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t read_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_READ, &read_cap);

    qos_cap_t other;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_WRITE, &other);

    qos_status_t s = qos_cap_revoke(read_cap, other);
    CHECK(s == QOS_ERR_NO_RIGHTS, "revoke without OWN fails");
}

static void
test_cap_revoke_wrong_object(void)
{
    printf("--- test_cap_revoke_wrong_object\n");
    reset_all();

    qos_object_id_t obj_a, obj_b;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_a);
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_b);

    qos_cap_t own_a;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_a, QOS_RIGHT_OWN, &own_a);

    qos_cap_t cap_b;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_b, QOS_RIGHT_READ, &cap_b);

    /* own_a has OWN but for a different object than cap_b. */
    qos_status_t s = qos_cap_revoke(own_a, cap_b);
    CHECK(s == QOS_ERR_NO_RIGHTS, "revoke across different objects fails");
}

static void
test_cap_revoke_double(void)
{
    printf("--- test_cap_revoke_double\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t own_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_OWN, &own_cap);

    qos_cap_t delegate;
    qos_cap_attenuate(own_cap, 0 /* invalid — need at least 1 right */,
                      &delegate);  /* intentionally fails */
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_READ, &delegate);

    qos_cap_revoke(own_cap, delegate);
    qos_status_t s = qos_cap_revoke(own_cap, delegate);
    CHECK(s == QOS_ERR_BAD_STATE, "double revoke fails");
}

static void
test_cap_attenuate_revoked_src(void)
{
    printf("--- test_cap_attenuate_revoked_src\n");
    reset_all();

    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);

    qos_cap_t own_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id,
                  QOS_RIGHT_READ | QOS_RIGHT_OWN, &own_cap);

    qos_cap_revoke(own_cap, own_cap);

    qos_cap_t out;
    qos_status_t s = qos_cap_attenuate(own_cap, QOS_RIGHT_READ, &out);
    CHECK(s == QOS_ERR_INVALID_CAP, "attenuate from revoked cap fails");
}

/* ---- Object deallocation tests ----------------------------------------- */

static void
test_object_dealloc_basic(void)
{
    printf("--- test_object_dealloc_basic\n");
    reset_all();

    qos_object_id_t id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &id);

    qos_kernel_object_t *obj;
    qos_status_t s = qos_object_lookup(id, &obj);
    CHECK(s == QOS_OK, "lookup before dealloc succeeds");

    s = qos_object_dealloc(id);
    CHECK(s == QOS_OK, "dealloc succeeds");

    s = qos_object_lookup(id, &obj);
    CHECK(s == QOS_ERR_NOT_FOUND, "lookup after dealloc fails");
}

static void
test_object_dealloc_reuse(void)
{
    printf("--- test_object_dealloc_reuse\n");
    reset_all();

    qos_object_id_t id1, id2, id3;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &id1);
    qos_object_alloc(QOS_OBJECT_PORT, 0, &id2);

    /* Dealloc id1 — it should be reused. */
    qos_object_dealloc(id1);

    qos_object_alloc(QOS_OBJECT_CELL, 0, &id3);
    CHECK(id3 == id1, "deallocated slot is reused");

    qos_kernel_object_t *obj;
    qos_object_lookup(id3, &obj);
    CHECK(obj->info.type == QOS_OBJECT_CELL, "reused slot has new type");
}

static void
test_object_dealloc_double(void)
{
    printf("--- test_object_dealloc_double\n");
    reset_all();

    qos_object_id_t id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &id);
    qos_object_dealloc(id);

    qos_status_t s = qos_object_dealloc(id);
    CHECK(s == QOS_ERR_BAD_STATE, "double dealloc fails");
}

/* ---- Audit stream tests ------------------------------------------------- */

static void
test_audit_create_destroy(void)
{
    printf("--- test_audit_create_destroy\n");
    reset_all();

    qos_cap_t    cap;
    qos_status_t s = qos_audit_stream_create("test-audit", &cap);
    CHECK(s == QOS_OK, "create audit stream succeeds");
    CHECK(cap != 0, "cap is non-zero");

    qos_audit_stream_state_t info;
    s = qos_audit_get_info(cap, &info);
    CHECK(s == QOS_OK, "get_info succeeds");
    CHECK(info.state == QOS_AUDIT_STATE_ALIVE, "stream is ALIVE");
    CHECK(info.total_appended == 0, "no events initially");
    CHECK(info.buffered == 0, "nothing buffered initially");
    CHECK(info.name[0] == 't', "name starts with 't'");

    s = qos_audit_stream_destroy(cap);
    CHECK(s == QOS_OK, "destroy succeeds");
}

static void
test_audit_append_read(void)
{
    printf("--- test_audit_append_read\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("events", &cap);

    qos_status_t s = qos_audit_append(cap,
        QOS_AUDIT_EVENT_SOUP_INSERT, 100, 200, 0xAA, 0xBB);
    CHECK(s == QOS_OK, "append event succeeds");

    qos_audit_stream_state_t info;
    qos_audit_get_info(cap, &info);
    CHECK(info.total_appended == 1, "total_appended is 1");
    CHECK(info.buffered == 1, "buffered is 1");

    qos_audit_event_t events[4];
    uint32_t          count;
    s = qos_audit_read(cap, 0, events, 4, &count);
    CHECK(s == QOS_OK, "read succeeds");
    CHECK(count == 1, "read returns 1 event");
    CHECK(events[0].event_type == QOS_AUDIT_EVENT_SOUP_INSERT,
          "event_type correct");
    CHECK(events[0].subject_id == 100, "subject_id correct");
    CHECK(events[0].actor_id   == 200, "actor_id correct");
    CHECK(events[0].detail_a   == 0xAA, "detail_a correct");
    CHECK(events[0].detail_b   == 0xBB, "detail_b correct");
}

static void
test_audit_append_multiple(void)
{
    printf("--- test_audit_append_multiple\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("multi", &cap);

    uint32_t i;
    for (i = 0; i < 5; i++) {
        qos_audit_append(cap, QOS_AUDIT_EVENT_GENERIC, i, 0, i * 10, 0);
    }

    qos_audit_stream_state_t info;
    qos_audit_get_info(cap, &info);
    CHECK(info.total_appended == 5, "total_appended is 5");
    CHECK(info.buffered == 5, "buffered is 5");

    /* Read all 5. */
    qos_audit_event_t events[8];
    uint32_t          count;
    qos_audit_read(cap, 0, events, 8, &count);
    CHECK(count == 5, "read returns all 5 events");
    CHECK(events[0].subject_id == 0, "event 0 is oldest");
    CHECK(events[4].subject_id == 4, "event 4 is newest");

    /* Read from offset. */
    qos_audit_read(cap, 2, events, 8, &count);
    CHECK(count == 3, "read from offset 2 returns 3 events");
    CHECK(events[0].subject_id == 2, "first event at offset 2 is correct");
}

static void
test_audit_ring_wrap(void)
{
    printf("--- test_audit_ring_wrap\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("wrap", &cap);

    /* Fill past the ring depth. */
    uint32_t i;
    for (i = 0; i < QOS_AUDIT_MAX_EVENTS + 10; i++) {
        qos_audit_append(cap, QOS_AUDIT_EVENT_GENERIC, i, 0, 0, 0);
    }

    qos_audit_stream_state_t info;
    qos_audit_get_info(cap, &info);
    CHECK(info.total_appended == QOS_AUDIT_MAX_EVENTS + 10,
          "total_appended counts all appends including overwritten");
    CHECK(info.buffered == QOS_AUDIT_MAX_EVENTS, "buffered capped at ring depth");

    /* Oldest visible event is #10 (first 10 were overwritten). */
    qos_audit_event_t events[4];
    uint32_t          count;
    qos_audit_read(cap, 0, events, 1, &count);
    CHECK(count == 1, "read from wrapped ring succeeds");
    CHECK(events[0].subject_id == 10, "oldest visible is event #10");

    /* Newest visible event is #(MAX+9). */
    qos_audit_read(cap, QOS_AUDIT_MAX_EVENTS - 1, events, 1, &count);
    CHECK(count == 1, "read last event succeeds");
    CHECK(events[0].subject_id == QOS_AUDIT_MAX_EVENTS + 9,
          "newest visible is last appended");
}

static void
test_audit_read_empty(void)
{
    printf("--- test_audit_read_empty\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("empty", &cap);

    qos_audit_event_t events[4];
    uint32_t          count = 99;
    qos_audit_read(cap, 0, events, 4, &count);
    CHECK(count == 0, "read from empty stream returns 0 events");
}

static void
test_audit_read_out_of_range(void)
{
    printf("--- test_audit_read_out_of_range\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("range", &cap);
    qos_audit_append(cap, QOS_AUDIT_EVENT_GENERIC, 1, 0, 0, 0);

    qos_audit_event_t events[4];
    uint32_t          count = 99;
    qos_audit_read(cap, 5, events, 4, &count);
    CHECK(count == 0, "read at out-of-range index returns 0");
}

static void
test_audit_limit(void)
{
    printf("--- test_audit_limit\n");
    reset_all();

    qos_cap_t    cap;
    qos_status_t s;
    int          i;

    for (i = 0; i < QOS_AUDIT_MAX_STREAMS; i++) {
        s = qos_audit_stream_create("s", &cap);
        CHECK(s == QOS_OK, "create stream within limit");
    }
    s = qos_audit_stream_create("overflow", &cap);
    CHECK(s == QOS_ERR_LIMIT, "create beyond limit fails");
}

static void
test_audit_wrong_type(void)
{
    printf("--- test_audit_wrong_type\n");
    reset_all();

    /* Use a non-audit-stream cap. */
    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);
    qos_cap_t bad_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id,
                  QOS_RIGHT_INSPECT | QOS_RIGHT_WRITE, &bad_cap);

    qos_audit_stream_state_t info;
    qos_status_t s = qos_audit_get_info(bad_cap, &info);
    CHECK(s == QOS_ERR_WRONG_TYPE, "get_info with wrong type fails");

    s = qos_audit_append(bad_cap, QOS_AUDIT_EVENT_GENERIC, 0, 0, 0, 0);
    CHECK(s == QOS_ERR_WRONG_TYPE, "append with wrong type fails");
}

static void
test_audit_internal_append(void)
{
    printf("--- test_audit_internal_append\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("internal", &cap);

    qos_audit_stream_state_t info;
    qos_audit_get_info(cap, &info);
    qos_object_id_t stream_id = info.object_id;

    /* Append via internal path (no cap required). */
    qos_audit_append_internal(stream_id, QOS_AUDIT_EVENT_CAP_REVOKE,
                               42, 7, 0xFF, 0);

    qos_audit_get_info(cap, &info);
    CHECK(info.total_appended == 1, "internal append increments total");

    qos_audit_event_t events[2];
    uint32_t          count;
    qos_audit_read(cap, 0, events, 2, &count);
    CHECK(count == 1, "internal-appended event is readable");
    CHECK(events[0].event_type == QOS_AUDIT_EVENT_CAP_REVOKE,
          "internal event type correct");
    CHECK(events[0].subject_id == 42, "internal event subject_id correct");

    /* Internal append to non-existent stream is a no-op. */
    qos_audit_append_internal(0xDEAD, QOS_AUDIT_EVENT_GENERIC, 0, 0, 0, 0);
    CHECK(1, "internal append to non-existent stream is silent");
}

static void
test_audit_double_destroy(void)
{
    printf("--- test_audit_double_destroy\n");
    reset_all();

    qos_cap_t cap;
    qos_audit_stream_create("dd", &cap);
    qos_audit_stream_destroy(cap);

    qos_status_t s = qos_audit_stream_destroy(cap);
    CHECK(s != QOS_OK, "double destroy fails");
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    /* Capability attenuation */
    test_cap_attenuate_basic();
    test_cap_attenuate_subset();
    test_cap_attenuate_empty_rights();
    test_cap_attenuate_chain();

    /* Capability revocation */
    test_cap_revoke_basic();
    test_cap_revoke_self();
    test_cap_revoke_no_own_right();
    test_cap_revoke_wrong_object();
    test_cap_revoke_double();
    test_cap_attenuate_revoked_src();

    /* Object deallocation */
    test_object_dealloc_basic();
    test_object_dealloc_reuse();
    test_object_dealloc_double();

    /* Audit stream */
    test_audit_create_destroy();
    test_audit_append_read();
    test_audit_append_multiple();
    test_audit_ring_wrap();
    test_audit_read_empty();
    test_audit_read_out_of_range();
    test_audit_limit();
    test_audit_wrong_type();
    test_audit_internal_append();
    test_audit_double_destroy();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
