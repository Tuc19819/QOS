# First User Entry

Updated: 2026-03-22

This slice adds the first concrete x86_64 CPL3 entry path for QOS bring-up.

## What Exists Now

The bootstrap path no longer stops at "a process has mapped pages". It now also
creates:

- a minimal executable user code page
- a userspace thread object named `init-user`
- a bound launch record on that thread
- a bootstrap kernel-thread handoff path that can drop to CPL3 with `iretq`

## Launch Record

`qos_thread_t` now carries a `qos_thread_user_launch_t`:

```c
typedef struct qos_thread_user_launch {
    uint64_t rip;
    uint64_t rsp;
    uint64_t rflags;
    uint64_t rdi;
    uint64_t rsi;
    uint64_t cr3;
} qos_thread_user_launch_t;
```

That is populated through `qos_thread_bind_user_entry(...)`.

For the bootstrap thread:

- `rip` = user virtual address of the minimal code page
- `rsp` = `manifest.user_stack_top`
- `rdi` = manifest user virtual address
- `rsi` = manifest size
- `cr3` = active boot CR3 for this interim bring-up step

## Important Interim Constraint

This is a real CPL3 privilege drop, but it is not yet the final address-space
isolation design.

Because the kernel is still relying on boot-time low mappings, switching to the
process's private PML4 is not safe yet. The bootstrap user pages are therefore
mirrored into the currently active CR3, and the first user launch uses that
active CR3.

That means:

- privilege separation is real for this slice
- the bootstrap process's private PML4 exists, but is not yet used for live
  execution
- full per-process address-space isolation is still blocked on VM bring-up

## Minimal User Image

The first user page is intentionally tiny:

- `pause`
- `jmp $-2`

This gives a stable CPL3 loop without introducing a syscall ABI at the same
time as privilege transition.

## Flow

```mermaid
flowchart TD
    A[qos_kernel_main] --> B[create init process]
    B --> C[map manifest page]
    B --> D[map user stack]
    B --> E[map user code page]
    E --> F[create init-user thread object]
    F --> G[bind launch record]
    G --> H[resume init-user thread state]
    H --> I[schedule bootstrap kernel thread]
    I --> J[qos_thread_enter_user]
    J --> K[iretq to CPL3]
```

## Why This Matters

This is the closest point yet to the real-machine threshold:

- QOS now has a defined first user code page
- the thread object model and the bootstrap ABI are connected
- the missing pieces are no longer conceptual; they are low-level VM and
  syscall-return mechanics

## Next Step

The next architecture step is to remove the active-CR3 mirroring compromise:

1. make process PML4s safe for kernel re-entry
2. enter user mode on the process's own CR3
3. add the first real user-to-kernel syscall path

That is the point where repeated x86 boot-debug loops become mandatory rather
than optional.
