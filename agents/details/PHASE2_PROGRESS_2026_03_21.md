# Phase 2 Progress — 2026-03-21

## Work Completed This Session (Claude)

### 1. Virtual Address Space Allocator

**Files:** `kernel/src/vmem.c`, `kernel/include/qos/kernel/vmem.h`

Manages free virtual address ranges per process, analogous to the physical
memory allocator in pmem.c but operating on one `qos_vspace_t` per address space.

Key design decisions:
- **Data structure**: Sorted free-range list (same merge-on-free as pmem).
  Separate mapping tracking array (up to 256 live mappings) for query/teardown.
- **Alignment**: First-fit with power-of-two page alignment support.
- **Fixed allocation**: `QOS_VMAP_FIXED` forces exact address; used for kernel
  mappings and VDSO placement.
- **`pml4_phys` field**: Embedded in `qos_vspace_t` so the arch layer can be
  called directly from vmem callers. Set by arch at process creation.
- **Host-testable**: No page table writes; pure range logic.

Public API:
```c
qos_status_t qos_vspace_init(space, base_page, page_count);
qos_status_t qos_vspace_alloc(space, page_count, page_align, prot, flags, hint, *out_virt);
qos_status_t qos_vspace_free(space, virt, page_count);
qos_status_t qos_vspace_query(space, virt, *out_mapping);
uint64_t     qos_vspace_free_page_count(space);
void         qos_vspace_test_reset(space, base_page, page_count);
```

Tests: `tests/vmem_test.c` — 37 tests, all passing.

---

### 2. x86_64 Page Table Management

**Files:** `kernel/arch/x86_64/vmem.c`, `kernel/include/qos/kernel/x86_64/vmem.h`

4-level page table implementation (PML4 → PDPT → PD → PT).

Key design decisions:
- **Intermediate table allocation**: Page table pages allocated from pmem on demand.
  No pre-allocation; tables grow lazily as mappings are added.
- **Identity map assumption**: During Phase 2 the kernel runs in the UEFI-provided
  mapping (virtual == physical). `qos_x86_64_phys_to_virt()` is the identity
  function and is the single place to change when higher-half mapping is introduced.
- **Kernel PML4 copy**: `qos_x86_64_pml4_copy_kernel()` copies upper-half entries
  (256-511) from the running kernel's CR3 into new process PML4s. This is the
  correct way to share the kernel mapping across all address spaces.
- **INVLPG per page**: `qos_x86_64_unmap_pages` issues INVLPG for each unmapped
  page. TLB shootdown (for SMP) will be added in Phase 4.

Public API:
```c
qos_status_t qos_x86_64_pml4_create(*out_pml4_phys);
qos_status_t qos_x86_64_map_pages(pml4_phys, virt, phys, page_count, flags);
qos_status_t qos_x86_64_unmap_pages(pml4_phys, virt, page_count);
void         qos_x86_64_pml4_copy_kernel(dst_pml4_phys);
void         qos_x86_64_load_cr3(pml4_phys);
void         qos_x86_64_invlpg(virt);
```

Not host-tested (uses CR3/INVLPG). Compiles clean for x86_64-unknown-none-elf.

---

### 3. Area Object

**Files:** `kernel/src/area.c`, `kernel/include/qos/kernel/area.h`

Virtual memory area: contiguous physical+virtual memory region. Phase 2
supports anonymous zero-fill areas only. Shared and file-backed areas come
in Phase 3 with the storage substrate.

Key design decisions:
- **Static pool**: 64 area state slots (same pattern as port.c).
- **Zero-fill on create**: Anonymous pages are zeroed at `qos_area_create` time,
  not on first access. No page-fault handler yet in Phase 2.
- **Lifecycle enforced**: map rejects already-mapped areas; destroy rejects
  mapped areas (must unmap first). Keeps state machine simple.
- **Host-test shim**: `#ifndef QOS_HOST_TEST` guards around page table calls;
  on host, map/unmap exercise only the vspace + state logic.
- **boot.c integration**: `qos_area_table_init()` added to `qos_kernel_early_init`.

Public API:
```c
void         qos_area_table_init(void);
qos_status_t qos_area_create(page_count, prot_flags, backing_type, *out_cap);
qos_status_t qos_area_map(area_cap, vspace, hint, map_flags, *out_virt);
qos_status_t qos_area_unmap(area_cap, vspace);
qos_status_t qos_area_destroy(area_cap);
qos_status_t qos_area_get_info(area_cap, *out);
```

Tests: `tests/area_test.c` — 22 tests, all passing.

---

### 4. Cell Object

**Files:** `kernel/src/cell.c`, `kernel/include/qos/kernel/cell.h`

Cell lifecycle and state: the top-level isolation boundary.  Root cell created
at `qos_cell_table_init()` and starts ALIVE.

Key design decisions:
- **Static pool**: 32 cell slots.
- **Root cell**: Created automatically; `qos_cell_root_cap()` returns its capability.
  All other cells are children of root (or of other child cells).
- **State machine**: CREATING → ALIVE → STOPPING/FROZEN → DESTROYED.
  Invalid transitions return `QOS_ERR_BAD_STATE`.
- **Process attachment**: `qos_cell_attach_process(cell_cap, process_id)` — called
  by Codex's `process.c` when creating a process. Up to 64 processes per cell.
- **boot.c integration**: `qos_cell_table_init()` added to `qos_kernel_early_init`;
  `qos_pmem_init()` also wired in (was not previously called).

Public API:
```c
void         qos_cell_table_init(void);
qos_cap_t    qos_cell_root_cap(void);
qos_status_t qos_cell_create(parent_cap, name, *out_cap);
qos_status_t qos_cell_destroy(cell_cap);
qos_status_t qos_cell_attach_process(cell_cap, process_id);
qos_status_t qos_cell_detach_process(cell_cap, process_id);
qos_status_t qos_cell_get_info(cell_cap, *out);
qos_status_t qos_cell_set_state(cell_cap, new_state);
```

Tests: `tests/cell_test.c` — 98 tests (incl. `test_max_processes` loop), all passing.

---

### 5. boot.c + Makefile

**`kernel/src/boot.c`**: Added calls to `qos_area_table_init()`,
`qos_pmem_init(boot_info)`, and `qos_cell_table_init()` in
`qos_kernel_early_init()`.

**`Makefile`**: Added to `KERNEL_SRCS`: `vmem.c`, `area.c`, `cell.c`,
`arch/x86_64/vmem.c`. Added test binaries: `vmem_test`, `area_test`, `cell_test`.

---

## Test Summary

| Binary | Tests | Status |
|--------|-------|--------|
| object_cap_test | (prior) | All passing |
| pmem_test | 27 | All passing |
| port_test | 26 | All passing |
| elf_loader_test | (prior) | All passing |
| vmem_test | 37 | All passing |
| area_test | 22 | All passing |
| cell_test | 98 | All passing |
| **Total** | **≥ 210** | **All passing** |

All kernel objects compile clean (zero errors, zero warnings) for
`x86_64-unknown-none-elf`.

---

## Codex Dependencies Created

### `qos_vspace_t` — process.c must embed one per process

```c
/* In qos_process_t (to be defined in kernel/src/thread.c by Codex): */
typedef struct qos_process {
    /* ... */
    qos_vspace_t vspace;   /* virtual address space — init with qos_vspace_init() */
    /* ... */
} qos_process_t;
```

Process creation sequence:
1. `qos_vspace_init(&proc->vspace, 1, 0x7FFFFFFF)` — user space
2. `qos_x86_64_pml4_create(&proc->vspace.pml4_phys)` — create PML4
3. `qos_x86_64_pml4_copy_kernel(proc->vspace.pml4_phys)` — share kernel mapping
4. `qos_cell_attach_process(cell_cap, proc->object_id)` — register with cell

### `qos_cell_root_cap()` — process creation should use root cell

When creating the first kernel process, pass `qos_cell_root_cap()` as the
cell capability to `qos_cell_attach_process`.

---

## Current File Ownership

| File | Owner | Status |
|------|-------|--------|
| `kernel/src/vmem.c` | Claude | Complete |
| `kernel/include/qos/kernel/vmem.h` | Claude | Complete |
| `kernel/arch/x86_64/vmem.c` | Claude | Complete |
| `kernel/include/qos/kernel/x86_64/vmem.h` | Claude | Complete |
| `kernel/src/area.c` | Claude | Complete |
| `kernel/include/qos/kernel/area.h` | Claude | Complete |
| `kernel/src/cell.c` | Claude | Complete |
| `kernel/include/qos/kernel/cell.h` | Claude | Complete |
| `tests/vmem_test.c` | Claude | 37/37 pass |
| `tests/area_test.c` | Claude | 22/22 pass |
| `tests/cell_test.c` | Claude | 98/98 pass |
| `kernel/arch/x86_64/context_switch.S` | Codex | in_progress |
| `kernel/include/qos/kernel/thread.h` | Codex | in_progress |
| `kernel/src/thread.c` | Codex | in_progress |
