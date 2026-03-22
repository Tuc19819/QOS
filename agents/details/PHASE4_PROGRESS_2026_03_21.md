# Phase 4 Progress — 2026-03-21

## Summary

Phase 4 delivers the policy layer foundation: capability attenuation and
revocation (enabling least-privilege delegation), object slot recycling (free
list for sustained create/destroy), and the audit stream object (accountability
and rollback trail for every kernel mutation).

Test count: **427 tests, 10 binaries, all passing.**

---

## Deliverables

### 1. Shell/Compositor/ZUI Documentation

`agents/Documentation/SHELL_COMPOSITOR_MODEL.md`

Synthesises Jeff Raskin's ZUI design from The Humane Interface with practical
shell architecture constraints:

- A single infinite zoomable canvas is impractical for text-heavy work.
- Zooming *within a context* is the right model — not a global zoom space.
- Semantic zoom via `ZoomRepresentation` scripting suite ties object zoom levels
  to the scripting protocol, making every kernel object auto-renderable.
- Shell is pluggable: canvas shell for system inspection / agent monitoring;
  tiling shell for text/code; document shell for editing.

### 2. Capability Attenuation — `object_table.h` / `object_table.c`

```c
qos_status_t qos_cap_attenuate(qos_cap_t src_cap,
                                qos_rights_t new_rights,
                                qos_cap_t *out_cap);
```

- `new_rights` must be a non-empty subset of `src_cap`'s current rights.
- `src_cap` must not be revoked.
- Creates a fresh capability token for the same object with only `new_rights`.
- Core mechanism for the broker / least-privilege pattern.

### 3. Capability Revocation — `object_table.h` / `object_table.c`

```c
qos_status_t qos_cap_revoke(qos_cap_t own_cap, qos_cap_t target_cap);
```

- `own_cap` must have `QOS_RIGHT_OWN` and target the same object as `target_cap`.
- Sets `target_cap->revocation_state = 1`; subsequent lookups return
  `QOS_ERR_INVALID_CAP`.
- Handles both self-revocation (`own_cap == target_cap`) and delegated-cap
  revocation.

### 4. Object Slot Recycling — `object_table.c`

```c
qos_status_t qos_object_dealloc(qos_object_id_t id);
```

- LIFO free stack: `g_object_free[QOS_KERNEL_MAX_OBJECTS]`,
  `g_object_free_count`.
- `qos_object_alloc` pops from the free stack before advancing
  `g_next_object_id` — avoids exhausting the 4096-slot table under sustained
  create/destroy cycles.
- `qos_object_lookup` rejects `QOS_OBJECT_NONE` slots (deallocated).

### 5. Audit Stream — `kernel/include/qos/kernel/audit.h` / `kernel/src/audit.c`

Memory-backed ring buffer of typed events per named stream.

#### Limits

| Constant | Value |
|----------|-------|
| `QOS_AUDIT_MAX_STREAMS` | 8 |
| `QOS_AUDIT_MAX_EVENTS` | 128 per stream |
| `QOS_AUDIT_NAME_MAX` | 63 chars |

#### Memory layout

- `g_stream_pool[8]` — metadata (`qos_audit_stream_state_t`), copied by
  `get_info` — kept small by separating ring data.
- `g_ring_pool[8]` — separate `audit_ring_t` array (128 × `qos_audit_event_t`
  each); avoids bloating the state struct.
- `g_ring_head[8]` / `g_ring_fill[8]` — head and fill counters.

#### Ring read correctness

```
oldest_slot = 0              if fill < MAX_EVENTS  (not yet wrapped)
oldest_slot = head           if fill == MAX_EVENTS  (head is oldest)
slot(i) = (oldest_slot + start_index + i) % MAX_EVENTS
```

#### API

```c
void         qos_audit_table_init(void);
qos_status_t qos_audit_stream_create(const char *name, qos_cap_t *out_cap);
qos_status_t qos_audit_stream_destroy(qos_cap_t);
qos_status_t qos_audit_append(qos_cap_t, uint32_t type, qos_object_id_t subject,
                               qos_object_id_t actor, uint32_t a, uint32_t b);
qos_status_t qos_audit_read(qos_cap_t, uint32_t start_index,
                             qos_audit_event_t *out, uint32_t max, uint32_t *n);
qos_status_t qos_audit_get_info(qos_cap_t, qos_audit_stream_state_t *out);
void         qos_audit_append_internal(qos_object_id_t stream_id, ...);
```

`qos_audit_append_internal` is for kernel subsystems (soup, cell, cap table)
that hold the stream's `object_id` but not a capability.  Silent no-op if
`stream_id == 0` or stream not found.

### 6. Tests — `tests/audit_test.c`

77 tests, all passing.  Coverage:

| Group | Tests |
|-------|-------|
| `cap_attenuate` | basic, subset restrictions, empty rights, chain |
| `cap_revoke` | basic, self, no-own-right, wrong-object, double, attenuate-from-revoked |
| `object_dealloc` | basic, slot reuse, double-dealloc |
| Audit stream | create/destroy, append+read, multiple events, ring wrap, read empty, out-of-range, limit (8 streams), wrong type, internal_append, double destroy |

### 7. Makefile

- `kernel/src/audit.c` added to `KERNEL_SRCS`.
- `AUDIT_TEST_SRCS` / `AUDIT_TEST_BIN` added.
- `AUDIT_TEST_BIN` added to `HOST_TEST_BINS`.

---

## Design Decisions

### Why separate `audit_ring_t` from `qos_audit_stream_state_t`

`qos_audit_get_info` copies the entire state struct by value.  Embedding
128 × `qos_audit_event_t` (~3 KB) in the state struct would make that copy
expensive and bloat the struct.  Keeping ring data in a separate pool array
keeps the state struct small (≈ 84 bytes).

### Why `own_cap + target_cap` instead of a separate revocation token

A separate revocation token would require an extra capability slot per
delegation.  The `QOS_RIGHT_OWN` design proves revocation authority without
a token: any cap with OWN rights on the same object can revoke any other cap
on that object.  This maps naturally to the owner/delegatee model already
established by the capability table.

### Audit event types

Event codes are grouped by subsystem (0x0001–0x004F) so consumers can filter
by prefix.  `0xFF00` is a catch-all for caller-defined events.  Timestamps
are `0` until Phase 5 wires the kernel monotonic clock.

---

## Codex Boot Wiring Required

Add to `qos_kernel_early_init()` in `kernel/src/boot.c`:

```c
#include <qos/kernel/store.h>
#include <qos/kernel/soup.h>
#include <qos/kernel/audit.h>

/* After qos_cell_table_init(): */
qos_store_table_init();
qos_soup_table_init();
qos_audit_table_init();
```

---

## Phase 5 Next Steps

- **Agent principal policy layer**: `qos_policy_t` — per-cell permission
  matrix governing which event types an agent can append / which soups it
  can write.
- **LLM broker cell**: a privileged cell that holds an attenuated soup cap
  (write-only) and an audit stream cap (write-only) for the LLM agent; wraps
  the `sys_scripting_invoke` interface.
- **Persistent journalled store backend**: replace the in-memory soup pool
  with a log-structured journal (Phase 5+).
- **Kernel clock wiring**: `timestamp_ns` in audit events.
- **Automatic capability cascade on object dealloc**: currently callers must
  revoke all caps before calling `qos_object_dealloc`; Phase 5 should scan and
  mark all caps targeting the deallocated object_id as revoked atomically.
