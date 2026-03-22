/*
 * soup_test.c — Host-compiled tests for the soup typed collection.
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

#define SCHEMA_NOTES  ((qos_schema_id_t)0x0001)
#define SCHEMA_EVENTS ((qos_schema_id_t)0x0002)

static qos_cap_t g_store_cap = 0;
static qos_cap_t g_soup_cap  = 0;

static void
reset_all(void)
{
    qos_object_table_init();
    qos_cap_table_init();
    qos_store_table_init();
    qos_soup_table_init();

    qos_store_create("test-store", &g_store_cap);
    qos_soup_create(g_store_cap, "notes", SCHEMA_NOTES, &g_soup_cap);
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_soup_create_destroy(void)
{
    printf("--- test_soup_create_destroy\n");
    reset_all();

    qos_soup_state_t info;
    qos_status_t     s;

    s = qos_soup_get_info(g_soup_cap, &info);
    CHECK(s == QOS_OK, "get_info on new soup succeeds");
    CHECK(info.state == QOS_SOUP_STATE_ALIVE, "soup is ALIVE");
    CHECK(info.entry_count == 0, "no entries initially");
    CHECK(info.schema_id == SCHEMA_NOTES, "schema_id matches");

    s = qos_soup_destroy(g_soup_cap);
    CHECK(s == QOS_OK, "destroy empty soup succeeds");
}

static void
test_soup_name(void)
{
    printf("--- test_soup_name\n");
    reset_all();

    qos_soup_state_t info;
    qos_soup_get_info(g_soup_cap, &info);
    CHECK(info.name[0] == 'n', "name starts with 'n'");
    CHECK(info.name[4] == 's', "name[4] is 's'");
}

static void
test_soup_schema(void)
{
    printf("--- test_soup_schema\n");
    reset_all();

    /* Creating a soup with a different schema. */
    qos_cap_t events_cap;
    qos_status_t s = qos_soup_create(g_store_cap, "events",
                                      SCHEMA_EVENTS, &events_cap);
    CHECK(s == QOS_OK, "create second soup succeeds");

    qos_soup_state_t info;
    qos_soup_get_info(events_cap, &info);
    CHECK(info.schema_id == SCHEMA_EVENTS, "second soup has EVENTS schema");
}

static void
test_soup_insert_get(void)
{
    printf("--- test_soup_insert_get\n");
    reset_all();

    const char      *data = "hello world";
    qos_object_id_t  entry_id;
    qos_status_t     s;

    s = qos_soup_insert(g_soup_cap, SCHEMA_NOTES,
                        data, (uint32_t)(strlen(data) + 1), &entry_id);
    CHECK(s == QOS_OK, "insert entry succeeds");
    CHECK(entry_id != 0, "entry_id is non-zero");

    qos_soup_entry_t entry;
    s = qos_soup_get(g_soup_cap, entry_id, &entry);
    CHECK(s == QOS_OK, "get entry succeeds");
    CHECK(entry.entry_id == entry_id, "entry_id matches");
    CHECK(entry.schema_id == SCHEMA_NOTES, "schema_id matches");
    CHECK(entry.version == 1, "initial version is 1");
    CHECK(entry.payload_size == (uint32_t)(strlen(data) + 1),
          "payload_size matches");
    CHECK(entry.payload[0] == 'h', "payload starts with 'h'");
}

static void
test_soup_insert_payload_truncation(void)
{
    printf("--- test_soup_insert_payload_truncation\n");
    reset_all();

    uint8_t         big[QOS_SOUP_PAYLOAD_MAX + 32];
    qos_object_id_t entry_id;
    qos_memset(big, 0xAB, sizeof(big));

    qos_status_t s = qos_soup_insert(g_soup_cap, SCHEMA_NOTES,
                                     big, (uint32_t)sizeof(big), &entry_id);
    CHECK(s == QOS_OK, "insert oversized payload succeeds (truncated)");

    qos_soup_entry_t entry;
    qos_soup_get(g_soup_cap, entry_id, &entry);
    CHECK(entry.payload_size == QOS_SOUP_PAYLOAD_MAX,
          "payload_size capped at max");
    CHECK(entry.payload[0] == 0xAB, "payload data correct after truncation");
}

static void
test_soup_update(void)
{
    printf("--- test_soup_update\n");
    reset_all();

    qos_object_id_t entry_id;
    const char     *v1 = "version-one";
    const char     *v2 = "version-two";

    qos_soup_insert(g_soup_cap, SCHEMA_NOTES,
                    v1, (uint32_t)(strlen(v1) + 1), &entry_id);

    qos_status_t s = qos_soup_update(g_soup_cap, entry_id,
                                     v2, (uint32_t)(strlen(v2) + 1));
    CHECK(s == QOS_OK, "update entry succeeds");

    qos_soup_entry_t entry;
    qos_soup_get(g_soup_cap, entry_id, &entry);
    CHECK(entry.version == 2, "version incremented to 2");
    CHECK(entry.payload[0] == 'v', "updated payload starts with 'v'");
    CHECK(entry.payload[8] == 't', "updated payload is 'version-two'");
}

static void
test_soup_delete(void)
{
    printf("--- test_soup_delete\n");
    reset_all();

    qos_object_id_t entry_id;
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "data", 5, &entry_id);

    qos_status_t s = qos_soup_delete(g_soup_cap, entry_id);
    CHECK(s == QOS_OK, "delete entry succeeds");

    qos_soup_entry_t entry;
    s = qos_soup_get(g_soup_cap, entry_id, &entry);
    CHECK(s == QOS_ERR_NOT_FOUND, "get deleted entry fails with NOT_FOUND");
}

static void
test_soup_count(void)
{
    printf("--- test_soup_count\n");
    reset_all();

    uint32_t     count;
    qos_status_t s;

    s = qos_soup_count(g_soup_cap, &count);
    CHECK(s == QOS_OK, "count on empty soup succeeds");
    CHECK(count == 0, "empty soup count is 0");

    qos_object_id_t id1, id2, id3;
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "a", 2, &id1);
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "b", 2, &id2);
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "c", 2, &id3);

    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 3, "count is 3 after three inserts");

    qos_soup_delete(g_soup_cap, id2);
    qos_soup_count(g_soup_cap, &count);
    CHECK(count == 2, "count is 2 after one delete");
}

static void
test_soup_multiple_entries(void)
{
    printf("--- test_soup_multiple_entries\n");
    reset_all();

    qos_object_id_t ids[5];
    uint32_t        i;

    for (i = 0; i < 5; i++) {
        char buf[4];
        buf[0] = (char)('A' + (int)i);
        buf[1] = '\0';
        qos_soup_insert(g_soup_cap, SCHEMA_NOTES, buf, 2, &ids[i]);
        CHECK(ids[i] != 0, "insert returns non-zero entry_id");
    }

    /* Verify all IDs are distinct. */
    uint32_t j;
    for (i = 0; i < 5; i++) {
        for (j = i + 1; j < 5; j++) {
            CHECK(ids[i] != ids[j], "entry IDs are distinct");
        }
    }

    /* Retrieve each and verify first byte. */
    for (i = 0; i < 5; i++) {
        qos_soup_entry_t entry;
        qos_soup_get(g_soup_cap, ids[i], &entry);
        CHECK(entry.payload[0] == (char)('A' + (int)i),
              "payload matches inserted data");
    }
}

static void
test_soup_entry_limit(void)
{
    printf("--- test_soup_entry_limit\n");
    reset_all();

    qos_object_id_t id;
    qos_status_t    s;
    uint32_t        i;

    for (i = 0; i < QOS_SOUP_MAX_ENTRIES; i++) {
        s = qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "x", 2, &id);
        CHECK(s == QOS_OK, "insert within limit succeeds");
    }

    s = qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "overflow", 9, &id);
    CHECK(s == QOS_ERR_LIMIT, "insert beyond entry limit fails");
}

static void
test_soup_destroy_nonempty(void)
{
    printf("--- test_soup_destroy_nonempty\n");
    reset_all();

    qos_object_id_t entry_id;
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "data", 5, &entry_id);

    qos_status_t s = qos_soup_destroy(g_soup_cap);
    CHECK(s == QOS_ERR_BAD_STATE, "destroy non-empty soup fails");

    /* Delete the entry and retry. */
    qos_soup_delete(g_soup_cap, entry_id);
    s = qos_soup_destroy(g_soup_cap);
    CHECK(s == QOS_OK, "destroy after clearing entries succeeds");
}

static void
test_soup_tags(void)
{
    printf("--- test_soup_tags\n");
    reset_all();

    qos_object_id_t id1, id2, id3;
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "note-a", 7, &id1);
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "note-b", 7, &id2);
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "note-c", 7, &id3);

    qos_status_t s;

    s = qos_soup_add_tag(g_soup_cap, id1, "important");
    CHECK(s == QOS_OK, "add tag to id1 succeeds");
    s = qos_soup_add_tag(g_soup_cap, id2, "important");
    CHECK(s == QOS_OK, "add tag to id2 succeeds");
    s = qos_soup_add_tag(g_soup_cap, id2, "urgent");
    CHECK(s == QOS_OK, "add second tag to id2 succeeds");
    s = qos_soup_add_tag(g_soup_cap, id3, "archived");
    CHECK(s == QOS_OK, "add tag to id3 succeeds");

    /* Verify tags on id2. */
    qos_soup_entry_t entry;
    qos_soup_get(g_soup_cap, id2, &entry);
    CHECK(entry.tag_count == 2, "id2 has 2 tags");

    /* Find by tag "important" — should return id1 and id2. */
    qos_object_id_t found[4];
    uint32_t        found_count;
    s = qos_soup_find_by_tag(g_soup_cap, "important",
                              found, 4, &found_count);
    CHECK(s == QOS_OK, "find_by_tag succeeds");
    CHECK(found_count == 2, "find 'important' returns 2 entries");

    /* Find by tag "urgent" — should return id2 only. */
    s = qos_soup_find_by_tag(g_soup_cap, "urgent",
                              found, 4, &found_count);
    CHECK(found_count == 1, "find 'urgent' returns 1 entry");
    CHECK(found[0] == id2, "found entry is id2");

    /* Find by non-existent tag. */
    s = qos_soup_find_by_tag(g_soup_cap, "nonexistent",
                              found, 4, &found_count);
    CHECK(found_count == 0, "find non-existent tag returns 0 entries");
}

static void
test_soup_tag_limit(void)
{
    printf("--- test_soup_tag_limit\n");
    reset_all();

    qos_object_id_t entry_id;
    qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "data", 5, &entry_id);

    qos_status_t s;
    s = qos_soup_add_tag(g_soup_cap, entry_id, "t1");
    CHECK(s == QOS_OK, "add tag 1");
    s = qos_soup_add_tag(g_soup_cap, entry_id, "t2");
    CHECK(s == QOS_OK, "add tag 2");
    s = qos_soup_add_tag(g_soup_cap, entry_id, "t3");
    CHECK(s == QOS_OK, "add tag 3");
    s = qos_soup_add_tag(g_soup_cap, entry_id, "t4");
    CHECK(s == QOS_OK, "add tag 4 (at limit)");
    s = qos_soup_add_tag(g_soup_cap, entry_id, "t5");
    CHECK(s == QOS_ERR_LIMIT, "add tag 5 (over limit) fails");
}

static void
test_soup_wrong_schema(void)
{
    printf("--- test_soup_wrong_schema\n");
    reset_all();

    qos_object_id_t entry_id;
    qos_status_t    s;

    s = qos_soup_insert(g_soup_cap, SCHEMA_EVENTS,
                        "data", 5, &entry_id);
    CHECK(s == QOS_ERR_WRONG_TYPE,
          "insert with wrong schema fails");
}

static void
test_soup_get_not_found(void)
{
    printf("--- test_soup_get_not_found\n");
    reset_all();

    qos_soup_entry_t entry;
    qos_status_t     s = qos_soup_get(g_soup_cap, 0xDEAD, &entry);
    CHECK(s == QOS_ERR_NOT_FOUND, "get non-existent entry fails");
}

static void
test_soup_store_catalog(void)
{
    printf("--- test_soup_store_catalog\n");
    reset_all();

    /* The store created in reset_all should already have one soup. */
    qos_store_state_t store_info;
    qos_store_get_info(g_store_cap, &store_info);
    CHECK(store_info.soup_count == 1, "store catalogs one soup after create");

    /* Add a second soup. */
    qos_cap_t soup2_cap;
    qos_soup_create(g_store_cap, "events", SCHEMA_EVENTS, &soup2_cap);
    qos_store_get_info(g_store_cap, &store_info);
    CHECK(store_info.soup_count == 2, "store catalogs two soups");

    /* Destroy the second soup — should unregister from store. */
    qos_soup_destroy(soup2_cap);
    qos_store_get_info(g_store_cap, &store_info);
    CHECK(store_info.soup_count == 1, "store back to one soup after destroy");
}

static void
test_soup_wrong_type(void)
{
    printf("--- test_soup_wrong_type\n");
    reset_all();

    /* Use a store cap where a soup cap is expected. */
    qos_soup_state_t info;
    qos_status_t     s = qos_soup_get_info(g_store_cap, &info);
    CHECK(s == QOS_ERR_WRONG_TYPE, "get_info with store cap fails WRONG_TYPE");

    qos_object_id_t entry_id;
    s = qos_soup_insert(g_store_cap, SCHEMA_NOTES, "x", 2, &entry_id);
    CHECK(s == QOS_ERR_WRONG_TYPE, "insert with store cap fails WRONG_TYPE");
}

static void
test_soup_update_not_found(void)
{
    printf("--- test_soup_update_not_found\n");
    reset_all();

    qos_status_t s = qos_soup_update(g_soup_cap, 0xDEAD, "new", 4);
    CHECK(s == QOS_ERR_NOT_FOUND, "update non-existent entry fails");
}

static void
test_soup_delete_not_found(void)
{
    printf("--- test_soup_delete_not_found\n");
    reset_all();

    qos_status_t s = qos_soup_delete(g_soup_cap, 0xBEEF);
    CHECK(s == QOS_ERR_NOT_FOUND, "delete non-existent entry fails");
}

static void
test_soup_entry_ids_monotonic(void)
{
    printf("--- test_soup_entry_ids_monotonic\n");
    reset_all();

    qos_object_id_t prev = 0;
    qos_object_id_t curr;
    uint32_t        i;

    for (i = 0; i < 8; i++) {
        qos_soup_insert(g_soup_cap, SCHEMA_NOTES, "x", 2, &curr);
        CHECK(curr > prev, "entry IDs are strictly increasing");
        prev = curr;
    }
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    test_soup_create_destroy();
    test_soup_name();
    test_soup_schema();
    test_soup_insert_get();
    test_soup_insert_payload_truncation();
    test_soup_update();
    test_soup_delete();
    test_soup_count();
    test_soup_multiple_entries();
    test_soup_entry_limit();
    test_soup_destroy_nonempty();
    test_soup_tags();
    test_soup_tag_limit();
    test_soup_wrong_schema();
    test_soup_get_not_found();
    test_soup_store_catalog();
    test_soup_wrong_type();
    test_soup_update_not_found();
    test_soup_delete_not_found();
    test_soup_entry_ids_monotonic();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);
    return g_tests_failed == 0 ? 0 : 1;
}
