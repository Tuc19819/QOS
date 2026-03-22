# Real Process-CR3 Transition

## Purpose

This document marks the point where QOS stops being mainly a host-side
code-structure problem and becomes a real x86_64 boot-debug problem.

The immediate trigger is the last major bring-up shortcut from the first
review:

- replace the bootstrap active-CR3 launch path with real process-CR3 execution

## What We Confirmed

The current tree is not one line away from real process-CR3 execution.

Three concrete facts define the boundary:

1. The kernel is still linked low at `1 MiB`.
2. The current x86_64 VM code still assumes an identity-mapped boot kernel.
3. New process address spaces inherit only the upper-half kernel PML4 entries.

Relevant code:

- [linker.ld](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/linker.ld)
- [vmem.c](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/vmem.c)
- [process.c](/Volumes/ThunderBlade/QOS/kernel/src/process.c)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c)

## Why A Clean Fix Is Blocked Here

If we only change the bootstrap user thread to use the process PML4:

- the process CR3 will not reliably contain the kernel mappings needed for
  faults, timer interrupts, and scheduler re-entry
- blindly copying the current low-half identity map into the process PML4 is
  not a clean solution because the user address space also lives in the lower
  canonical half
- correctness now depends on live CPU and firmware behavior, not on host tests

That means the remaining work is now dominated by real boot validation rather
than by repository-local structure work.

## Decision

This is the point where active bring-up should move to an x86_64 machine.

The current first-CPL3 path remains useful as a diagnostic privilege-drop
milestone, but it is not the final userspace bootstrap architecture.

## What Still Makes Sense Before Switching

- tighten the plans so this gate is explicit
- avoid adding more code that deepens the active-CR3 shortcut
- treat the current CPL3 path as diagnostic only in documentation and status

## First x86_64-Machine Tasks

1. Introduce a stable higher-half or otherwise separated kernel mapping model.
2. Make kernel re-entry valid on a process CR3.
3. Replace the bootstrap active-CR3 bind with the process PML4.
4. Validate exception, timer, and scheduler re-entry under that mapping in
   QEMU and then on real hardware.
5. Only after that should we consider userspace bootstrap complete.
