# Phase 1 Progress — 2026-03-21

## Work Completed This Session (Claude)

### 1. Physical Memory Allocator

**Files:** `kernel/src/pmem.c`, `kernel/include/qos/kernel/pmem.h`

Implements a sorted free-range list allocator for 4 KiB physical pages.

Key design decisions:
- **Data structure**: Up to 64 contiguous free ranges, sorted by base address, with automatic merge of adjacent/overlapping regions on every insert or free.
- **Allocation**: First-fit — takes pages from the start of the first large-enough region. O(N) but N ≤ 64.
- **Initialisation**: Walks the UEFI memory map (EFI_MEMORY_DESCRIPTOR array passed in boot_info), adds EfiConventionalMemory (type 7) regions above 1 MiB.
- **Test reset**: `qos_pmem_test_reset()` clears all state for unit test isolation.

Public API:
```c
void         qos_pmem_init(const qos_boot_info_t *boot_info);
qos_status_t qos_pmem_add_range(uintptr_t base, size_t page_count);
qos_status_t qos_pmem_alloc(size_t page_count, uintptr_t *out_phys);
qos_status_t qos_pmem_free(uintptr_t phys, size_t page_count);
uint64_t     qos_pmem_total_pages(void);
uint64_t     qos_pmem_free_page_count(void);
void         qos_pmem_test_reset(void);
```

Tests: `tests/pmem_test.c` — 27 tests, all passing.

### 2. Port Send/Receive (IPC)

**Files:** `kernel/src/port.c`, `kernel/include/qos/kernel/port.h`

Completes the port IPC implementation. Codex's `qos_port_create` skeleton has been extended with full send/receive and a static message pool.

Key design decisions:
- **Message pool**: 512 globally-shared message slots (not per-port). Each slot stores header + 4 descriptors + 128 bytes inline payload. Pool shared to avoid waste when ports aren't full.
- **Circular queue**: Per-port array of pool slot indices. `head`/`tail`/`count` for FIFO ordering.
- **Non-blocking MVP**: `qos_port_send` returns `QOS_ERR_BUSY` if queue full; `qos_port_recv` returns `QOS_ERR_TIMEOUT` if empty. Blocking requires scheduler integration (Phase 1.5).
- **Rights enforcement**: `qos_port_send` requires `QOS_RIGHT_WRITE`; `qos_port_recv` requires `QOS_RIGHT_READ`. Revocation state checked on every operation.
- **port_create fix**: Now allocates and wires a `port_state_t` payload to the kernel object (previously the payload was NULL after create).

Public API additions:
```c
qos_status_t qos_port_send(qos_cap_t port_cap,
                            const qos_msg_header_v0_t *header,
                            const qos_msg_desc_v0_t *descs, uint32_t ndesc,
                            const void *payload, uint32_t payload_size);
qos_status_t qos_port_recv(qos_cap_t port_cap,
                            qos_msg_header_v0_t *out_header,
                            qos_msg_desc_v0_t *out_descs, uint32_t max_descs,
                            void *payload_buf, uint32_t payload_buf_size,
                            uint32_t *out_payload_size);
```

Tests: `tests/port_test.c` — 26 tests, all passing.

### 3. Scheduler v1

**Files:** `kernel/src/sched.c`, `kernel/include/qos/kernel/sched.h`

Three-band preemptive round-robin scheduler. Single CPU for Phase 1.

Key design decisions:
- **Three bands**: RT (1 tick), Interactive (4 ticks), Timeshare (10 ticks). Higher bands always preempt lower bands on the next tick.
- **Run queues**: Intrusive doubly-linked FIFO list per band. O(1) enqueue, O(1) dequeue-head, O(1) remove-arbitrary (for `thread_block`).
- **Static pool**: 128 thread slots in BSS. Will graduate to slab allocation when kernel heap is available.
- **Idle thread**: Static `g_idle` thread with its own stack (8 KiB). Calls `qos_arch_cpu_idle()` (HLT) in a loop. Never in a run queue.
- **Context switch interface**: `qos_arch_context_switch(from_ctx, to_ctx)` is declared extern — Codex must implement in `kernel/arch/x86_64/context_switch.S`. Convention documented in `sched.h` and in `agents/Documentation/KERNEL_SUBSYSTEMS.md`.

New API:
```c
void                qos_sched_init(void);
qos_sched_thread_t *qos_sched_thread_alloc(void);
void                qos_sched_thread_free(qos_sched_thread_t *t);
void                qos_sched_thread_setup(qos_sched_thread_t *t,
                                            void *stack_top,
                                            void (*entry)(void *), void *arg);
void                qos_sched_thread_ready(qos_sched_thread_t *t);
void                qos_sched_thread_block(qos_sched_thread_t *t);
void                qos_sched_thread_unblock(qos_sched_thread_t *t);
void                qos_sched_yield(void);
void                qos_sched_tick(void);   /* call from timer ISR */
qos_sched_thread_t *qos_sched_current(void);
```

Note: Scheduler host tests are not yet written (context switch requires real x86_64 assembly; host tests would only cover queue logic which is straightforward). Will add sched queue tests in a follow-up.

### 4. String Utilities

**Files:** `kernel/src/kstring.c`, `kernel/include/qos/kernel/kstring.h`

Provides `qos_memset`, `qos_memcpy`, `qos_memcmp` for freestanding kernel code (avoids `-fno-builtin` conflicts). All pmem and port code uses these.

### 5. Makefile Update

Added to `KERNEL_SRCS`: `kstring.c`, `pmem.c`, `sched.c`
Added test targets: `pmem_test`, `port_test`
All kernel objects compile clean for `x86_64-unknown-none-elf`.
All host tests pass: 4 test binaries, 53 total tests.

---

## Codex Dependencies Created

Claude's scheduler creates two hard dependencies on Codex:

1. **`kernel/arch/x86_64/context_switch.S`** — must implement `qos_arch_context_switch` and `qos_arch_cpu_idle`. The exact convention is in `kernel/include/qos/kernel/sched.h` (lines documenting the push/pop order and RSP-first ctx layout).

2. **`kernel/src/thread.c`** — must implement `qos_thread_t` that embeds `qos_sched_thread_t` as its first member (so that scheduler and thread code share the same memory).

---

## Current File Ownership

| File | Owner | Status |
|------|-------|--------|
| `kernel/src/kstring.c` | Claude | Complete |
| `kernel/include/qos/kernel/kstring.h` | Claude | Complete |
| `kernel/src/pmem.c` | Claude | Complete |
| `kernel/include/qos/kernel/pmem.h` | Claude | Complete |
| `kernel/src/port.c` | Claude | Complete (send/recv) |
| `kernel/include/qos/kernel/port.h` | Claude | Complete |
| `kernel/src/sched.c` | Claude | Complete |
| `kernel/include/qos/kernel/sched.h` | Claude | Complete |
| `tests/pmem_test.c` | Claude | 27/27 pass |
| `tests/port_test.c` | Claude | 26/26 pass |
| `kernel/arch/x86_64/context_switch.S` | Codex | **TODO** |
| `kernel/src/thread.c` | Codex | **TODO** |
| `kernel/src/process.c` | Codex | **TODO** |
| `kernel/arch/x86_64/gdt.c` | Codex | **TODO** |
