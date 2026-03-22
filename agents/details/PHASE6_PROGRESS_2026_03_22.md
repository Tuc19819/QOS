# Phase 6 Progress — 2026-03-22

## Summary

Phase 6 delivers the agent and edge path kernel primitives: capability
auto-cascade on object deallocation, the userspace thread object, soup
query for bulk entry discovery, and full syscall wiring for the new APIs.

Test count: **601 tests, 12 binaries, all passing.**

---

## Deliverables

### 1. Capability Auto-Cascade on Dealloc — `object_table.c`

`qos_object_dealloc` now automatically revokes all capabilities in the cap
table that target the freed `object_id`.  This closes the correctness gap
where callers previously had to manually revoke caps before dealloc.

**Implementation detail:** The cap table statics (`g_caps`, `g_next_cap`)
were forward-declared at the top of `object_table.c` so that they are visible
to `qos_object_dealloc` which appears before the capability table section.
The duplicate declarations in the original "Capability table" section were
removed.

**Impact on callers:** No API change required.  Code that previously called
`qos_cap_revoke` before `qos_object_dealloc` still works correctly (double
revocation is a no-op).

**Test coverage:** `test_thread_cap_auto_cascade` in `thread_userspace_test.c`
verifies that both the original cap and an attenuated derivative are revoked
after `qos_thread_destroy` (which calls `qos_object_dealloc`).

### 2. Userspace Thread Object — `thread.h` / `thread.c`

#### New constants and types

```c
#define QOS_THREAD_NAME_MAX     63
#define QOS_THREAD_STATE_CREATING   0u
#define QOS_THREAD_STATE_RUNNABLE   1u
#define QOS_THREAD_STATE_SUSPENDED  2u
#define QOS_THREAD_STATE_DESTROYED  3u

typedef struct qos_thread_info {
    qos_object_id_t  object_id;
    qos_object_id_t  proc_id;    /* 0 for kernel threads */
    uint32_t         state;
    char             name[QOS_THREAD_NAME_MAX + 1];
} qos_thread_info_t;
```

#### Struct extension

New fields added to `qos_thread_t` **before** `stack[]` but **after**
`in_use`.  The `sched` field remains first (required by
`qos_thread_from_sched` cast and context_switch.S).  Existing kernel thread
code is unaffected.

#### State machine

```
CREATING → RUNNABLE (via resume)
CREATING → DESTROYED (via destroy)
RUNNABLE ↔ SUSPENDED (via suspend/resume)
RUNNABLE → DESTROYED (via destroy)
SUSPENDED → DESTROYED (via destroy)
```

#### API

```c
qos_status_t qos_thread_create_user(qos_cap_t proc_cap, const char *name,
                                     qos_cap_t *out_cap);
qos_status_t qos_thread_destroy(qos_cap_t thread_cap);
qos_status_t qos_thread_get_info(qos_cap_t thread_cap, qos_thread_info_t *out);
qos_status_t qos_thread_suspend(qos_cap_t thread_cap);
qos_status_t qos_thread_resume(qos_cap_t thread_cap);
void         qos_thread_detach_by_id(qos_object_id_t proc_id,
                                     qos_object_id_t thread_id);
```

#### Host test compatibility

`qos_thread_ready` (the kernel-thread scheduler path) now guards the
`qos_sched_thread_ready` call with `#ifndef QOS_HOST_TEST`.  This eliminates
the `qos_sched_thread_ready` link dependency in host test builds that include
thread.c but not sched.c.

A new stub file `tests/thread_test_process_stubs.c` provides no-op stubs for
`qos_process_attach_thread` and `qos_process_detach_thread_by_id` so the
existing `thread_test` (kernel thread tests) continues to compile without the
full process subsystem.

### 3. Soup Query — `soup.h` / `soup.c`

```c
qos_status_t qos_soup_query(qos_cap_t soup_cap, qos_schema_id_t schema_id,
                             qos_object_id_t *out_ids, uint32_t max_ids,
                             uint32_t *out_count);
```

- `schema_id == 0`: return all live entries in the soup.
- `schema_id != 0`: filter to entries matching that schema_id.
- Requires `QOS_RIGHT_READ`.
- The primary bulk-discovery API for agent processes reading system state.

### 4. Syscall Wiring

#### New args structs (`include/qos/syscalls.h`)

```c
typedef struct qos_thread_create_args {
    qos_cap_t   proc_cap;
    const char *name;
    qos_cap_t   out_cap;
} qos_thread_create_args_t;

typedef struct qos_soup_query_args {
    qos_cap_t        soup_cap;
    qos_schema_id_t  schema_id;
    qos_object_id_t *out_ids;
    uint32_t         max_ids;
    uint32_t         out_count;
} qos_soup_query_args_t;
```

#### New handlers (`kernel/src/syscalls.c`)

- `qos_sys_thread_create(args)` → `qos_thread_create_user`
- `qos_sys_thread_suspend(thread_cap)` → `qos_thread_suspend`
- `qos_sys_thread_resume(thread_cap)` → `qos_thread_resume`
- `qos_sys_soup_query(args)` → `qos_soup_query`

#### Dispatch (`kernel/src/syscall_dispatch.c`)

```c
case QOS_SYS_THREAD_CREATE:  → qos_sys_thread_create((qos_thread_create_args_t *)arg0)
case QOS_SYS_THREAD_SUSPEND: → qos_sys_thread_suspend((qos_cap_t)arg0)
case QOS_SYS_THREAD_RESUME:  → qos_sys_thread_resume((qos_cap_t)arg0)
case QOS_SYS_SOUP_QUERY:     → qos_sys_soup_query((qos_soup_query_args_t *)arg0)
```

### 5. Tests — `tests/thread_userspace_test.c`

49 tests across 25 test functions.

| Group | Tests |
|-------|-------|
| `create_destroy` | basic lifecycle |
| `name` | correct storage, null → empty, max truncation |
| `state_transitions` | CREATING→RUNNABLE, suspend, resume, invalid transitions |
| `get_info` | field correctness (proc_id, name, state, object_id) |
| `null_cap` / `wrong_type` | bad input handling |
| `proc_wrong_type` | cell cap rejected as proc_cap |
| `proc_no_write_right` | INSPECT-only proc cap rejected |
| `process_registration` | thread_count tracks create/destroy |
| `multiple_in_process` | multiple threads, destroy middle |
| `double_destroy` | second destroy returns INVALID_CAP |
| `cap_auto_cascade` | destroy revokes original + attenuated caps |
| `get_info_null_out` | null out returns BAD_STATE |
| `get_info_wrong_rights` | no INSPECT rejected |
| `suspend_wrong_rights` | no CONFIGURE rejected |
| `limit` | pool exhaustion handled |
| `destroy_wrong_rights` | no DESTROY rejected |
| `object_id_unique` | two threads have distinct IDs |

### 6. Makefile

- `tests/thread_test_process_stubs.c` added to `THREAD_TEST_SRCS`
- `THREAD_USER_TEST_SRCS` / `THREAD_USER_TEST_BIN` added
- `THREAD_USER_TEST_BIN` added to `HOST_TEST_BINS`
- `kernel/src/thread.c` added to `OBJECT_CAP_TEST_SRCS`

---

## Design Decisions

### Why auto-cascade rather than caller-revocation

Requiring callers to revoke all caps before dealloc is error-prone and hard
to audit (how do you know you've found all caps?).  The scan is O(cap_count)
= O(8192) worst case — negligible for a kernel that doesn't call dealloc in
a hot path.  The invariant "a freed object's caps are always revoked" is
stronger and safer.

### Why forward-declare cap table globals instead of moving the cascade code

Moving `qos_object_dealloc` after the cap table declarations would interleave
the object and cap table code in a confusing way.  Forward declarations
preserve the logical organization (object table first, cap table second)
while giving `qos_object_dealloc` access to what it needs.

### Why `#ifndef QOS_HOST_TEST` in `qos_thread_ready`

The kernel-thread scheduler path (`qos_thread_ready` → `qos_sched_thread_ready`)
is never exercised by host tests.  Rather than add sched.c (which references
arch-specific `qos_arch_context_switch`) to every test binary that includes
thread.c, we guard just the `qos_sched_thread_ready` call.  This is the same
pattern used throughout the codebase for arch-specific code.

### Why `thread_test_process_stubs.c` instead of adding process.c to THREAD_TEST_SRCS

The existing `thread_test.c` is a minimal test for kernel threads.  Adding
the full process.c dependency chain (process → vmem → cell → ...) to it
would triple the compilation cost and make a small, focused test hard to
understand.  A two-function stubs file is the minimal surgical fix.

---

## Phase 7 Next Steps

- **Port call/reply** — synchronous request-reply IPC for agent interactions.
  `QOS_SYS_PORT_CALL` / `QOS_SYS_PORT_REPLY` in syscall_numbers.h need
  implementation.  Port call blocks the caller's thread; reply wakes it.
- **Agent principal policy** — `qos_policy_t` per-cell permission matrix
  governing which event types an agent may append to audit streams and which
  soups it may write.
- **Kernel timestamp** — wire TSC / LAPIC counter into `timestamp_ns` field
  in `qos_audit_event_t`; currently always 0.
- **Store snapshot / rollback** — copy-on-write soup state snapshot for
  reversible commands.  `QOS_SYS_STORE_SNAPSHOT` / `QOS_SYS_STORE_ROLLBACK`
  in syscall_numbers.h.
- **Thread wait** — `QOS_SYS_THREAD_WAIT` blocks until a thread exits
  (like `waitpid`).  Needed before a real init process can manage child
  process lifecycle.
