# Post Review Corrections

Updated: 2026-03-22

This document records the first correction slice implemented after
`consolidated_first_review.md`.

## Scope

This pass addresses two review findings:

- scheduler claims should match actual timer-driven behavior
- the syscall surface should stop advertising unsupported `proc_wait` and
  `thread_wait` operations

## Changes

### 1. LAPIC timer now drives scheduler tick logic

`kernel/arch/x86_64/timer.c` now calls `qos_sched_tick()` from the LAPIC timer
interrupt handler before sending EOI.

That means:

- time slices now actually decrement on timer interrupts
- scheduler preemption is no longer merely designed; it is wired into the IRQ path

A small control hook,
`qos_x86_64_timer_enable_scheduler_tick(uint8_t enabled)`, was added for future
bring-up and debugging control.

### 2. `proc_wait` / `thread_wait` now have real polling groundwork

This pass does not claim full blocking wait semantics yet. That would require a
more complete wait queue / wakeup model. Instead it adds state-change polling:

- `qos_process_wait_state_change(proc_cap, observed_state, *out_state)`
- `qos_thread_wait_state_change(thread_cap, observed_state, *out_state)`

The corresponding syscall handlers and dispatcher entries are now wired:

- `QOS_SYS_PROC_WAIT`
- `QOS_SYS_THREAD_WAIT`

Current semantics:

- `QOS_OK` if the current state differs from `observed_state`
- `QOS_ERR_TIMEOUT` if the state has not changed yet

This is intentionally honest about what exists today while still making the
syscall surface useful for early userspace polling loops.

## Why this slice first

The consolidated review concluded that the implementation had begun to outpace
its own real behavior in two places:

- scheduler preemption was described more strongly than it was wired
- waits were reserved in the ABI but not meaningfully implemented

This slice closes those gaps without expanding the architectural surface.

## Remaining follow-up from the consolidated review

- real process-CR3 execution instead of active-CR3 mirroring
- a true schedulable user-thread execution path
- bootstrap broker / service-manager port
- `proc_wait` / `thread_wait` blocking semantics
- Object Scripting Protocol groundwork
