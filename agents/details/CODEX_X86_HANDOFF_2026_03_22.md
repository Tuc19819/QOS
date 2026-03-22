# Codex x86 Handoff 2026-03-22

## Current State

The repository has reached the point where the remaining bootstrap correction
is no longer honestly verifiable from host-side structure work alone.

Implemented and already synced before this handoff:

- scheduler tick wired from LAPIC timer interrupt
- polling `proc_wait` and `thread_wait` syscall support
- bootstrap broker groundwork via seeded bootstrap port capability
- first CPL3 diagnostic entry path
- plan review and consolidated findings

The active architectural state is now:

- the first CPL3 path exists
- it is diagnostic only
- userspace bootstrap is not yet complete

## Why Work Stops Here

The remaining correction is:

- replace the bootstrap active-CR3 shortcut with real process-CR3 execution

That is now blocked on real x86_64 bring-up because:

- the kernel is still linked low at `1 MiB`
- the VM code still assumes an identity-mapped boot kernel
- process PML4s currently inherit only upper-half kernel entries

Relevant files:

- [kernel/arch/x86_64/linker.ld](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/linker.ld)
- [kernel/arch/x86_64/vmem.c](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/vmem.c)
- [kernel/src/process.c](/Volumes/ThunderBlade/QOS/kernel/src/process.c)
- [kernel/src/boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c)
- [agents/Documentation/REAL_PROCESS_CR3_TRANSITION.md](/Volumes/ThunderBlade/QOS/agents/Documentation/REAL_PROCESS_CR3_TRANSITION.md)

## Immediate Next Tasks On x86_64

1. Introduce a stable higher-half or otherwise separated kernel mapping model.
2. Make interrupt, exception, and scheduler re-entry valid on a process CR3.
3. Replace the bootstrap user-thread CR3 bind in `boot.c` with the process
   vspace PML4.
4. Validate the new path in QEMU.
5. Then validate it on a real x86_64 machine.

## Coordination Guidance

Claude should treat the current first-CPL3 path as diagnostic only and should
not add more code that depends on the active-CR3 shortcut.

Codex should resume from the mapping-model change first, not from more
bootstrap ABI or scheduler polish.
