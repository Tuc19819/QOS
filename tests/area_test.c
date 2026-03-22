/*
 * area_test.c — Host-compiled tests for the area object.
 *
 * Area depends on pmem (physical allocator) and vmem (virtual allocator).
 * On host, QOS_HOST_TEST skips the arch-specific page table writes so the
 * map/unmap tests exercise the vspace + state logic without real hardware.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/pmem.c"
#include "../kernel/src/vmem.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/area.c"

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

/* ---- Test state --------------------------------------------------------- */

/*
 * On the host, "physical" addresses must be real host memory.
 * We back pmem with a page-aligned static buffer so that area.c's
 * zero-fill memset touches valid memory rather than a literal hardware
 * address like 0x200000.  256 pages = 1 MiB is plenty for these tests.
 */
#define PHYS_POOL_PAGES 256                     /* 1 MiB                */
static uint8_t g_phys_pool[PHYS_POOL_PAGES * 4096]
    __attribute__((aligned(4096)));

static qos_vspace_t g_vspace;

static void
reset_all(void)
{
    /* Reset physical memory backed by our static pool. */
    qos_pmem_test_reset();
    qos_pmem_add_range((uintptr_t)g_phys_pool, PHYS_POOL_PAGES);

    /* Reset virtual space: 512 MiB user space. */
    qos_vspace_test_reset(&g_vspace, 1, 128 * 1024);  /* 512 MiB */

    /* Reset kernel object/cap tables. */
    qos_object_table_init();
    qos_cap_table_init();

    /* Reset area pool. */
    qos_area_table_init();
}

/* ---- Tests -------------------------------------------------------------- */

static void
test_create_destroy(void)
{
    printf("--- test_create_destroy\n");
    reset_all();

    uint64_t phys_before = qos_pmem_free_page_count();

    qos_cap_t cap = 0;
    qos_status_t s = qos_area_create(4, QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE,
                                      QOS_AREA_BACKING_ANON, &cap);
    CHECK(s == QOS_OK, "area_create succeeds");
    CHECK(cap != 0, "cap is non-zero");
    CHECK(qos_pmem_free_page_count() == phys_before - 4,
          "4 physical pages consumed");

    /* Verify info. */
    qos_area_state_t info;
    s = qos_area_get_info(cap, &info);
    CHECK(s == QOS_OK, "area_get_info succeeds");
    CHECK(info.page_count == 4, "page_count is 4");
    CHECK(info.state == QOS_AREA_STATE_CREATED, "state is CREATED");
    CHECK(info.prot_flags == (QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE),
          "prot_flags match");

    s = qos_area_destroy(cap);
    CHECK(s == QOS_OK, "area_destroy succeeds");
    CHECK(qos_pmem_free_page_count() == phys_before,
          "physical pages returned on destroy");
}

static void
test_map_unmap(void)
{
    printf("--- test_map_unmap\n");
    reset_all();

    qos_cap_t cap = 0;
    qos_area_create(8, QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE,
                    QOS_AREA_BACKING_ANON, &cap);

    uint64_t vfree_before = qos_vspace_free_page_count(&g_vspace);

    uintptr_t virt = 0;
    qos_status_t s = qos_area_map(cap, &g_vspace, 0, QOS_VMAP_ANON, &virt);
    CHECK(s == QOS_OK, "area_map succeeds");
    CHECK(virt != 0, "mapped to non-zero virtual address");
    CHECK(qos_vspace_free_page_count(&g_vspace) == vfree_before - 8,
          "8 virtual pages consumed");

    qos_area_state_t info;
    qos_area_get_info(cap, &info);
    CHECK(info.state == QOS_AREA_STATE_MAPPED, "state is MAPPED after map");
    CHECK(info.mapped_virt == virt, "mapped_virt matches returned virt");

    s = qos_area_unmap(cap, &g_vspace);
    CHECK(s == QOS_OK, "area_unmap succeeds");
    CHECK(qos_vspace_free_page_count(&g_vspace) == vfree_before,
          "virtual pages restored after unmap");

    qos_area_get_info(cap, &info);
    CHECK(info.state == QOS_AREA_STATE_CREATED, "state is CREATED after unmap");

    qos_area_destroy(cap);
}

static void
test_double_map_rejected(void)
{
    printf("--- test_double_map_rejected\n");
    reset_all();

    qos_cap_t cap = 0;
    qos_area_create(4, QOS_AREA_PROT_READ, QOS_AREA_BACKING_ANON, &cap);

    uintptr_t virt = 0;
    qos_area_map(cap, &g_vspace, 0, 0, &virt);

    uintptr_t virt2 = 0;
    qos_status_t s = qos_area_map(cap, &g_vspace, 0, 0, &virt2);
    CHECK(s == QOS_ERR_BAD_STATE, "double map rejected");

    qos_area_unmap(cap, &g_vspace);
    qos_area_destroy(cap);
}

static void
test_destroy_mapped_rejected(void)
{
    printf("--- test_destroy_mapped_rejected\n");
    reset_all();

    qos_cap_t cap = 0;
    qos_area_create(4, QOS_AREA_PROT_READ, QOS_AREA_BACKING_ANON, &cap);

    uintptr_t virt = 0;
    qos_area_map(cap, &g_vspace, 0, 0, &virt);

    qos_status_t s = qos_area_destroy(cap);
    CHECK(s == QOS_ERR_BAD_STATE, "destroy while mapped rejected");

    qos_area_unmap(cap, &g_vspace);
    qos_area_destroy(cap);
}

static void
test_zero_fill(void)
{
    printf("--- test_zero_fill\n");
    reset_all();

    qos_cap_t cap = 0;
    qos_area_create(2, QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE,
                    QOS_AREA_BACKING_ANON, &cap);

    qos_area_state_t info;
    qos_area_get_info(cap, &info);

    /* Verify the backing pages were zeroed by area_create. */
    const uint8_t *p = (const uint8_t *)info.phys_base;
    int all_zero = 1;
    size_t i;
    for (i = 0; i < info.page_count * 4096; i++) {
        if (p[i] != 0) { all_zero = 0; break; }
    }
    CHECK(all_zero, "anonymous area pages are zero-filled");

    qos_area_destroy(cap);
}

static void
test_wrong_rights(void)
{
    printf("--- test_wrong_rights\n");
    reset_all();

    qos_cap_t full_cap = 0;
    qos_area_create(2, QOS_AREA_PROT_READ, QOS_AREA_BACKING_ANON, &full_cap);

    /* Allocate a read-only cap (INSPECT only, no WRITE). */
    qos_cap_t ro_cap = 0;
    qos_area_state_t info;
    qos_area_get_info(full_cap, &info);
    qos_cap_alloc(QOS_OBJECT_AREA, info.object_id, QOS_RIGHT_INSPECT, &ro_cap);

    uintptr_t virt = 0;
    qos_status_t s = qos_area_map(ro_cap, &g_vspace, 0, 0, &virt);
    CHECK(s == QOS_ERR_NO_RIGHTS, "map with read-only cap rejected");

    qos_area_destroy(full_cap);
}

static void
test_multiple_areas(void)
{
    printf("--- test_multiple_areas\n");
    reset_all();

    /* Create several areas and map them all; check they don't overlap. */
    qos_cap_t caps[4];
    uintptr_t virts[4];
    size_t i;

    for (i = 0; i < 4; i++) {
        qos_area_create(4, QOS_AREA_PROT_READ | QOS_AREA_PROT_WRITE,
                        QOS_AREA_BACKING_ANON, &caps[i]);
        qos_area_map(caps[i], &g_vspace, 0, 0, &virts[i]);
    }

    /* Check all virtual addresses are distinct and non-overlapping. */
    int ok = 1;
    for (i = 0; i < 4; i++) {
        size_t j;
        for (j = i + 1; j < 4; j++) {
            uintptr_t a_start = virts[i];
            uintptr_t a_end   = a_start + 4 * 4096;
            uintptr_t b_start = virts[j];
            uintptr_t b_end   = b_start + 4 * 4096;
            if (!(a_end <= b_start || b_end <= a_start)) {
                ok = 0;
            }
        }
    }
    CHECK(ok, "all mapped areas are non-overlapping");

    for (i = 0; i < 4; i++) {
        qos_area_unmap(caps[i], &g_vspace);
        qos_area_destroy(caps[i]);
    }
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    printf("=== area_test ===\n");

    test_create_destroy();
    test_map_unmap();
    test_double_map_rejected();
    test_destroy_mapped_rejected();
    test_zero_fill();
    test_wrong_rights();
    test_multiple_areas();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed == 0 ? 0 : 1;
}
