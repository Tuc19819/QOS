# QOS Bootstrap Threading

Updated: 2026-03-21

This note documents the first runnable thread path in QOS.

## What This Adds

QOS now has enough scheduler integration to switch from the boot CPU's initial
kernel context into a real kernel thread object.

Current pieces:

- `kernel/arch/x86_64/context_switch.S`
- `kernel/src/thread.c`
- `kernel/include/qos/kernel/thread.h`
- `kernel/src/boot.c`

## Flow

```mermaid
flowchart TD
    A[qos_x86_64_kernel_entry] --> B[qos_kernel_main]
    B --> C[qos_kernel_early_init]
    C --> D[qos_sched_init]
    C --> E[qos_thread_table_init]
    B --> F[qos_thread_create_kernel]
    F --> G[qos_object_alloc QOS_OBJECT_THREAD]
    F --> H[build initial stack frame]
    B --> I[qos_thread_ready]
    B --> J[qos_sched_yield]
    J --> K[qos_arch_context_switch]
    K --> L[qos_kernel_bootstrap_thread]
```

## Thread Model In This Slice

The thread object embeds `qos_sched_thread_t` as its first field so it can be
handed directly to the scheduler without translation.

```mermaid
classDiagram
    class qos_thread_t {
        qos_sched_thread_t sched
        qos_object_id_t object_id
        qos_thread_entry_t entry
        uint8_t in_use
        uint8_t stack[16384]
    }
```

This is intentionally minimal:

- kernel threads only
- static thread pool
- fixed 16 KiB stacks
- no process or address-space attachment yet
- no argument-passing bridge yet

## Initial Stack Layout

The first switch into a new thread uses the scheduler's documented
callee-saved-register convention.

```mermaid
flowchart LR
    A[lowest address] --> B[r15 = 0]
    B --> C[r14 = 0]
    C --> D[r13 = 0]
    D --> E[r12 = 0]
    E --> F[rbx = 0]
    F --> G[rbp = 0]
    G --> H[entry function]
    H --> I[qos_thread_exit_trap]
```

`qos_arch_context_switch` restores the saved registers and executes `ret`,
which lands in the entry function. If the entry function returns, execution
falls into `qos_thread_exit_trap`, which halts.

## Why This Matters For Installability

A bootable image is not enough for an MVP machine test. The kernel also needs
to demonstrate that it can:

1. initialize its core subsystems
2. create a schedulable thread object
3. switch into that thread

This slice is the first concrete step from "boots and prints" toward
"boots and runs kernel work."

## What Is Still Missing Before Installer Work Is Worthwhile

- GDT/TSS setup
- process objects
- virtual memory and address spaces
- a first user-space bootstrap path
- artifact linking on a host with `ld.lld` and `lld-link`
- an EFI image assembly step
