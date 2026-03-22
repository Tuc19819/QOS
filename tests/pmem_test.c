/*
 * pmem_test.c — Host-compiled unit tests for the physical memory allocator.
 *
 * Each test calls qos_pmem_test_reset() first so that global state does not
 * leak between tests.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>

#include "../kernel/src/kstring.c"
#include "../kernel/src/pmem.c"

/* ---- Test helpers ------------------------------------------------------ */

static int g_tests_run    = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;

#define CHECK(cond, msg) do {                                      \
    g_tests_run++;                                                 \
    if (cond) {                                                    \
        g_tests_passed++;                                          \
        printf("  PASS: %s\n", msg);                              \
    } else {                                                       \
        g_tests_failed++;                                          \
        printf("  FAIL: %s  (line %d)\n", msg, __LINE__);         \
    }                                                              \
} while (0)

/* ---- Tests ------------------------------------------------------------- */

static void
test_basic_alloc_free(void)
{
    printf("--- test_basic_alloc_free\n");
    qos_pmem_test_reset();

    qos_status_t s = qos_pmem_add_range(0x200000UL, 16);
    CHECK(s == QOS_OK, "add_range succeeds");
    CHECK(qos_pmem_free_page_count() == 16, "free count 16 after seed");

    uintptr_t phys = 0;
    s = qos_pmem_alloc(4, &phys);
    CHECK(s == QOS_OK, "alloc 4 pages succeeds");
    CHECK(phys == 0x200000UL, "alloc returns base of range");
    CHECK(qos_pmem_free_page_count() == 12, "free count 12 after alloc(4)");

    s = qos_pmem_free(phys, 4);
    CHECK(s == QOS_OK, "free 4 pages succeeds");
    CHECK(qos_pmem_free_page_count() == 16, "free count restored to 16");
}

static void
test_multi_alloc(void)
{
    printf("--- test_multi_alloc\n");
    qos_pmem_test_reset();

    qos_status_t s = qos_pmem_add_range(0x400000UL, 32);
    CHECK(s == QOS_OK, "add range");

    uintptr_t a, b, c;
    s = qos_pmem_alloc(8, &a); CHECK(s == QOS_OK, "alloc a");
    s = qos_pmem_alloc(8, &b); CHECK(s == QOS_OK, "alloc b");
    s = qos_pmem_alloc(8, &c); CHECK(s == QOS_OK, "alloc c");

    CHECK(a != b && b != c, "allocations are distinct");
    CHECK(qos_pmem_free_page_count() == 8, "8 pages remain after 3×8 allocs");

    qos_pmem_free(c, 8);
    qos_pmem_free(b, 8);
    qos_pmem_free(a, 8);
    CHECK(qos_pmem_free_page_count() == 32, "all pages restored after frees");
}

static void
test_range_merge(void)
{
    printf("--- test_range_merge\n");
    qos_pmem_test_reset();

    /* Two adjacent ranges; they should merge. */
    qos_pmem_add_range(0x600000UL, 8);
    qos_pmem_add_range(0x608000UL, 8);  /* 8 pages × 4096 = 0x8000 bytes */

    CHECK(qos_pmem_free_page_count() == 16, "merged range has 16 pages total");

    /* A 16-page alloc must succeed (proves they merged into one region). */
    uintptr_t phys = 0;
    qos_status_t s = qos_pmem_alloc(16, &phys);
    CHECK(s == QOS_OK, "alloc 16 pages from merged range succeeds");
    CHECK(phys == 0x600000UL, "merged alloc starts at first range base");
    CHECK(qos_pmem_free_page_count() == 0, "all pages consumed");
}

static void
test_alloc_exhaustion(void)
{
    printf("--- test_alloc_exhaustion\n");
    qos_pmem_test_reset();

    qos_pmem_add_range(0x800000UL, 2);
    CHECK(qos_pmem_free_page_count() == 2, "2 pages available");

    uintptr_t p1, p2, p3;
    CHECK(qos_pmem_alloc(1, &p1) == QOS_OK,       "alloc page 1");
    CHECK(qos_pmem_alloc(1, &p2) == QOS_OK,       "alloc page 2");
    CHECK(qos_pmem_alloc(1, &p3) == QOS_ERR_LIMIT, "alloc on empty returns LIMIT");
}

static void
test_alignment_check(void)
{
    printf("--- test_alignment_check\n");
    qos_pmem_test_reset();

    qos_status_t s = qos_pmem_add_range(0x1001UL, 4);
    CHECK(s == QOS_ERR_BAD_STATE, "unaligned add_range rejected");

    s = qos_pmem_free(0x1234UL, 1);
    CHECK(s == QOS_ERR_BAD_STATE, "unaligned free rejected");

    s = qos_pmem_add_range(0x900000UL, 0);
    CHECK(s == QOS_ERR_BAD_STATE, "zero page_count rejected");
}

static void
test_null_out_param(void)
{
    printf("--- test_null_out_param\n");
    qos_pmem_test_reset();

    qos_status_t s = qos_pmem_alloc(1, NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "alloc with NULL out_phys rejected");
}

static void
test_first_fit_order(void)
{
    printf("--- test_first_fit_order\n");
    qos_pmem_test_reset();

    /* Two non-adjacent ranges; alloc should prefer the lower one. */
    qos_pmem_add_range(0xA00000UL, 4);
    qos_pmem_add_range(0xB00000UL, 4);

    uintptr_t phys = 0;
    qos_pmem_alloc(1, &phys);
    CHECK(phys == 0xA00000UL, "first-fit picks lowest range");
}

/* ---- Main -------------------------------------------------------------- */

int
main(void)
{
    printf("=== pmem_test ===\n");

    test_basic_alloc_free();
    test_multi_alloc();
    test_range_merge();
    test_alloc_exhaustion();
    test_alignment_check();
    test_null_out_param();
    test_first_fit_order();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed == 0 ? 0 : 1;
}
