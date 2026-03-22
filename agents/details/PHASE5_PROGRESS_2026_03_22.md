# Phase 5 Progress — 2026-03-22

## Summary

Phase 5 delivers the process object and the full user-facing syscall surface —
the last kernel-side piece before the agent and edge path work in Phase 6.

Test count: **526 tests, 11 binaries, all passing.**

---

## Deliverables

### 1. Process Object — `kernel/include/qos/kernel/process.h` + `kernel/src/process.c`

Pool-based (32 max), embedded `qos_vspace_t` per process.

#### Constants

| Constant | Value |
|----------|-------|
| `QOS_PROCESS_MAX_PROCESSES` | 32 |
| `QOS_PROCESS_MAX_THREADS` | 16 |
| `QOS_PROCESS_NAME_MAX` | 63 |
| `QOS_PROCESS_VSPACE_BASE_PAGE` | 1 |
| `QOS_PROCESS_VSPACE_PAGE_COUNT` | 0x7FFFFFFE |

#### State Machine

```
CREATING → ALIVE | DESTROYED
ALIVE    → STOPPING
STOPPING → DESTROYED
```

#### Virtual Address Space

Each process embeds a `qos_vspace_t` covering the full user virtual range
(4 KiB base to ~128 GiB).  On host-test builds, the PML4 creation and
copy-kernel steps are guarded by `#ifndef QOS_HOST_TEST`.

#### Public API

```c
void         qos_process_table_init(void);
qos_status_t qos_process_create(qos_cap_t cell_cap, const char *name, qos_cap_t *out_cap);
qos_status_t qos_process_destroy(qos_cap_t proc_cap);
qos_status_t qos_process_get_info(qos_cap_t proc_cap, qos_process_state_t *out);
qos_status_t qos_process_set_state(qos_cap_t proc_cap, uint32_t new_state);
qos_status_t qos_process_attach_thread(qos_cap_t proc_cap, qos_object_id_t thread_id);
void         qos_process_detach_thread_by_id(qos_object_id_t proc_id, qos_object_id_t thread_id);
qos_status_t qos_process_get_vspace(qos_cap_t proc_cap, qos_vspace_t **out_vspace);
```

#### Rights

- `create` requires `QOS_RIGHT_OWN` on the cell capability
- `destroy` requires `QOS_RIGHT_DESTROY`
- `get_info` requires `QOS_RIGHT_INSPECT`
- `set_state` requires `QOS_RIGHT_CONFIGURE`
- `attach_thread` requires `QOS_RIGHT_WRITE`
- `get_vspace` requires `QOS_RIGHT_WRITE`

### 2. Cell Teardown Helper — `cell.h` / `cell.c`

Added `qos_cell_detach_process_by_id(cell_id, proc_id)` — internal function
that removes a process from a cell's process list by ID rather than by
capability.  Used during `qos_process_destroy` (which holds the process cap,
not the cell cap).  Pattern mirrors `qos_store_unregister_soup_by_id` from
Phase 3.

### 3. Full Syscall Surface — `include/qos/syscalls.h`

All kernel APIs are now reachable from userspace via the args-struct pattern
(single pointer in arg0).

New args structs added:

| Struct | Syscall |
|--------|---------|
| `qos_port_send_args_t` | `QOS_SYS_PORT_SEND` |
| `qos_port_recv_args_t` | `QOS_SYS_PORT_RECV` |
| `qos_area_map_args_t` | `QOS_SYS_AREA_MAP` |
| `qos_area_unmap_args_t` | `QOS_SYS_AREA_UNMAP` |
| `qos_area_get_info_args_t` | (future: `QOS_SYS_AREA_GET_INFO`) |
| `qos_cell_create_args_t` | `QOS_SYS_CELL_CREATE` |
| `qos_cell_set_state_args_t` | `QOS_SYS_CELL_START/STOP/FREEZE/THAW` |
| `qos_cell_get_info_args_t` | (future: `QOS_SYS_CELL_GET_INFO`) |
| `qos_cap_delegate_args_t` | `QOS_SYS_CAP_DELEGATE` |
| `qos_cap_revoke_args_t` | `QOS_SYS_CAP_REVOKE` |
| `qos_soup_create_args_t` | `QOS_SYS_SOUP_CREATE` |
| `qos_soup_insert_args_t` | `QOS_SYS_SOUP_INSERT` |
| `qos_soup_update_args_t` | `QOS_SYS_SOUP_UPDATE` |
| `qos_soup_get_args_t` | `QOS_SYS_SOUP_GET` |
| `qos_soup_delete_args_t` | `QOS_SYS_SOUP_DELETE` |
| `qos_soup_get_info_args_t` | (future) |
| `qos_audit_create_args_t` | `QOS_SYS_AUDIT_SUBSCRIBE` |
| `qos_audit_append_args_t` | `QOS_SYS_AUDIT_EMIT_USER` |
| `qos_audit_read_args_t` | `QOS_SYS_AUDIT_READ` |
| `qos_audit_get_info_args_t` | (future) |
| `qos_proc_create_args_t` | `QOS_SYS_PROC_SPAWN` |
| `qos_proc_get_info_args_t` | (future) |
| `qos_proc_set_state_args_t` | (future) |

`qos_area_map_args_t` uses `proc_cap` rather than a raw vspace pointer:
the syscall handler resolves `proc_cap → qos_vspace_t *` via
`qos_process_get_vspace` before calling `qos_area_map`.

### 4. Syscall Handlers — `kernel/src/syscalls.c`

All handlers are thin wrappers over kernel APIs.  Notable:
- `qos_sys_area_map` / `qos_sys_area_unmap` resolve proc_cap → vspace via
  `qos_process_get_vspace`.
- `qos_sys_store_create` calls `qos_store_create(NULL, &out_store)` (NULL
  name creates an unnamed store).
- `qos_sys_area_create` translates `args->size / 4096` bytes to page count.

### 5. Syscall Dispatch — `kernel/src/syscall_dispatch.c`

All new syscalls wired.  CELL_START/STOP/FREEZE/THAW construct a
`qos_cell_set_state_args_t` inline rather than requiring a full args struct
from userspace.

Previously silenced `(void)arg1` bug fixed — arg1 is used by
`QOS_SYS_OBJ_IDENTIFY` and `QOS_SYS_CAP_QUERY`.

### 6. Tests — `tests/process_test.c`

99 tests across 19 test functions.  Coverage:

| Group | Tests |
|-------|-------|
| `create_destroy` | basic lifecycle |
| `name` | name stored and truncated correctly |
| `state_transitions` | CREATING→ALIVE→STOPPING→DESTROYED |
| `creating_to_destroyed` | short-circuit path |
| `invalid_transitions` | backwards transitions rejected |
| `null_cap` / `wrong_type` | bad input handling |
| `cell_wrong_rights` | cell cap without OWN right |
| `limit` | 32-process pool exhaustion |
| `double_destroy` | double-free rejected |
| `attach_detach_thread` | thread_count tracking |
| `thread_limit` | 16 threads per process |
| `vspace_initialized` | vspace base/count set |
| `get_vspace_wrong_rights` | requires WRITE |
| `set_state_wrong_rights` | requires CONFIGURE |
| `multiple_in_cell` | many processes in one cell |
| `child_cell` | process in child cell |
| `null_name` | null name → empty string |

### 7. Makefile

- `kernel/src/process.c` added to `KERNEL_SRCS`
- `PROCESS_TEST_SRCS` + `PROCESS_TEST_BIN` added
- `OBJECT_CAP_TEST_SRCS` extended to include all subsystem deps
- `OBJECT_CAP_TEST_BIN` build rule updated to add `-DQOS_HOST_TEST=1`

---

## Design Decisions

### Why embedded `qos_vspace_t` instead of a pointer

Each process owns its virtual address space.  An embedded `qos_vspace_t`
avoids a second allocation and keeps teardown simple — when the pool slot is
freed, the vspace is freed with it.  The 10 KB per-process footprint
(256 free ranges + 256 live mappings) × 32 processes = ~320 KB BSS is
acceptable for a kernel.

### Why `qos_cell_detach_process_by_id` instead of using cell_cap

Process destroy holds the process capability, not the cell capability.
Using an ID-based lookup (same pattern as `qos_store_unregister_soup_by_id`)
avoids needing to re-acquire the cell capability during teardown, which could
fail if rights were already partially revoked.

### Why `qos_area_map_args_t` carries `proc_cap` not vspace pointer

Userspace does not have direct access to kernel virtual address space
pointers.  Userspace must own a process cap; the kernel resolves the vspace.
This enforces capability authority for address space modification.

---

## Codex Boot Wiring Required

Add to `qos_kernel_early_init()` in `kernel/src/boot.c` after
`qos_audit_table_init()`:

```c
#include <qos/kernel/process.h>

/* After qos_audit_table_init(): */
qos_process_table_init();
```

---

## Phase 6 Next Steps

- **Userspace thread object** — extend `thread.c` for process-owned threads
  with `qos_thread_create_user` / `qos_thread_destroy` / state machine.
  Wire `QOS_SYS_THREAD_CREATE`, `QOS_SYS_THREAD_SUSPEND`,
  `QOS_SYS_THREAD_RESUME`.
- **Capability auto-cascade on dealloc** — `qos_object_dealloc` should scan
  the cap table and auto-revoke all caps targeting the freed object_id.
- **Soup query** — `qos_soup_query(soup_cap, schema_id, out_ids, max, count)`
  for bulk entry discovery.  Wire `QOS_SYS_SOUP_QUERY`.
- **Port call/reply** — synchronous request-reply for agent IPC.
