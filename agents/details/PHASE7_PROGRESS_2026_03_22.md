# Phase 7 Progress — 2026-03-22

## Summary

Phase 7 delivers three inter-related kernel primitives: a monotonic
timestamp source wired into soup and audit, soup snapshot/rollback for
reversible commands, and the port call/reply pattern for synchronous
request-reply IPC.

Test count: **633 tests, 15 binaries, all passing.**

---

## Deliverables

### 1. Kernel Timestamp — `time.h` / `time.c`

```c
uint64_t qos_time_monotonic_ns(void);
```

- **Host-test builds** (`QOS_HOST_TEST=1`): a static counter incremented
  by 1 on each call, giving strictly-increasing values starting from 0.
  Tests can compare timestamps from successive calls.
- **Kernel builds**: returns 0 stub until TSC/LAPIC is wired in Phase 8.

**Integration:**
- `qos_audit_append` and `qos_audit_append_internal` now set
  `ev.timestamp_ns = qos_time_monotonic_ns()` (was hard-coded 0).
- `qos_soup_insert` sets `created_ns` and `updated_ns` from the counter.
- `qos_soup_update` advances `updated_ns`.

**Makefile changes:**
- `kernel/src/time.c` added to `KERNEL_SRCS`.
- `kernel/src/time.c` added to `OBJECT_CAP_TEST_SRCS` (separate-compilation
  test that links soup.c + audit.c).
- `#include "../kernel/src/time.c"` added to `soup_test.c` and
  `audit_test.c` before the respective source includes.
- `THREAD_TEST_BIN` rule given `-DQOS_HOST_TEST=1` flag (required because
  Codex's bootstrap work added x86-64 entry asm in thread.c inside a
  `#ifndef QOS_HOST_TEST` block; without the flag it fails on the ARM64
  host).

---

### 2. Soup Snapshot / Rollback — `soup.h` / `soup.c`

#### Pool constants (added to `soup.c`)

```c
#define QOS_SOUP_SNAPSHOT_POOL_SIZE    8u
#define QOS_SOUP_SNAPSHOT_MAX_ENTRIES  32u
```

Each of the 8 snapshot slots can store a full copy of at most 32 entries.

#### API

```c
qos_status_t qos_soup_snapshot(qos_cap_t soup_cap, uint32_t *out_snap_id);
qos_status_t qos_soup_rollback(qos_cap_t soup_cap, uint32_t snap_id);
```

- `qos_soup_snapshot`: requires `QOS_RIGHT_READ`.  Saves up to
  `SNAPSHOT_MAX_ENTRIES` live entries into a free slot; assigns a
  monotonic 1-based `snap_id`; fails with `QOS_ERR_LIMIT` if all 8 slots
  are in use.
- `qos_soup_rollback`: requires `QOS_RIGHT_WRITE`.  Clears all current
  live entries for the soup and restores those saved in the snapshot slot.
  The slot is freed after rollback (**one-shot semantics** — a second
  rollback with the same `snap_id` returns `QOS_ERR_NOT_FOUND`).

`qos_soup_table_init` now also zeroes `g_snap_pool` and resets
`g_next_snap_id = 1`.

#### Syscall wiring

```c
case QOS_SYS_STORE_SNAPSHOT: → qos_sys_soup_snapshot(args)
case QOS_SYS_STORE_ROLLBACK: → qos_sys_soup_rollback(args)
```

Args structs in `syscalls.h`:
```c
typedef struct qos_soup_snapshot_args { qos_cap_t soup_cap; uint32_t out_snap_id; } qos_soup_snapshot_args_t;
typedef struct qos_soup_rollback_args { qos_cap_t soup_cap; uint32_t snap_id;     } qos_soup_rollback_args_t;
```

---

### 3. Port Call / Reply — `port.h` / `port.c`

#### API

```c
qos_status_t qos_port_call(qos_cap_t port_cap,
                            const qos_msg_header_v0_t *header,
                            const qos_msg_desc_v0_t   *descs,
                            uint32_t ndesc,
                            const void *payload, uint32_t payload_size,
                            qos_cap_t *out_reply_port_cap);

qos_status_t qos_port_reply(qos_cap_t reply_port_cap,
                             const qos_msg_header_v0_t *header,
                             const qos_msg_desc_v0_t   *descs,
                             uint32_t ndesc,
                             const void *payload, uint32_t payload_size);
```

#### `qos_port_call` mechanics

1. Creates a depth-1 reply port via `qos_port_create(1, &reply_port_cap)`.
2. Looks up the reply port's `object_id` and writes it to
   `call_header.reply_port_id`.
3. Appends the reply port cap as a `QOS_MSG_DESC_CAPABILITY` descriptor
   at the end of the descriptor list (caller's `ndesc` user descriptors
   come first; reply cap is appended as entry `ndesc`).  This means the
   total descriptor count is `min(ndesc, MAX_DESCS-1) + 1`.
4. Sets `QOS_MSG_FLAG_REQUEST` in the flags.
5. Calls `qos_port_send` to enqueue the request.
6. Returns `reply_port_cap` to the caller.

The receiver extracts `recv_descs[ndesc].a0` to get the reply port cap,
then calls `qos_port_reply(extracted_cap, ...)` to send the answer.
The original caller then `qos_port_recv(reply_port_cap, ...)` to collect.

#### `qos_port_reply` mechanics

Thin wrapper around `qos_port_send` that forces
`QOS_MSG_FLAG_REPLY` and clears `QOS_MSG_FLAG_REQUEST`.

#### Syscall wiring

```c
case QOS_SYS_PORT_CALL:  → qos_sys_port_call(args)
case QOS_SYS_PORT_REPLY: → qos_sys_port_reply(args)
```

Args structs in `syscalls.h`:
```c
typedef struct qos_port_call_args  { port_cap, header, descs, ndesc, payload, payload_size, out_reply_port_cap } qos_port_call_args_t;
typedef struct qos_port_reply_args { reply_port_cap, header, descs, ndesc, payload, payload_size }              qos_port_reply_args_t;
```

---

### 4. Tests

#### `tests/time_test.c` — 18 tests, 5 functions

| Function | Tests |
|---|---|
| `test_monotonic_counter` | counter starts 0, increments by 1 |
| `test_soup_insert_timestamp` | created_ns / updated_ns non-zero and bracketed |
| `test_soup_update_timestamp` | updated_ns advances; created_ns unchanged |
| `test_audit_timestamp` | event timestamp bracketed by before/after |
| `test_two_events_ordered` | second event has later timestamp than first |

#### `tests/snapshot_test.c` — 37 tests, 10 functions

| Function | Tests |
|---|---|
| `test_snapshot_empty_soup` | snapshot empty + rollback restores empty |
| `test_snapshot_basic_roundtrip` | insert 2, snapshot, modify, rollback → 2 back |
| `test_snapshot_one_shot` | second rollback with same snap_id → NOT_FOUND |
| `test_snapshot_multiple` | two snapshots have distinct IDs; independent rollback |
| `test_snapshot_bad_cap` | null/invalid cap rejected |
| `test_snapshot_null_out` | null out_snap_id → BAD_STATE |
| `test_rollback_wrong_snap` | nonexistent snap_id → NOT_FOUND |
| `test_snapshot_pool_limit` | 9th snapshot → LIMIT; free + retry succeeds |
| `test_snapshot_no_read_right` | INSPECT-only cap rejected for snapshot |
| `test_rollback_no_write_right` | READ-only cap rejected for rollback |

#### `tests/port_call_test.c` — 26 tests, 8 functions

| Function | Tests |
|---|---|
| `test_port_call_creates_reply_port` | reply_port_cap non-zero |
| `test_port_call_message_arrives` | opcode/txid/flags/reply_port_id preserved |
| `test_port_call_reply_cap_in_descriptors` | cap descriptor at index 0 |
| `test_port_call_reply_roundtrip` | full call → receive → reply → receive cycle |
| `test_port_call_with_user_descs` | user descs + reply cap desc = 3 total |
| `test_port_call_null_args` | null header / null out_reply_port_cap → BAD_STATE |
| `test_port_reply_null_header` | null header → BAD_STATE |
| `test_port_call_invalid_port` | invalid port cap → non-OK |

---

### 5. Makefile

- `kernel/src/time.c` added to `KERNEL_SRCS` and `OBJECT_CAP_TEST_SRCS`.
- `THREAD_TEST_BIN` rule: added `-DQOS_HOST_TEST=1`.
- `TIME_TEST_SRCS` / `TIME_TEST_BIN` added.
- `SNAPSHOT_TEST_SRCS` / `SNAPSHOT_TEST_BIN` added.
- `PORT_CALL_TEST_SRCS` / `PORT_CALL_TEST_BIN` added.
- All three added to `HOST_TEST_BINS`.

---

## Design Decisions

### Why a static counter for the host-test clock

The kernel's real time source (TSC) is not available in host test builds.
A simple counter gives:
- Non-zero timestamps (so tests can assert `> 0`).
- Strictly-increasing values (tests can assert ordering).
- Fully deterministic (tests are reproducible).

The counter is *not* reset between calls to `qos_soup_table_init` /
`qos_audit_table_init` — this is intentional.  Tests that care about
timestamp ordering use before/after bracket checks, not absolute values.

### Why rollback is one-shot

A snapshot represents state at a point in time.  After rollback, the
soup's state matches the snapshot; taking another rollback to the same
point would be a no-op and callers holding the `snap_id` could
accidentally roll back multiple times.  One-shot semantics prevent double
rollback bugs while keeping the pool simple (free-on-rollback).

### Why the reply cap is a descriptor, not just the header field

The `reply_port_id` field in `qos_msg_header_v0_t` is a kernel object ID,
not a capability.  The receiver would have no way to derive a usable
capability from a raw object ID without a separate lookup syscall.  Embedding
the cap as a `QOS_MSG_DESC_CAPABILITY` descriptor gives the receiver a
first-class capability it can immediately pass to `qos_port_reply`.

### Why `qos_port_call` does not block

The host-test environment has no scheduler.  Blocking call semantics would
require suspending the calling thread and re-scheduling — out of scope for
Phase 7.  The non-blocking design (caller retains the reply port cap and
calls `qos_port_recv` separately) is fully testable in a single-threaded
host environment and matches the existing non-blocking port send/recv model.

---

## Phase 8 Next Steps

- **TSC wiring** — replace `qos_time_monotonic_ns` kernel stub with real
  TSC counter: `rdtsc` + calibration against LAPIC timer.
- **Thread wait** — `QOS_SYS_THREAD_WAIT` blocks the calling thread until
  a target thread exits (like `waitpid`).  Needed before an init process
  can manage child lifecycle.
- **Agent principal policy** — `qos_policy_t` per-cell permission matrix:
  which event types an agent may append to audit streams; which soups it
  may write.
- **Blocking port call** — extend `qos_port_call` to suspend the caller
  and wake it on reply, once the scheduler is wired to timer interrupts.
- **CPL3 entry** — first ring-3 jump from the bootstrap thread, using the
  `qos_x86_64_enter_user_launch` path that Codex added in Phase 2.6.
