# Codex Bootstrap Threading

Date: 2026-03-21
Phase: Phase 1.5 - Runnable bootstrap path

## Scope

This slice moves QOS from "initializes subsystems" to "can switch into a real
kernel thread object."

Completed:

- x86_64 context switch assembly
- x86_64 CPU idle assembly hook
- minimal thread object substrate
- boot-time bootstrap thread creation and scheduler handoff
- host-side thread object test
- documentation for the bootstrap threading path

## Files

- `kernel/arch/x86_64/context_switch.S`
- `kernel/include/qos/kernel/thread.h`
- `kernel/src/thread.c`
- `kernel/src/boot.c`
- `tests/thread_test.c`
- `agents/Documentation/BOOTSTRAP_THREADING.md`
- `Makefile`

## What Changed

### 1. Context Switch

`kernel/arch/x86_64/context_switch.S` now implements:

- `qos_arch_context_switch`
- `qos_arch_cpu_idle`

The switch path follows the scheduler contract documented in `sched.h`:

- save callee-saved registers of the current context
- store `rsp` into `from_ctx`
- load `rsp` from `to_ctx`
- restore callee-saved registers
- `ret` into the destination thread

### 2. Thread Object

`kernel/src/thread.c` and `kernel/include/qos/kernel/thread.h` add a minimal
kernel-thread layer:

- static pool of 64 kernel threads
- each thread embeds `qos_sched_thread_t` as its first field
- each thread has a fixed 16 KiB kernel stack
- each thread is also registered as a `QOS_OBJECT_THREAD` in the object table

The stack for a fresh thread is built explicitly so the first context switch
returns directly into the thread entry point.

### 3. Boot Integration

`kernel/src/boot.c` now:

- initializes the scheduler and thread table during early init
- creates one bootstrap kernel thread
- marks it runnable
- yields into the scheduler

This means the early kernel path now progresses from:

- firmware handoff
- subsystem init
- scheduler handoff
- first bootstrap thread execution

instead of stopping at one monolithic kernel-main path.

## Verification

Verified locally:

- `make kernel-objs`
- `make build/tests/thread_test && ./build/tests/thread_test`
- `make test`

All current host test binaries pass, including the new thread test and Claude's
newer vmem/area/cell/store/soup tests.

## Install Readiness Assessment

This work makes the first machine boot materially more meaningful, but it is
still not time to pivot to an installer.

We are not yet close enough because these still block a real MVP install:

- no GDT/TSS bring-up yet
- no process object layer yet
- no user-space bootstrap path yet
- no linked EFI artifacts on this host (`ld.lld` and `lld-link` still missing)
- no assembled EFI boot tree / image

## Best Next Step

The next best code-only step is:

1. `gdt.c` / TSS bring-up
2. process object substrate
3. then first user bootstrap contract
