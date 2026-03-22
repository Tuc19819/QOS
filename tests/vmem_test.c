/*
 * vmem_test.c — Host-compiled unit tests for the virtual address space
 * allocator (vmem.c).
 *
 * Uses a 1 GiB virtual address space starting at page 1 (address 0x1000)
 * for all tests.  Each test calls qos_vspace_test_reset() first.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>

#define QOS_HOST_TEST 1

#include "../kernel/src/kstring.c"
#include "../kernel/src/vmem.c"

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

/* 1 GiB address space: pages 1 through 0x40000 */
#define TEST_BASE_PAGE   1UL
#define TEST_PAGE_COUNT  (256 * 1024UL)   /* 256 Ki pages = 1 GiB */
#define PAGE             QOS_VMEM_PAGE_SIZE

static qos_vspace_t g_space;

/* ---- Tests -------------------------------------------------------------- */

static void
test_basic_alloc_free(void)
{
    printf("--- test_basic_alloc_free\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    uint64_t before = qos_vspace_free_page_count(&g_space);
    CHECK(before == TEST_PAGE_COUNT, "initial free count matches");

    uintptr_t virt = 0;
    qos_status_t s = qos_vspace_alloc(&g_space, 4, 1,
        QOS_VMAP_PROT_READ | QOS_VMAP_PROT_WRITE,
        QOS_VMAP_ANON, 0, &virt);
    CHECK(s == QOS_OK, "alloc 4 pages succeeds");
    CHECK(virt == TEST_BASE_PAGE * PAGE, "alloc starts at base");
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT - 4,
          "free count decremented by 4");

    s = qos_vspace_free(&g_space, virt, 4);
    CHECK(s == QOS_OK, "free 4 pages succeeds");
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT,
          "free count restored");
}

static void
test_multi_alloc(void)
{
    printf("--- test_multi_alloc\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    uintptr_t a, b, c;
    CHECK(qos_vspace_alloc(&g_space, 8, 1, 0, 0, 0, &a) == QOS_OK, "alloc a");
    CHECK(qos_vspace_alloc(&g_space, 8, 1, 0, 0, 0, &b) == QOS_OK, "alloc b");
    CHECK(qos_vspace_alloc(&g_space, 8, 1, 0, 0, 0, &c) == QOS_OK, "alloc c");

    CHECK(a != b && b != c && a != c, "allocations are distinct");
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT - 24,
          "24 pages consumed");

    qos_vspace_free(&g_space, c, 8);
    qos_vspace_free(&g_space, b, 8);
    qos_vspace_free(&g_space, a, 8);
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT,
          "all pages restored after frees");
}

static void
test_alignment(void)
{
    printf("--- test_alignment\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    /* First allocate a 1-page gap at the very start so the base is offset. */
    uintptr_t gap;
    qos_vspace_alloc(&g_space, 1, 1, 0, 0, 0, &gap);

    /* Now allocate 8 pages with 8-page alignment. */
    uintptr_t virt = 0;
    qos_status_t s = qos_vspace_alloc(&g_space, 8, 8, 0, 0, 0, &virt);
    CHECK(s == QOS_OK, "aligned alloc succeeds");
    CHECK(virt % (8 * PAGE) == 0, "result is 8-page aligned");

    qos_vspace_free(&g_space, gap,  1);
    qos_vspace_free(&g_space, virt, 8);
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT,
          "all pages restored");
}

static void
test_fixed_alloc(void)
{
    printf("--- test_fixed_alloc\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    /* Request a fixed address in the middle of the space. */
    uintptr_t target = (TEST_BASE_PAGE + 100) * PAGE;
    uintptr_t virt   = 0;
    qos_status_t s = qos_vspace_alloc(&g_space, 4, 1, 0, QOS_VMAP_FIXED,
                                       target, &virt);
    CHECK(s == QOS_OK, "fixed alloc at middle succeeds");
    CHECK(virt == target, "result is exactly the requested address");

    /* The region around it should still be allocatable. */
    uintptr_t before = 0;
    s = qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &before);
    CHECK(s == QOS_OK, "alloc before fixed region succeeds");
    CHECK(before < target, "before is below the fixed region");

    qos_vspace_free(&g_space, before, 4);
    qos_vspace_free(&g_space, virt,   4);
    CHECK(qos_vspace_free_page_count(&g_space) == TEST_PAGE_COUNT,
          "all pages restored");
}

static void
test_fixed_conflict(void)
{
    printf("--- test_fixed_conflict\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    /* Allocate a range, then try to fixed-alloc inside it (should fail). */
    uintptr_t first = 0;
    qos_vspace_alloc(&g_space, 8, 1, 0, 0, 0, &first);

    uintptr_t conflict = first + 2 * PAGE;
    uintptr_t virt     = 0;
    qos_status_t s = qos_vspace_alloc(&g_space, 4, 1, 0, QOS_VMAP_FIXED,
                                       conflict, &virt);
    CHECK(s == QOS_ERR_NOT_FOUND, "fixed alloc into allocated region fails");

    qos_vspace_free(&g_space, first, 8);
}

static void
test_range_merge(void)
{
    printf("--- test_range_merge\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    /* Allocate three adjacent blocks, free middle then outer blocks,
     * check that they merge back into one free range that lets us
     * allocate the full original span. */
    uintptr_t a, b, c;
    qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &a);  /* [base, base+4) */
    qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &b);  /* [base+4, base+8) */
    qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &c);  /* [base+8, base+12) */

    /* Free in interleaved order to exercise merge logic. */
    qos_vspace_free(&g_space, b, 4);
    qos_vspace_free(&g_space, c, 4);
    qos_vspace_free(&g_space, a, 4);

    /* Now a single 12-page alloc should succeed and land at the base. */
    uintptr_t merged;
    qos_status_t s = qos_vspace_alloc(&g_space, 12, 1, 0, QOS_VMAP_FIXED,
                                       TEST_BASE_PAGE * PAGE, &merged);
    CHECK(s == QOS_OK, "12-page alloc from merged range succeeds");
    CHECK(merged == TEST_BASE_PAGE * PAGE, "merged alloc starts at base");
    qos_vspace_free(&g_space, merged, 12);
}

static void
test_exhaustion(void)
{
    printf("--- test_exhaustion\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, 4);  /* only 4 pages */

    uintptr_t v1, v2, v3;
    CHECK(qos_vspace_alloc(&g_space, 2, 1, 0, 0, 0, &v1) == QOS_OK,  "alloc 2");
    CHECK(qos_vspace_alloc(&g_space, 2, 1, 0, 0, 0, &v2) == QOS_OK,  "alloc 2 again");
    CHECK(qos_vspace_alloc(&g_space, 1, 1, 0, 0, 0, &v3) == QOS_ERR_LIMIT,
          "alloc from exhausted space fails");

    qos_vspace_free(&g_space, v1, 2);
    qos_vspace_free(&g_space, v2, 2);
}

static void
test_null_params(void)
{
    printf("--- test_null_params\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    uintptr_t v;
    CHECK(qos_vspace_alloc(NULL,     4, 1, 0, 0, 0, &v) == QOS_ERR_BAD_STATE,
          "alloc with NULL space rejected");
    CHECK(qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, NULL) == QOS_ERR_BAD_STATE,
          "alloc with NULL out_virt rejected");
    CHECK(qos_vspace_alloc(&g_space, 0, 1, 0, 0, 0, &v) == QOS_ERR_BAD_STATE,
          "alloc zero pages rejected");
    CHECK(qos_vspace_free(NULL, 0x1000, 1) == QOS_ERR_BAD_STATE,
          "free with NULL space rejected");
    CHECK(qos_vspace_free(&g_space, 0x1001, 1) == QOS_ERR_BAD_STATE,
          "free unaligned address rejected");
}

static void
test_query(void)
{
    printf("--- test_query\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    uintptr_t virt = 0;
    qos_vspace_alloc(&g_space, 8, 1,
        QOS_VMAP_PROT_READ | QOS_VMAP_PROT_WRITE,
        QOS_VMAP_ANON, 0, &virt);

    qos_vmapping_t m;
    qos_status_t s;

    /* Query an address inside the mapping. */
    s = qos_vspace_query(&g_space, virt + 2 * PAGE, &m);
    CHECK(s == QOS_OK, "query inside mapping succeeds");
    CHECK(m.virt_base == virt, "query returns correct base");
    CHECK(m.page_count == 8, "query returns correct page count");
    CHECK(m.prot_flags == (QOS_VMAP_PROT_READ | QOS_VMAP_PROT_WRITE),
          "query returns correct prot flags");

    /* Query an address outside any mapping. */
    uintptr_t outside = virt + 16 * PAGE;
    s = qos_vspace_query(&g_space, outside, &m);
    CHECK(s == QOS_ERR_NOT_FOUND, "query outside mapping returns NOT_FOUND");

    qos_vspace_free(&g_space, virt, 8);
}

static void
test_first_fit_order(void)
{
    printf("--- test_first_fit_order\n");
    qos_vspace_test_reset(&g_space, TEST_BASE_PAGE, TEST_PAGE_COUNT);

    /* Create a fragmented space: allocate A then B, free A.
     * Next alloc should land in A's old location (first fit). */
    uintptr_t a, b;
    qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &a);
    qos_vspace_alloc(&g_space, 4, 1, 0, 0, 0, &b);
    qos_vspace_free(&g_space, a, 4);

    uintptr_t c;
    qos_vspace_alloc(&g_space, 2, 1, 0, 0, 0, &c);
    CHECK(c == a, "first-fit places alloc at freed slot");

    qos_vspace_free(&g_space, c, 2);
    qos_vspace_free(&g_space, b, 4);
    /* Remaining left-over fragment after c */
    uintptr_t leftover = a + 2 * PAGE;
    qos_vspace_free(&g_space, leftover, 2);
}

/* ---- Main --------------------------------------------------------------- */

int
main(void)
{
    printf("=== vmem_test ===\n");

    test_basic_alloc_free();
    test_multi_alloc();
    test_alignment();
    test_fixed_alloc();
    test_fixed_conflict();
    test_range_merge();
    test_exhaustion();
    test_null_params();
    test_query();
    test_first_fit_order();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed == 0 ? 0 : 1;
}
