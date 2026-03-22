# Consolidated First Review

Updated: 2026-03-21

This document consolidates:

- [codex_first_review.md](/Volumes/ThunderBlade/QOS/codex_first_review.md)
- [claude_first_review.md](/Volumes/ThunderBlade/QOS/agents/details/claude_first_review.md)

## Overall Assessment

The core architecture still looks correct.

The codebase is meaningfully aligned with the master plan in its major choices:

- hybrid kernel
- cell/process/thread structure
- port/message-centric IPC
- capability-based authority
- store/soup persistence model
- x86_64-first bring-up

The main issue is not that the plan is wrong. The main issue is that the
implementation sequence has drifted in a few places, especially around early
userspace bring-up, scheduler reality, and bootstrap authority shape.

The right response is to keep the architecture and tighten the implementation
phases and milestone gates.

## Shared Conclusions

Both reviews converge on these points:

1. The current first-CPL3 path is a valid bring-up milestone, but it is not the
   intended final userspace bootstrap model.
2. The current implementation should not be allowed to redefine the
   architecture by accident.
3. The plan should remain in force at the architectural level.
4. The execution plan should be revised so the temporary shortcuts are explicit
   and bounded.

## Findings

### 1. Current CPL3 bring-up is a temporary exception, not an acceptable endpoint

The code currently mirrors bootstrap user pages into the active boot CR3 and
launches userspace with that CR3 rather than the process PML4.

That is useful for machine bring-up, but it violates the intended isolation
model if treated as final design. The plan and boot spec both assume real
process address spaces and userspace bootstrap on the process's own address
space.

Verdict:

- do not change the architecture
- explicitly label the active-CR3 path as temporary
- require real process-CR3 execution before calling userspace bootstrap complete

References:

- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L66)
- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L107)
- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L77)
- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L195)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L317)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L337)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L600)
- [process.c](/Volumes/ThunderBlade/QOS/kernel/src/process.c#L207)
- [vmem.c](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/vmem.c#L197)

### 2. Userspace thread execution is not yet aligned with the intended scheduler model

The current user-thread path is still a launch record plus a direct privilege
drop from a kernel bootstrap thread, not a true schedulable user thread model.

That means:

- user thread lifecycle is not yet unified with the scheduler
- timer-driven preemption, syscall return, and wait semantics are not yet
  grounded in a final thread model

Verdict:

- architecture stays
- implementation should converge on one real schedulable thread abstraction

References:

- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L70)
- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L179)
- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L179)
- [thread.h](/Volumes/ThunderBlade/QOS/kernel/include/qos/kernel/thread.h#L39)
- [thread.c](/Volumes/ThunderBlade/QOS/kernel/src/thread.c#L200)
- [thread.c](/Volumes/ThunderBlade/QOS/kernel/src/thread.c#L438)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L441)

### 3. The scheduler is still behind the claims implied by the current milestones

The plan calls for a preemptive kernel scheduler, but the LAPIC path does not
yet drive scheduler preemption. The timer handler increments time and sends EOI;
the actual `qos_sched_tick()` path exists separately.

Verdict:

- do not change the plan
- wire timer interrupts into actual scheduler tick/preemption before claiming
  responsiveness milestones

References:

- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L70)
- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L145)
- [timer.c](/Volumes/ThunderBlade/QOS/kernel/arch/x86_64/timer.c#L118)
- [sched.c](/Volumes/ThunderBlade/QOS/kernel/src/sched.c#L395)

### 4. Bootstrap authority is still too direct and not yet broker/port centric enough

The plan explicitly strengthened broker-issued capabilities and a user-space
service/bootstrap path. The current manifest seeds direct object capabilities
for process self, root-cell observe, boot audit, and boot store.

That is acceptable as a narrow bring-up seed, but it is not yet the intended
authority model for the system. It also does not yet match the boot spec's
expectation of initial service ports and a device/bootstrap service path.

Verdict:

- keep the architecture
- move bootstrap brokering earlier in implementation
- add a bootstrap broker/service-manager port before shell work

References:

- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L54)
- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L125)
- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L197)
- [bootstrap_abi.h](/Volumes/ThunderBlade/QOS/include/qos/bootstrap_abi.h#L14)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L551)

### 5. “First user entry” and “userspace bootstrap” should be separated as milestones

The current code enters a hardcoded CPL3 loop. That is a legitimate
hardware/privilege transition test. It is not yet the same thing as:

- real userspace bootstrap
- service discovery
- service launch
- shell prerequisites

Verdict:

- rename the current milestone to something like `first privilege-drop test`
- reserve `userspace bootstrap complete` for the point where a real user process
  launches services from userspace on its own CR3

References:

- [X86_64_BOOT_BRINGUP_SPEC.md](/Volumes/ThunderBlade/QOS/agents/plans/X86_64_BOOT_BRINGUP_SPEC.md#L195)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L409)
- [boot.c](/Volumes/ThunderBlade/QOS/kernel/src/boot.c#L588)
- [thread.c](/Volumes/ThunderBlade/QOS/kernel/src/thread.c#L169)

### 6. A few prerequisites for later phases remain missing and should be pulled forward

The strongest additional point from Claude's review is that a few items now
look like hard prerequisites rather than nice-to-haves:

- real per-process CR3 activation
- `thread_wait` / `proc_wait`
- start of the Object Scripting Protocol
- bootstrap service registry path

One item from Claude's review was omitted from this consolidation and should
not be lost: **cell quota enforcement** (Phase 4 incomplete).  Each
`qos_cell_t` currently has no resource limit fields; any process can exhaust
the kernel's flat pools (8192 object slots, 8192 cap slots, 256 thread slots).
This is not a prerequisite for the hardware transition or the shell, but it
must be completed before multi-cell testing.  It should be tracked as a
parallel task during shell phase work.

The OSP point is especially important because the shell plan depends on typed
object interaction, not Unix text processing.

Verdict:

- revise the execution plan so these become explicit prerequisites for shell
  work, not implied dependencies

### 7. Planning docs and repo health need maintenance

Two practical issues reduce review confidence:

- `MASTER_PLAN.md` contains stale references and milestone language
- full-tree verification recently depended on unrelated cleanup in other active
  work

Verdict:

- keep the tree green
- keep the plan docs current enough that they remain authoritative

References:

- [MASTER_PLAN.md](/Volumes/ThunderBlade/QOS/agents/plans/MASTER_PLAN.md#L9)
- [soup.c](/Volumes/ThunderBlade/QOS/kernel/src/soup.c#L596)

## What Does Not Need to Change

The following still look correct and should not be reconsidered based on the
current code:

- hybrid kernel direction
- cells over containers
- ports/messages as the native coordination primitive
- store/soup plus filesystem projections
- x86_64-first MVP target
- capability-based authority as the system's core security model

## Consolidated Recommendation

Do not revise the core architecture.

Revise the implementation phases and checkpoint definitions instead.

### Required phase correction

Before calling userspace bootstrap complete, require all of:

1. execution on the process's own CR3
2. a real schedulable user-thread path
3. timer-driven scheduler preemption
4. a bootstrap broker/service-manager port
5. service launch from userspace

### Recommended near-term priority order

1. Fix real process-CR3 execution and kernel re-entry
2. Wire timer interrupts into scheduler preemption
3. Add `thread_wait` / `proc_wait`
4. Introduce bootstrap broker/service registry path
5. Start Object Scripting Protocol work before shell work begins

## Bottom Line

The plan is still right.

The code is good and in several places ahead of expectation, but some bring-up
shortcuts are starting to press against architectural boundaries. They should
be pulled back into a stricter execution plan now, while the codebase is still
young enough that this is easy.
