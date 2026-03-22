# Phase 3 Progress — 2026-03-21

## Work Completed This Session (Claude)

### 1. kstring — String Helper Extensions

**Files:** `kernel/src/kstring.c`, `kernel/include/qos/kernel/kstring.h`

Added three new functions to the existing kstring module:

```c
size_t qos_kstrlen(const char *s);
void   qos_kstrncpy(char *dst, const char *src, size_t n);
int    qos_kstrncmp(const char *a, const char *b, size_t n);
```

**Why needed:** Store and soup objects both require string name copies and tag
comparisons.  Prior subsystems each defined their own `static kstrncpy` helper.
When soup_test.c includes both store.c and soup.c in the same translation unit,
two identical static helpers would cause a redefinition error.  Adding these
functions to kstring — the canonical freestanding string module — avoids the
problem and is the correct place for them.

All existing tests remain passing after this change.

---

### 2. Store Object

**Files:** `kernel/src/store.c`, `kernel/include/qos/kernel/store.h`

The root durable storage object.  Phase 3 is memory-backed; the interface is
designed to admit a journalled, block-backed backend in Phase 4+ without
changing callers.

Key design decisions:
- **Static pool:** 8 store slots.
- **Capability-gated:** `qos_store_destroy` requires `QOS_RIGHT_DESTROY`;
  `qos_store_get_info` requires `QOS_RIGHT_INSPECT`; soup creation via
  `qos_store_register_soup` requires `QOS_RIGHT_CONFIGURE`.
- **Soup catalog:** Each store tracks up to `QOS_STORE_MAX_SOUPS = 16` soup
  object IDs.  The catalog is updated atomically by `qos_store_register_soup`
  (called from `qos_soup_create`) and `qos_store_unregister_soup_by_id`
  (called from `qos_soup_destroy`).
- **Destroy guard:** `qos_store_destroy` rejects stores that still have soups
  in the catalog (`soup_count > 0`), preventing dangling soup references.
- **Internal vs. public API:** `qos_store_lookup_cap` and
  `qos_store_unregister_soup_by_id` are internal functions called by soup.c;
  they are declared in store.h for cross-subsystem use within the kernel.

Public API:
```c
void         qos_store_table_init(void);
qos_status_t qos_store_create(const char *name, qos_cap_t *out_cap);
qos_status_t qos_store_destroy(qos_cap_t store_cap);
qos_status_t qos_store_get_info(qos_cap_t store_cap, qos_store_state_t *out);
/* Internal (used by soup.c): */
qos_status_t qos_store_lookup_cap(qos_cap_t, qos_store_state_t **);
qos_status_t qos_store_register_soup(qos_cap_t store_cap, qos_object_id_t);
qos_status_t qos_store_unregister_soup_by_id(qos_object_id_t, qos_object_id_t);
```

Tests: `tests/store_test.c` — 49 tests, all passing.

---

### 3. Soup Object

**Files:** `kernel/src/soup.c`, `kernel/include/qos/kernel/soup.h`

A typed, durable collection within a store.  The soup is the QOS equivalent of
the Newton OS "soup" concept: a schema-declared, queryable, persistent set of
typed records.

Key design decisions:
- **Static pool:** 16 soup slots system-wide.
- **Flat global entry pool:** `QOS_SOUP_MAX_SOUPS × QOS_SOUP_MAX_ENTRIES = 512`
  entries shared across all soups.  Each entry stores its `soup_id` for
  O(n) lookup.  B-tree indexes are Phase 4+.
- **Entry IDs:** Assigned from a global monotonic counter (`g_next_entry_id`).
  IDs are stable within a boot session; persistent IDs (surviv reboot)
  require the Phase 4 journalled store.
- **Schema enforcement:** `qos_soup_insert` rejects entries whose `schema_id`
  does not match the soup's declared schema (`QOS_ERR_WRONG_TYPE`).
- **Payload:** Up to `QOS_SOUP_PAYLOAD_MAX = 128` bytes inline.  Oversized
  payloads are silently truncated to maintain zero-copy simplicity.  Blob
  references (for large payloads) are Phase 4+.
- **Tags:** Up to `QOS_SOUP_TAG_MAX_COUNT = 4` tags per entry,
  `QOS_SOUP_TAG_MAX_LEN = 16` chars each.  `qos_soup_find_by_tag` is a
  linear scan — the foundation for a proper tag index in Phase 4+.
- **Versioning:** Each `qos_soup_update` increments `entry.version`.
- **Soup destroy guard:** Rejects destroy if any live entries remain.
- **Store catalog integration:** `qos_soup_create` calls
  `qos_store_register_soup` (cap-checked); `qos_soup_destroy` calls
  `qos_store_unregister_soup_by_id` (unchecked internal path).
- **internal_entry_t:** The actual pool element extends `qos_soup_entry_t`
  (which is always the first member) with `soup_id` and `in_use` fields
  invisible to callers.  `qos_soup_get` copies `entry->pub` to the caller.

Public API:
```c
void         qos_soup_table_init(void);
qos_status_t qos_soup_create(qos_cap_t store_cap, const char *name,
                              qos_schema_id_t schema_id, qos_cap_t *out_cap);
qos_status_t qos_soup_destroy(qos_cap_t soup_cap);
qos_status_t qos_soup_insert(qos_cap_t, qos_schema_id_t,
                              const void *payload, uint32_t payload_size,
                              qos_object_id_t *out_entry_id);
qos_status_t qos_soup_get(qos_cap_t, qos_object_id_t entry_id,
                           qos_soup_entry_t *out_entry);
qos_status_t qos_soup_update(qos_cap_t, qos_object_id_t,
                              const void *payload, uint32_t payload_size);
qos_status_t qos_soup_delete(qos_cap_t, qos_object_id_t entry_id);
qos_status_t qos_soup_count(qos_cap_t, uint32_t *out_count);
qos_status_t qos_soup_get_info(qos_cap_t, qos_soup_state_t *out);
qos_status_t qos_soup_add_tag(qos_cap_t, qos_object_id_t, const char *tag);
qos_status_t qos_soup_find_by_tag(qos_cap_t, const char *tag,
                                   qos_object_id_t *out_ids, uint32_t max_ids,
                                   uint32_t *out_count);
```

Tests: `tests/soup_test.c` — 117 tests, all passing.

---

### 4. Makefile

Added to `KERNEL_SRCS`: `kernel/src/store.c`, `kernel/src/soup.c`

Added test source vars and bin vars for `store_test` and `soup_test`.
Updated `HOST_TEST_BINS` to include all nine test binaries.

---

## Test Summary

| Binary           | Tests | Status       |
|------------------|-------|--------------|
| object_cap_test  | (prior) | All passing |
| pmem_test        | 27    | All passing  |
| port_test        | 26    | All passing  |
| elf_loader_test  | (prior) | All passing |
| vmem_test        | 37    | All passing  |
| area_test        | 22    | All passing  |
| cell_test        | 98    | All passing  |
| store_test       | 49    | All passing  |
| soup_test        | 117   | All passing  |
| **Total**        | **≥ 376** | **All passing** |

All kernel objects compile clean (zero errors, zero warnings) for
`x86_64-unknown-none-elf`.

---

## Codex TODO: boot.c Integration

Since `boot.c` is currently claimed by Codex (Phase 1.5), Claude has NOT
modified it.  Codex must add the following to `qos_kernel_early_init()` when
next updating `boot.c`:

```c
#include <qos/kernel/store.h>
#include <qos/kernel/soup.h>

/* In qos_kernel_early_init(), after qos_cell_table_init(): */
qos_store_table_init();
qos_soup_table_init();
```

These are pure table-zeroing calls with no dependencies beyond kstring, so
they can be placed immediately after `qos_cell_table_init()`.

---

## Phase 3 Limits (for reference when Phase 4 storage spec is written)

| Constant                  | Value | Note                        |
|---------------------------|-------|-----------------------------|
| `QOS_STORE_MAX_STORES`    | 8     | System-wide stores          |
| `QOS_STORE_MAX_SOUPS`     | 16    | Soups per store             |
| `QOS_SOUP_MAX_SOUPS`      | 16    | System-wide soups           |
| `QOS_SOUP_MAX_ENTRIES`    | 32    | Live entries per soup       |
| `QOS_SOUP_ENTRY_POOL_SIZE`| 512   | Total entries (16 × 32)     |
| `QOS_SOUP_PAYLOAD_MAX`    | 128   | Inline payload bytes        |
| `QOS_SOUP_TAG_MAX_COUNT`  | 4     | Tags per entry              |
| `QOS_SOUP_TAG_MAX_LEN`    | 16    | Chars per tag               |

These limits are conservative for Phase 3.  Phase 4 should increase them
(especially `MAX_ENTRIES` and `PAYLOAD_MAX`) once the persistent backend
allows entries to live on disk rather than in BSS.

---

## Current File Ownership

| File                                          | Owner  | Status      |
|-----------------------------------------------|--------|-------------|
| `kernel/src/kstring.c`                        | Claude | Updated     |
| `kernel/include/qos/kernel/kstring.h`         | Claude | Updated     |
| `kernel/src/store.c`                          | Claude | Complete    |
| `kernel/include/qos/kernel/store.h`           | Claude | Complete    |
| `kernel/src/soup.c`                           | Claude | Complete    |
| `kernel/include/qos/kernel/soup.h`            | Claude | Complete    |
| `tests/store_test.c`                          | Claude | 49/49 pass  |
| `tests/soup_test.c`                           | Claude | 117/117 pass|
| `kernel/arch/x86_64/context_switch.S`         | Codex  | Complete    |
| `kernel/include/qos/kernel/thread.h`          | Codex  | Complete    |
| `kernel/src/thread.c`                         | Codex  | Complete    |
| `kernel/src/boot.c`                           | Codex  | in_progress |
| `tests/thread_test.c`                         | Codex  | in_progress |
| `agents/Documentation/BOOTSTRAP_THREADING.md` | Codex  | in_progress |
