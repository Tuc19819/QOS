/*
 * port_test.c — Host-compiled unit tests for port IPC send/receive.
 *
 * Tests port creation, send, recv, queue-full behaviour, and
 * queue-empty behaviour.  Does not test blocking (no scheduler on host).
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <assert.h>

/* Pull in the implementation files under test. */
#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/port.c"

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

/* ---- Helper: build a minimal message header --------------------------- */

static qos_msg_header_v0_t
make_header(uint64_t opcode, uint64_t txid)
{
    qos_msg_header_v0_t h;
    qos_memset(&h, 0, sizeof(h));
    h.version     = 0;
    h.header_size = (uint16_t)sizeof(h);
    h.flags       = QOS_MSG_FLAG_REQUEST;
    h.txid        = txid;
    h.opcode      = opcode;
    return h;
}

/* ---- Tests ------------------------------------------------------------- */

static void
test_port_create(void)
{
    printf("--- test_port_create\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    qos_cap_t cap = 0;
    qos_status_t s = qos_port_create(16, &cap);
    CHECK(s == QOS_OK, "port_create returns OK");
    CHECK(cap != 0, "port_create returns non-zero cap");

    /* Verify cap points at a PORT object. */
    qos_kernel_cap_entry_t *entry;
    s = qos_cap_lookup(cap, &entry);
    CHECK(s == QOS_OK, "cap_lookup succeeds");
    CHECK(entry->info.target_type == QOS_OBJECT_PORT, "cap targets PORT");
    CHECK((entry->info.rights & QOS_RIGHT_READ)  != 0, "cap has READ right");
    CHECK((entry->info.rights & QOS_RIGHT_WRITE) != 0, "cap has WRITE right");
}

static void
test_send_recv_single(void)
{
    printf("--- test_send_recv_single\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    qos_cap_t cap = 0;
    qos_port_create(8, &cap);

    /* Build a message with a small payload. */
    qos_msg_header_v0_t hdr = make_header(0xDEAD, 1);
    const char *payload = "hello";
    uint32_t plen = (uint32_t)strlen(payload);

    qos_status_t s = qos_port_send(cap, &hdr, NULL, 0, payload, plen);
    CHECK(s == QOS_OK, "send returns OK");

    /* Recv */
    qos_msg_header_v0_t out_hdr;
    char out_buf[64];
    uint32_t out_plen = 0;

    s = qos_port_recv(cap, &out_hdr, NULL, 0,
                      out_buf, sizeof(out_buf), &out_plen);
    CHECK(s == QOS_OK, "recv returns OK");
    CHECK(out_hdr.opcode == 0xDEAD, "opcode preserved");
    CHECK(out_hdr.txid   == 1,      "txid preserved");
    CHECK(out_plen == plen,         "payload length preserved");
    CHECK(memcmp(out_buf, payload, plen) == 0, "payload content correct");
}

static void
test_fifo_order(void)
{
    printf("--- test_fifo_order\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    qos_cap_t cap = 0;
    qos_port_create(16, &cap);

    /* Send 5 messages with sequential opcodes. */
    for (uint64_t i = 0; i < 5; i++) {
        qos_msg_header_v0_t h = make_header(100 + i, i);
        qos_port_send(cap, &h, NULL, 0, NULL, 0);
    }

    /* Receive and verify FIFO order. */
    int ordered = 1;
    for (uint64_t i = 0; i < 5; i++) {
        qos_msg_header_v0_t out;
        qos_port_recv(cap, &out, NULL, 0, NULL, 0, NULL);
        if (out.opcode != 100 + i) {
            ordered = 0;
        }
    }
    CHECK(ordered, "messages received in FIFO order");
}

static void
test_recv_empty(void)
{
    printf("--- test_recv_empty\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    qos_cap_t cap = 0;
    qos_port_create(8, &cap);

    qos_msg_header_v0_t out;
    qos_status_t s = qos_port_recv(cap, &out, NULL, 0, NULL, 0, NULL);
    CHECK(s == QOS_ERR_TIMEOUT, "recv on empty port returns TIMEOUT");
}

static void
test_queue_full(void)
{
    printf("--- test_queue_full\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    /* Create a port with depth 4. */
    qos_cap_t cap = 0;
    qos_port_create(4, &cap);

    qos_msg_header_v0_t h = make_header(1, 0);
    qos_status_t s;

    s = qos_port_send(cap, &h, NULL, 0, NULL, 0); CHECK(s == QOS_OK, "send 1");
    s = qos_port_send(cap, &h, NULL, 0, NULL, 0); CHECK(s == QOS_OK, "send 2");
    s = qos_port_send(cap, &h, NULL, 0, NULL, 0); CHECK(s == QOS_OK, "send 3");
    s = qos_port_send(cap, &h, NULL, 0, NULL, 0); CHECK(s == QOS_OK, "send 4");
    s = qos_port_send(cap, &h, NULL, 0, NULL, 0);
    CHECK(s == QOS_ERR_BUSY, "send on full port returns BUSY");

    /* Drain one and verify we can send again. */
    qos_msg_header_v0_t out;
    qos_port_recv(cap, &out, NULL, 0, NULL, 0, NULL);
    s = qos_port_send(cap, &h, NULL, 0, NULL, 0);
    CHECK(s == QOS_OK, "send after partial drain succeeds");
}

static void
test_descriptors(void)
{
    printf("--- test_descriptors\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    qos_cap_t cap = 0;
    qos_port_create(8, &cap);

    qos_msg_header_v0_t h = make_header(0xFF, 42);
    h.descriptor_count = 2;

    qos_msg_desc_v0_t descs[2];
    qos_memset(descs, 0, sizeof(descs));
    descs[0].type = QOS_MSG_DESC_CAPABILITY;
    descs[0].a0   = 0xCAFE;
    descs[1].type = QOS_MSG_DESC_AREA;
    descs[1].a0   = 0xBEEF;

    qos_port_send(cap, &h, descs, 2, NULL, 0);

    qos_msg_header_v0_t out_h;
    qos_msg_desc_v0_t   out_d[4];
    qos_memset(out_d, 0, sizeof(out_d));
    qos_port_recv(cap, &out_h, out_d, 4, NULL, 0, NULL);

    CHECK(out_h.descriptor_count == 2, "descriptor count preserved");
    CHECK(out_d[0].type == QOS_MSG_DESC_CAPABILITY, "desc[0] type correct");
    CHECK(out_d[0].a0   == 0xCAFE,                  "desc[0].a0 correct");
    CHECK(out_d[1].type == QOS_MSG_DESC_AREA,        "desc[1] type correct");
    CHECK(out_d[1].a0   == 0xBEEF,                  "desc[1].a0 correct");
}

static void
test_wrong_type(void)
{
    printf("--- test_wrong_type\n");

    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();

    /* Create an AREA capability (not a port) and try to send on it. */
    qos_object_id_t oid;
    qos_object_alloc(QOS_OBJECT_AREA, 0, &oid);
    qos_cap_t area_cap;
    qos_cap_alloc(QOS_OBJECT_AREA, oid,
                  QOS_RIGHT_READ | QOS_RIGHT_WRITE, &area_cap);

    qos_msg_header_v0_t h = make_header(1, 0);
    qos_status_t s = qos_port_send(area_cap, &h, NULL, 0, NULL, 0);
    CHECK(s == QOS_ERR_WRONG_TYPE, "send on non-port cap returns WRONG_TYPE");
}

/* ---- Main -------------------------------------------------------------- */

int
main(void)
{
    printf("=== port_test ===\n");

    test_port_create();
    test_send_recv_single();
    test_fifo_order();
    test_recv_empty();
    test_queue_full();
    test_descriptors();
    test_wrong_type();

    printf("\n%d tests run: %d passed, %d failed\n",
           g_tests_run, g_tests_passed, g_tests_failed);

    return g_tests_failed == 0 ? 0 : 1;
}
