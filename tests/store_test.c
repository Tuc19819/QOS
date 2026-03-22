/*
 * store_test.c — Host-compiled tests for the store object.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/store.c"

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
    qos_store_table_init();
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_store_create_destroy(void)
{
    printf("--- test_store_create_destroy\n");
    reset_all();

    qos_cap_t    cap;
    qos_status_t s;

    s = qos_store_create("mystore", &cap);
    CHECK(s == QOS_OK, "create store succeeds");
    CHECK(cap != 0, "cap is non-zero");

    qos_store_state_t info;
    s = qos_store_get_info(cap, &info);
    CHECK(s == QOS_OK, "get_info succeeds");
    CHECK(info.state == QOS_STORE_STATE_ALIVE, "store is ALIVE");
    CHECK(info.soup_count == 0, "no soups initially");

    s = qos_store_destroy(cap);
    CHECK(s == QOS_OK, "destroy empty store succeeds");
}

static void
test_store_name(void)
{
    printf("--- test_store_name\n");
    reset_all();

    qos_cap_t cap;
    qos_store_create("test-store", &cap);

    qos_store_state_t info;
    qos_store_get_info(cap, &info);
    CHECK(info.name[0] == 't', "name starts with 't'");
    CHECK(info.name[4] == '-', "name has hyphen at [4]");
    CHECK(info.name[9] == 'e', "name ends with 'e'");
}

static void
test_store_null_cap(void)
{
    printf("--- test_store_null_cap\n");
    reset_all();

    qos_status_t s = qos_store_create("x", NULL);
    CHECK(s != QOS_OK, "create with NULL out_cap fails");
}

static void
test_store_limit(void)
{
    printf("--- test_store_limit\n");
    reset_all();

    qos_cap_t    cap;
    qos_status_t s;
    int          i;

    for (i = 0; i < QOS_STORE_MAX_STORES; i++) {
        s = qos_store_create("store", &cap);
        CHECK(s == QOS_OK, "create store within limit succeeds");
    }

    s = qos_store_create("overflow", &cap);
    CHECK(s == QOS_ERR_LIMIT, "create beyond limit fails with ERR_LIMIT");
}

static void
test_store_double_destroy(void)
{
    printf("--- test_store_double_destroy\n");
    reset_all();

    qos_cap_t cap;
    qos_store_create("ds", &cap);
    qos_store_destroy(cap);

    qos_status_t s = qos_store_destroy(cap);
    CHECK(s != QOS_OK, "double destroy fails");
}

static void
test_store_destroy_with_soups(void)
{
    printf("--- test_store_destroy_with_soups\n");
    reset_all();

    qos_cap_t store_cap;
    qos_store_create("parent", &store_cap);

    /* Manually register a fake soup to simulate non-empty store. */
    qos_object_id_t fake_soup_id = 999;
    qos_store_state_t *st;
    qos_store_lookup_cap(store_cap, &st);
    st->soup_ids[st->soup_count++] = fake_soup_id;

    qos_status_t s = qos_store_destroy(store_cap);
    CHECK(s == QOS_ERR_BAD_STATE, "destroy store with soups fails");

    /* Remove fake soup and retry. */
    st->soup_count = 0;
    s = qos_store_destroy(store_cap);
    CHECK(s == QOS_OK, "destroy store after removing soups succeeds");
}

static void
test_store_wrong_type(void)
{
    printf("--- test_store_wrong_type\n");
    reset_all();

    /* Allocate a cap for a non-store object (e.g. port type). */
    qos_object_id_t obj_id;
    qos_object_alloc(QOS_OBJECT_PORT, 0, &obj_id);
    qos_cap_t bad_cap;
    qos_cap_alloc(QOS_OBJECT_PORT, obj_id, QOS_RIGHT_INSPECT, &bad_cap);

    qos_store_state_t info;
    qos_status_t s = qos_store_get_info(bad_cap, &info);
    CHECK(s == QOS_ERR_WRONG_TYPE, "get_info with wrong type cap fails");
}

static void
test_store_invalid_cap(void)
{
    printf("--- test_store_invalid_cap\n");
    reset_all();

    qos_store_state_t info;
    qos_status_t s = qos_store_get_info(0, &info);
    CHECK(s != QOS_OK, "get_info with zero cap fails");

    s = qos_store_get_info(0xDEADBEEFUL, &info);
    CHECK(s != QOS_OK, "get_info with invalid cap fails");
}

static void
test_store_register_unregister_soup(void)
{
    printf("--- test_store_register_unregister_soup\n");
    reset_all();

    qos_cap_t store_cap;
    qos_store_create("reg-test", &store_cap);

    /* Register two fake soup IDs. */
    qos_status_t s;
    s = qos_store_register_soup(store_cap, 10);
    CHECK(s == QOS_OK, "register soup 10 succeeds");
    s = qos_store_register_soup(store_cap, 20);
    CHECK(s == QOS_OK, "register soup 20 succeeds");

    qos_store_state_t info;
    qos_store_get_info(store_cap, &info);
    CHECK(info.soup_count == 2, "soup_count is 2 after two registrations");

    /* Unregister by store object_id. */
    s = qos_store_unregister_soup_by_id(info.object_id, 10);
    CHECK(s == QOS_OK, "unregister soup 10 succeeds");

    qos_store_get_info(store_cap, &info);
    CHECK(info.soup_count == 1, "soup_count is 1 after unregister");

    /* Unregistering non-existent soup fails. */
    s = qos_store_unregister_soup_by_id(info.object_id, 999);
    CHECK(s == QOS_ERR_NOT_FOUND, "unregister non-existent soup fails");
}

static void
test_store_register_limit(void)
{
    printf("--- test_store_register_limit\n");
    reset_all();

    qos_cap_t store_cap;
    qos_store_create("soup-limit", &store_cap);

    qos_status_t s;
    uint32_t     i;

    for (i = 1; i <= QOS_STORE_MAX_SOUPS; i++) {
        s = qos_store_register_soup(store_cap, (qos_object_id_t)i);
        CHECK(s == QOS_OK, "register soup within limit");
    }

    s = qos_store_register_soup(store_cap, QOS_STORE_MAX_SOUPS + 1);
    CHECK(s == QOS_ERR_LIMIT, "register beyond max soups fails");
}

static void
test_store_null_info_out(void)
{
    printf("--- test_store_null_info_out\n");
    reset_all();

    qos_cap_t cap;
    qos_store_create("nulltest", &cap);

    qos_status_t s = qos_store_get_info(cap, NULL);
    CHECK(s != QOS_OK, "get_info with NULL out fails");
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    test_store_create_destroy();
    test_store_name();
    test_store_null_cap();
    test_store_limit();
    test_store_double_destroy();
    test_store_destroy_with_soups();
    test_store_wrong_type();
    test_store_invalid_cap();
    test_store_register_unregister_soup();
    test_store_register_limit();
    test_store_null_info_out();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
