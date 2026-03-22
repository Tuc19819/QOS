/*
 * port_call_test.c — Host-compiled tests for qos_port_call / qos_port_reply.
 */

#include <stdio.h>
#include <string.h>
#include <stdint.h>

/* Pull in implementation files. */
#include "../kernel/src/kstring.c"
#include "../kernel/src/object_table.c"
#include "../kernel/src/port.c"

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

/* ---- Helpers ------------------------------------------------------------ */

static void
reset_all(void)
{
    qos_port_table_init();
    qos_object_table_init();
    qos_cap_table_init();
}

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

/* ---- Tests -------------------------------------------------------------- */

static void
test_port_call_creates_reply_port(void)
{
    printf("--- test_port_call_creates_reply_port\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(4, &server_port);

    qos_msg_header_v0_t hdr = make_header(0x42, 1);
    qos_cap_t reply_port_cap = 0;

    qos_status_t s = qos_port_call(server_port, &hdr, NULL, 0, NULL, 0,
                                    &reply_port_cap);
    CHECK(s == QOS_OK, "port_call succeeds");
    CHECK(reply_port_cap != 0, "reply_port_cap is non-zero");
}

static void
test_port_call_message_arrives(void)
{
    printf("--- test_port_call_message_arrives\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(4, &server_port);

    qos_msg_header_v0_t send_hdr = make_header(0x55, 7);
    qos_cap_t reply_port_cap = 0;

    qos_port_call(server_port, &send_hdr, NULL, 0, NULL, 0, &reply_port_cap);

    /* Server dequeues the request. */
    qos_msg_header_v0_t  recv_hdr;
    qos_msg_desc_v0_t    recv_descs[4];
    uint8_t              recv_payload[128];
    uint32_t             recv_size;

    qos_status_t s = qos_port_recv(server_port, &recv_hdr, recv_descs, 4,
                                    recv_payload, sizeof(recv_payload),
                                    &recv_size);
    CHECK(s == QOS_OK, "server recv succeeds");
    CHECK(recv_hdr.opcode == 0x55, "opcode preserved");
    CHECK(recv_hdr.txid == 7, "txid preserved");
    CHECK(recv_hdr.flags & QOS_MSG_FLAG_REQUEST, "REQUEST flag set");
    CHECK(recv_hdr.reply_port_id != 0, "reply_port_id is non-zero");
}

static void
test_port_call_reply_cap_in_descriptors(void)
{
    printf("--- test_port_call_reply_cap_in_descriptors\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(4, &server_port);

    qos_msg_header_v0_t send_hdr = make_header(1, 1);
    qos_cap_t reply_port_cap = 0;

    qos_port_call(server_port, &send_hdr, NULL, 0, NULL, 0, &reply_port_cap);

    qos_msg_header_v0_t recv_hdr;
    qos_msg_desc_v0_t   recv_descs[4];
    uint32_t            recv_size;
    qos_port_recv(server_port, &recv_hdr, recv_descs, 4, NULL, 0, &recv_size);

    /* The reply port cap should be embedded as the last (only) descriptor. */
    CHECK(recv_hdr.descriptor_count == 1, "one descriptor in received message");
    CHECK(recv_descs[0].type == QOS_MSG_DESC_CAPABILITY,
          "descriptor type is CAPABILITY");
    CHECK(recv_descs[0].a0 == (uint64_t)reply_port_cap,
          "descriptor a0 == reply_port_cap");
}

static void
test_port_call_reply_roundtrip(void)
{
    printf("--- test_port_call_reply_roundtrip\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(4, &server_port);

    /* Client calls. */
    qos_msg_header_v0_t req_hdr = make_header(0xAB, 99);
    qos_cap_t reply_port_cap = 0;
    qos_port_call(server_port, &req_hdr, NULL, 0, "hello", 5, &reply_port_cap);

    /* Server receives. */
    qos_msg_header_v0_t  srv_hdr;
    qos_msg_desc_v0_t    srv_descs[4];
    uint8_t              srv_payload[128];
    uint32_t             srv_size;
    qos_port_recv(server_port, &srv_hdr, srv_descs, 4,
                  srv_payload, sizeof(srv_payload), &srv_size);

    /* Extract reply port cap from descriptor. */
    qos_cap_t extracted_reply_cap = (qos_cap_t)srv_descs[0].a0;

    /* Server sends reply. */
    qos_msg_header_v0_t rep_hdr = make_header(0xCD, 99);
    qos_status_t s = qos_port_reply(extracted_reply_cap, &rep_hdr,
                                     NULL, 0, "world", 5);
    CHECK(s == QOS_OK, "port_reply succeeds");

    /* Client receives reply. */
    qos_msg_header_v0_t  cli_hdr;
    uint8_t              cli_payload[128];
    uint32_t             cli_size;
    s = qos_port_recv(reply_port_cap, &cli_hdr, NULL, 0,
                      cli_payload, sizeof(cli_payload), &cli_size);
    CHECK(s == QOS_OK, "client recv reply succeeds");
    CHECK(cli_hdr.opcode == 0xCD, "reply opcode correct");
    CHECK(cli_hdr.txid == 99, "reply txid correct");
    CHECK(cli_hdr.flags & QOS_MSG_FLAG_REPLY, "REPLY flag set on reply");
    CHECK(!(cli_hdr.flags & QOS_MSG_FLAG_REQUEST), "REQUEST flag cleared on reply");
    CHECK(cli_size == 5, "reply payload size correct");
    CHECK(cli_payload[0] == 'w', "reply payload correct");
}

static void
test_port_call_with_user_descs(void)
{
    printf("--- test_port_call_with_user_descs\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(4, &server_port);

    /* Caller supplies 2 user descriptors (fits within MAX_DESCS - 1). */
    qos_msg_desc_v0_t user_descs[2];
    qos_memset(user_descs, 0, sizeof(user_descs));
    user_descs[0].type = QOS_MSG_DESC_INLINE_BLOB;
    user_descs[0].a0   = 111;
    user_descs[1].type = QOS_MSG_DESC_INLINE_BLOB;
    user_descs[1].a0   = 222;

    qos_msg_header_v0_t hdr = make_header(1, 1);
    qos_cap_t reply_port_cap = 0;
    qos_port_call(server_port, &hdr, user_descs, 2, NULL, 0, &reply_port_cap);

    qos_msg_header_v0_t recv_hdr;
    qos_msg_desc_v0_t   recv_descs[4];
    uint32_t            recv_size;
    qos_port_recv(server_port, &recv_hdr, recv_descs, 4, NULL, 0, &recv_size);

    /* 2 user descs + 1 reply cap desc = 3 total. */
    CHECK(recv_hdr.descriptor_count == 3, "3 descriptors: 2 user + 1 reply cap");
    CHECK(recv_descs[0].a0 == 111, "user desc 0 preserved");
    CHECK(recv_descs[1].a0 == 222, "user desc 1 preserved");
    CHECK(recv_descs[2].type == QOS_MSG_DESC_CAPABILITY,
          "last desc is reply cap");
}

static void
test_port_call_null_args(void)
{
    printf("--- test_port_call_null_args\n");
    reset_all();

    qos_cap_t server_port;
    qos_port_create(1, &server_port);

    qos_msg_header_v0_t hdr = make_header(1, 1);
    qos_cap_t reply_cap = 0;

    /* NULL header. */
    qos_status_t s = qos_port_call(server_port, NULL, NULL, 0, NULL, 0, &reply_cap);
    CHECK(s == QOS_ERR_BAD_STATE, "null header returns BAD_STATE");

    /* NULL out_reply_port_cap. */
    s = qos_port_call(server_port, &hdr, NULL, 0, NULL, 0, NULL);
    CHECK(s == QOS_ERR_BAD_STATE, "null out_reply_port_cap returns BAD_STATE");
}

static void
test_port_reply_null_header(void)
{
    printf("--- test_port_reply_null_header\n");
    reset_all();

    qos_cap_t reply_port;
    qos_port_create(1, &reply_port);

    qos_status_t s = qos_port_reply(reply_port, NULL, NULL, 0, NULL, 0);
    CHECK(s == QOS_ERR_BAD_STATE, "null header returns BAD_STATE");
}

static void
test_port_call_invalid_port(void)
{
    printf("--- test_port_call_invalid_port\n");
    reset_all();

    qos_msg_header_v0_t hdr = make_header(1, 1);
    qos_cap_t reply_cap = 0;

    qos_status_t s = qos_port_call(9999, &hdr, NULL, 0, NULL, 0, &reply_cap);
    CHECK(s != QOS_OK, "invalid port cap rejected");
}

/* ---- main --------------------------------------------------------------- */

int
main(void)
{
    test_port_call_creates_reply_port();
    test_port_call_message_arrives();
    test_port_call_reply_cap_in_descriptors();
    test_port_call_reply_roundtrip();
    test_port_call_with_user_descs();
    test_port_call_null_args();
    test_port_reply_null_header();
    test_port_call_invalid_port();

    printf("\n%d/%d tests passed", g_tests_passed, g_tests_run);
    if (g_tests_failed > 0) {
        printf(", %d FAILED\n", g_tests_failed);
        return 1;
    }
    printf("\n");
    return 0;
}
