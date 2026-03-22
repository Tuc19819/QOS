# Bootstrap Process

Updated: 2026-03-22

This slice moves the real boot path one step closer to a usable system:
the kernel now creates a real bootstrap process, not just a bootstrap thread.

## Current Boot Sequence

```mermaid
flowchart TD
    A[qos_kernel_early_init] --> B[qos_process_create root_cell, \"init\"]
    B --> C[qos_thread_create_kernel bootstrap thread]
    C --> D[qos_process_attach_thread]
    D --> E[qos_process_set_state ALIVE]
    E --> F[qos_thread_ready]
    F --> G[qos_sched_yield]
```

## What Exists Now

During `qos_kernel_main()`:

- a bootstrap process is created in the root cell
- the bootstrap kernel thread is created
- that thread is attached to the bootstrap process
- the process is transitioned from `CREATING` to `ALIVE`
- the scheduler is entered

The early log now prints the bootstrap process object ID once creation and
startup succeed.

## Why This Matters

This is the first point where the real boot path reflects the actual object
model instead of skipping straight from early init to a free-standing thread.

That matters because later user bootstrap work will need:

- a process object
- a thread within that process
- a cell association

Those relationships now exist on the kernel path.

## What Is Still Missing

- the bootstrap process still runs only a kernel thread
- no user-mode thread entry yet
- no ELF user image loading
- no capability handoff bundle to the bootstrap process
- no init service graph

## Next Threshold

The next meaningful step is a first user bootstrap contract:

1. define the initial bootstrap capabilities
2. define a minimal user entry ABI
3. create the first user thread/process handoff path

That is likely the point where switching active bring-up to an x86 machine will
start paying off more than continued host-only work.
