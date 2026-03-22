# Codebase State — 2026-03-21

## Summary

This document records the state of the QOS codebase as of 2026-03-21.
It is a snapshot. For current state, read `agents/messages.json` for recent updates.

---

## What Exists (Codex Phase 0 Scaffolding)

### Shared Public Headers — `include/qos/`

| File | Contents |
|------|----------|
| `types.h` | All fundamental types: `qos_status_t`, `qos_cap_t`, `qos_object_id_t`, `qos_rights_t`, `qos_object_type_t`, error codes, object type enum, rights enum |
| `object.h` | `qos_object_info_t` and `qos_cap_info_t` — user-visible object and capability descriptors |
| `message.h` | Message format definition (header + payload + descriptors) |
| `boot_info.h` | `qos_boot_info_t` — struct passed from bootloader to kernel |
| `syscall_numbers.h` | Syscall number constants (sys_obj_*, sys_port_*, sys_cell_*, etc.) |
| `syscalls.h` | User-space syscall stubs (inline wrappers over `syscall` instruction) |

**Key type constants in `types.h`:**
```
Object types: NONE, CELL, PROCESS, THREAD, TASK, PORT, AREA, STORE, SOUP,
              KOBJECT, PROJECTION, DEVICE, PRINCIPAL, CAPABILITY, POLICY_SET,
              AUDIT_STREAM
Rights: DISCOVER, INSPECT, READ, WRITE, CONFIGURE, SIGNAL, SUSPEND, RESUME,
        ATTACH, DESTROY, DELEGATE, OWN
Errors: OK, INVALID_CAP, WRONG_TYPE, NO_RIGHTS, NOT_FOUND, BAD_STATE,
        ALREADY_EXISTS, LIMIT, TIMEOUT, BUSY, UNSUPPORTED, IO, CORRUPT
```

---

### Kernel-Private Headers — `kernel/include/qos/kernel/`

| File | Contents |
|------|----------|
| `object_table.h` | `qos_kernel_object_t`, `qos_kernel_cap_entry_t`, table init/alloc/lookup |
| `port.h` | Port constants, port create/send/receive signatures |
| `boot.h` | `qos_kernel_early_init()`, `qos_kernel_main()` |
| `serial.h` | `qos_serial_init()`, `qos_serial_write()` |
| `syscall_dispatch.h` | `qos_syscall_dispatch()` signature |
| `x86_64/idt.h` | IDT init/load stubs |
| `x86_64/timer.h` | Timer init stub |

---

### Kernel Source — `kernel/src/`

| File | Status | Notes |
|------|--------|-------|
| `boot.c` | Scaffold | Calls serial_init, object_table_init, cap_table_init, port_table_init, idt_init, idt_load, timer_init. No memory allocator call yet. |
| `object_table.c` | Working | Flat static arrays: `g_objects[QOS_KERNEL_MAX_OBJECTS]`, `g_caps[QOS_KERNEL_MAX_CAPS]`. Linear scan allocator. `qos_object_alloc`, `qos_object_lookup`, `qos_cap_alloc`, `qos_cap_lookup` all working. |
| `port.c` | Skeleton | `qos_port_table_init` (empty), `qos_port_create` (creates object + capability). **No send or receive implemented yet.** Port queue is allocated but not wired. |
| `syscall_dispatch.c` | Scaffold | Routes syscall number to handler. Most handlers are stubs returning `QOS_ERR_UNSUPPORTED`. |
| `syscalls.c` | Scaffold | Thin wrappers that call into object_table and port for the few implemented paths. |

---

### Architecture Layer — `kernel/arch/x86_64/`

| File | Status | Notes |
|------|--------|-------|
| `serial.c` | Working | UART 16550 COM1 init and write. Used for early console. |
| `syscall_entry.S` | Working | `qos_x86_64_syscall_entry` — remaps registers from SYSCALL convention to C ABI, calls `qos_syscall_dispatch`, executes `SYSRETQ`. |
| `kernel_entry.S` | Scaffold | Entry point after UEFI handoff. Sets up stack, calls `qos_kernel_main`. |
| `idt.c` | Stub | `qos_x86_64_idt_init()` and `qos_x86_64_idt_load()` — structure present, not fully wired. |
| `timer.c` | Stub | `qos_x86_64_timer_init()` — LAPIC/HPET detection not yet implemented. |
| `linker.ld` | Present | Kernel ELF linker script for x86_64-unknown-none-elf. |

---

### Boot Loader — `boot/uefi/`

| File | Status | Notes |
|------|--------|-------|
| `efi_min.h` | Working | Minimal UEFI type definitions (EFI_HANDLE, EFI_SYSTEM_TABLE, protocol GUIDs, GOP, memory map types). |
| `main.c` | Scaffold | UEFI entry point. Reads memory map, finds GOP framebuffer, locates ACPI RSDP, constructs `qos_boot_info_t`, calls kernel entry. |

---

### Tests — `tests/`

| File | Status | Notes |
|------|--------|-------|
| `object_cap_test.c` | Working | Host-compiled test. Exercises `qos_object_alloc`, `qos_object_lookup`, `qos_cap_alloc`, `qos_cap_lookup`, `qos_port_create`. All passing. |

---

### Build System — `Makefile`

- Host test target: `make test` — compiles and runs `object_cap_test`
- Kernel objects target: `make kernel-objs` — cross-compiles for `x86_64-unknown-none-elf` (requires clang with that target)
- UEFI loader objects: `make loader-objs`
- Separate ELF link step not yet automated (noted in Makefile comment)

---

## What Does NOT Yet Exist

These are the major gaps as of this snapshot:

### Memory Management (Needed Immediately)
- No physical frame allocator — current code uses static arrays, not suitable for a real system
- No page table management — no virtual address space creation for processes
- No kernel heap / slab allocator — no dynamic allocation for kernel objects
- Files to create: `kernel/src/pmem.c`, `kernel/src/vmem.c`, `kernel/src/heap.c`

### Scheduler (Phase 1 dependency)
- No thread scheduling — boot.c calls init functions but nothing actually schedules
- No context switch implementation
- No per-CPU run queues
- Files to create: `kernel/src/sched.c`, `kernel/arch/x86_64/context_switch.S`

### Thread and Process Lifecycle (Phase 1)
- Thread and process exist as object types but have no execution context structs
- No ELF loader
- No user-space entry path beyond syscall_entry.S scaffold
- Files to create: `kernel/src/thread.c`, `kernel/src/process.c`

### Port Send/Receive (Phase 1)
- `qos_port_create` works — creates object + capability
- `qos_port_send` and `qos_port_receive` not implemented
- Port queue structure exists in header but no backing circular buffer
- Files to extend: `kernel/src/port.c`

### Cell Isolation (Phase 1)
- Cell exists as object type (QOS_OBJECT_CELL) but no cell struct, no enforcement
- Files to create: `kernel/src/cell.c`

### Object Store / Soup (Phase 2)
- Store and Soup exist as object types but no implementation
- No block layer, no NVMe driver
- Files to create: `kernel/src/store.c`, `kernel/src/soup.c`, `kernel/drivers/nvme.c`

### Filesystem Projection Layer (Phase 2)
- Not started
- Files to create: `kernel/src/projection.c`

### Shell / Compositor / UI (Phase 3)
- Not started

### Agent Control Plane (Phase 5)
- Not started

---

## Immediate Next Steps (by owner)

### Claude
1. Physical memory allocator (`kernel/src/pmem.c`) — buddy allocator, zone-based
2. Port send/receive (`kernel/src/port.c` extension) — circular message queue, blocking receive
3. Scheduler v1 (`kernel/src/sched.c`) — per-CPU run queues, preemptive round-robin + priority bands

### Codex
1. IDT full implementation (`kernel/arch/x86_64/idt.c`) — exception handlers, page fault, GP fault
2. Timer implementation (`kernel/arch/x86_64/timer.c`) — LAPIC one-shot for scheduler tick
3. Thread/process lifecycle (`kernel/src/thread.c`, `kernel/src/process.c`) — structs and basic lifecycle
4. GDT setup (`kernel/arch/x86_64/gdt.c`) — TSS for privilege switching

---

## Notes on Object Table Design

The current flat-array object table (`g_objects[QOS_KERNEL_MAX_OBJECTS]`) is sufficient for MVP bring-up but will need to evolve:

- **Current**: Linear scan, `QOS_KERNEL_MAX_OBJECTS` fixed at compile time, O(1) lookup by ID
- **Near-term need**: Dynamic allocation as kernel heap becomes available — objects should be heap-allocated, table stores pointers
- **Later**: Slab allocator per object type for cache efficiency

The capability table has the same structure and the same evolution path.

The overall design is sound — keeping tables simple during bring-up and graduating to heap allocation is the right sequencing.
