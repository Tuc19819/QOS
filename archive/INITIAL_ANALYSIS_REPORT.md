# Initial Operating System Analysis Report

## Executive Summary

This project should not build "the average modern OS with nicer branding." It should build a coherent new operating system that selects the best ideas from prior systems while refusing to inherit their ecosystem baggage by default.

The strongest direction from the code and documentation reviewed is:

- A **64-bit-only, message-first, capability-oriented hybrid OS**.
- A **cell-based isolation model** inspired more by FreeBSD jails than by Linux container stacks.
- A **primary object store** inspired by Newton soups and persistent heaps, with **filesystem projections** for interoperability and tooling.
- A **responsive UI/runtime model** influenced by Haiku's ports and loopers, but **without requiring one kernel thread per conceptual activity**.
- A **safe-by-default operating mode** with an explicitly separate **maintenance / omnipotent mode** to recover some of TempleOS's directness without adopting ring-0-only recklessness.
- A **shell architecture that treats window management, spatial navigation, and document/agent workflows as replaceable policy layers**, not kernel truths.
- An **agent-ready control plane** from the beginning: audited actions, rollback, remote orchestration, and edge/IoT participation are first-class requirements.

For the MVP, the first real hardware target should be **x86_64 with UEFI and ACPI**. That is the best practical choice because:

- TempleOS is explicitly x86_64-oriented at boot and execution time in [`Kernel/KStart64.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/KStart64.HC#L1) and [`Doc/Features.DD`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Doc/Features.DD#L5).
- Darwin/XNU actively contains both x86 and arm64 initialization paths in [`mach_init.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/libsyscall/mach/mach_init.c#L118) and machine-task variants in [`osfmk/arm64/machine_task.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/arm64/machine_task.c) and [`osfmk/i386/machine_task.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/i386/machine_task.c).
- Haiku maintains multiple architecture back ends, including [`arch/x86`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/src/system/kernel/arch/x86) and [`arch/arm64`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/src/system/kernel/arch/arm64), but the desktop and system maturity story is historically strongest on x86-class machines.
- FreeBSD has broad architecture coverage in [`sys/`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys), including `amd64`, `arm64`, `i386`, and `riscv`, which supports designing portability later without making portability the first blocker.

The recommended system architecture is:

- **Kernel**: hybrid, message-first, capability-based object model.
- **Isolation**: cells at the administrative boundary, processes/services inside cells, lightweight tasks inside processes.
- **Storage**: object-native persistent store plus file views.
- **IPC**: ports/messages and capability handles.
- **Scheduling**: preemptive kernel scheduler, async message loops, cheap user-space tasks/fibers.
- **UI**: compositor/shell protocol with pluggable shells.
- **Operations**: built-in agent control plane, edge orchestration, audit log, rollback.

This is the best direction because it captures:

- FreeBSD's coherence.
- Haiku's responsiveness.
- Darwin/Mach's explicit task/thread/IPC model.
- Newton's data model ambition.
- TempleOS's immediacy and understandability.
- Archy's document-centric and command-centric interaction ideas.

It rejects:

- Files as the only truth.
- containers-as-architecture.
- Unix compatibility as the first principle.
- window-manager policy as kernel design.
- unsafe global omnipotence as the normal mode.

## Introduction

The purpose of this analysis is not to decide which historical operating system is "best." The purpose is to determine which ideas remain strong when separated from ecosystem momentum, compatibility drag, and path dependence.

The question is not whether jails should have won over containers in the market. The question is whether a new operating system, built without existing market constraints, should adopt a jail-like primitive as its native administrative and isolation boundary.

The same standard applies to every major theme:

- Newton soups versus filesystems.
- Haiku-style thread-heavy responsiveness versus alternative concurrency designs.
- Unix safety versus TempleOS-style direct control.
- application-centric UI versus document-centric or agent-centric interaction.
- desktop-centric assumptions versus future edge and IoT control.

The desired result is a system that is natively fit for:

- personal computing,
- local automation,
- agentic workflows,
- edge nodes,
- controlled IoT orchestration,
- and long-term architectural clarity.

## Methods

This report is based on direct inspection of downloaded source trees and local research artifacts.

The code bases examined were:

- FreeBSD source tree
- Haiku source tree
- Darwin/XNU source tree
- TempleOS source tree
- Newton reverse-engineering framework and programmer references
- Archy source tree
- representative window manager implementations: i3, bspwm, xmonad, PaperWM

The analysis focused on five recurring questions:

1. What is the system's primary **unit of isolation**?
2. What is the system's primary **unit of data and persistence**?
3. What is the system's primary **unit of execution and responsiveness**?
4. What belongs in **core architecture** versus in **policy or shell layers**?
5. Which ideas remain useful for an **agentic and distributed future**?

Primary anchor files used in the analysis include:

- FreeBSD jail model in [`sys/sys/jail.h`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys/sys/jail.h#L182) and lifecycle logic in [`sys/kern/kern_jail.c`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys/kern/kern_jail.c#L108)
- FreeBSD user-facing jail orchestration in [`usr.sbin/jail/jail.c`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/usr.sbin/jail/jail.c#L84)
- Haiku ports/loopers in [`headers/os/app/Looper.h`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/headers/os/app/Looper.h#L25) and [`headers/os/kernel/OS.h`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/headers/os/kernel/OS.h#L122)
- Haiku kernel threading internals in [`src/system/kernel/thread.cpp`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/src/system/kernel/thread.cpp#L72)
- Haiku GUI process model in [`docs/develop/servers/app_server/process_management.rst`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/docs/develop/servers/app_server/process_management.rst#L7)
- XNU task/thread/IPC in [`osfmk/kern/task.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/kern/task.c#L238), [`osfmk/kern/thread.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/kern/thread.c#L188), and [`osfmk/ipc/ipc_kmsg.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/ipc/ipc_kmsg.c#L136)
- TempleOS scheduler and task system in [`Kernel/Sched.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/Sched.HC#L1) and [`Kernel/KTask.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/KTask.HC#L242)
- TempleOS filesystem and platform constraints in [`Kernel/BlkDev/FileSysRedSea.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/BlkDev/FileSysRedSea.HC#L58) and [`Doc/Features.DD`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Doc/Features.DD#L5)
- Newton object and persistence model in [`ObjectSystem.h`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ObjectSystem.h#L35), [`ReadMe.md`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ReadMe.md#L45), and [`Memory Manager/Heap.cc`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/Memory%20Manager/Heap.cc#L311)
- Archy document-centric design in [`archy_state.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/archy_state.py#L26) and [`text_viewer.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/text_viewer.py#L46)
- Window-management policy models in [`bspwm/src/tree.c`](/Volumes/ThunderBlade/QOS/research/window-managers/bspwm/src/tree.c#L43), [`xmonad/src/XMonad/StackSet.hs`](/Volumes/ThunderBlade/QOS/research/window-managers/xmonad/src/XMonad/StackSet.hs#L67), [`PaperWM/tiling.js`](/Volumes/ThunderBlade/QOS/research/window-managers/PaperWM/tiling.js#L43), and [`i3/src/manage.c`](/Volumes/ThunderBlade/QOS/research/window-managers/i3/src/manage.c#L106)

Scope note:

- Debian package sources have not yet been pulled, so Debian is not used here for code-backed architectural claims. It remains relevant for a later packaging and ecosystem-composition study. Current intake status is recorded in [`research/SOURCES.md`](/Volumes/ThunderBlade/QOS/research/SOURCES.md).

## Results And Analysis

### 1. Isolation: jails are closer to the right primitive than containers

FreeBSD's jail model is structurally strong because it is not "just process grouping." The kernel-level `struct prison` includes:

- parent/child relationships,
- process membership,
- cpuset association,
- optional private network stack (`pr_vnet`),
- root vnode,
- MAC label,
- per-jail limits and policy flags.

This is visible directly in [`sys/sys/jail.h`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys/sys/jail.h#L182), especially the fields from `pr_children` through `pr_vnet`, `pr_root`, `pr_cpuset`, `pr_label`, `pr_securelevel`, and `pr_allow`.

The implementation also treats jail lifecycle as a first-class kernel concern, including teardown through a dedicated taskqueue thread in [`kern_jail.c`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys/kern/kern_jail.c#L144). The presence of `prison0` as the host baseline in [`kern_jail.c`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys/kern/kern_jail.c#L108) reinforces that the model is hierarchical and coherent rather than bolted on.

The userland tooling in [`usr.sbin/jail/jail.c`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/usr.sbin/jail/jail.c#L84) shows the next important lesson: runtime composition belongs in orchestration, not in the kernel abstraction. Mounts, IP setup, VNET interfaces, and start/stop commands are coordinated there, not defined as the jail primitive itself.

Recommendation:

- The new OS should adopt a **cell** abstraction that is conceptually closer to a FreeBSD jail than to a Docker container.
- A cell should be the top-level administrative, security, and deployment boundary.
- Image formats, package layers, and developer workflows should remain **policy**, not **kernel ontology**.

Why this is better than container-first design:

- Containers are often an emergent stack of namespaces, cgroups, union filesystems, and runtime conventions.
- Jails are closer to a single coherent object.
- A new OS has no reason to reproduce Linux's layering accidents if a clearer primitive is available.

Mandate:

- **Do not make OCI/container semantics a kernel primitive.**
- **Do make cells a native object with network, storage, resource, and policy scope.**

### 2. Data model: pure files are too weak; pure soups are too risky; hybrid wins

Newton is the strongest evidence that a file-centric worldview is not inevitable. The reverse-engineered framework explicitly identifies:

- object references and tagged reference types in [`ObjectSystem.h`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ObjectSystem.h#L35),
- persistent store support in [`ReadMe.md`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ReadMe.md#L45),
- and persistent heaps that survive reboot in [`Memory%20Manager/Heap.cc`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/Memory%20Manager/Heap.cc#L311).

The Newton framework README is unusually valuable here because it states three directly relevant points:

- the store implementation is persistent and mmap-backed in [`ReadMe.md`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ReadMe.md#L45),
- some of the virtual-memory model is conceptually present but incomplete in host emulation in [`ReadMe.md`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ReadMe.md#L36),
- multitasking and state switching exist without relying on host platform tasks in [`ReadMe.md`](/Volumes/ThunderBlade/QOS/research/newton/newton-framework/ReadMe.md#L61).

This points to a crucial conclusion: data identity, persistence, and system programming do not need to be path-string-centered.

At the same time, TempleOS demonstrates the opposite pole: a direct, simple filesystem model via RedSea and FAT in [`Doc/Features.DD`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Doc/Features.DD#L19) and concrete filesystem initialization and formatting in [`FileSysRedSea.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/BlkDev/FileSysRedSea.HC#L58). That simplicity is valuable for debuggability and recovery.

The right answer is not to replace files everywhere with opaque databases. The right answer is:

- a **native object store** for system truth,
- plus **file projections** for interoperability, export, import, inspection, and tooling.

Recommended storage architecture:

- The canonical persistence layer should be an **object graph / collection store**.
- A **soup** should mean a durable typed collection with schema metadata, indexes, query support, replication metadata, and capability-controlled access.
- Files should be **views**, **exports**, or **mounted projections** over objects when needed.
- Source trees, build artifacts, and exchange formats can still live in filesystem projections.

Why this is the best solution:

- Agents work better with stable object identity, typed schemas, queryability, and event history than with raw pathname traversal.
- Humans still need inspectability, diffability, backup simplicity, and tool compatibility.
- Pure soup systems risk hidden state and poor operational transparency.
- Pure filesystem systems force applications and agents to reinvent structure above the storage layer.

Mandates:

- **Canonical system state must not be "just files in directories."**
- **Canonical system state must remain inspectable and exportable without bespoke tooling.**
- **Every object-store domain must have auditable schema and change history.**

### 3. Concurrency: Haiku is directionally right about responsiveness, but too thread-heavy as a universal model

Haiku's design is strong evidence that message-driven responsiveness matters. The API surface in [`headers/os/app/Looper.h`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/headers/os/app/Looper.h#L29) shows a system where a `BLooper` owns a message port, a thread, handlers, and loop control. The lower-level kernel API in [`headers/os/kernel/OS.h`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/headers/os/kernel/OS.h#L122) exposes ports as a first-class IPC primitive, alongside areas, teams, threads, and semaphores.

The app server documentation is explicit: when a `BApplication` starts, it creates a `BLooper` message port, registers with `app_server`, and the server creates an `AppMonitor` with its own thread in [`process_management.rst`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/docs/develop/servers/app_server/process_management.rst#L12). That is a deeply message-oriented system design.

The kernel threading implementation in [`src/system/kernel/thread.cpp`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/src/system/kernel/thread.cpp#L72) also shows a mature thread-centric kernel with global thread tables, caches, notifications, and dedicated stack machinery.

Conclusion:

- Haiku is right that **message loops and cheap concurrency improve desktop responsiveness**.
- Haiku is not the right blueprint if interpreted as "give everything its own kernel thread forever."

The problem with copying the model literally:

- heavy thread counts raise debugging complexity,
- synchronization bugs scale nonlinearly,
- agentic workloads will create far more background flows than a 1990s desktop model expected.

Recommended execution model:

- Keep **kernel threads** as a real primitive.
- Keep **ports/messages** as a real primitive.
- Build **user-space async runtimes / fibers / actors** above them for high fan-out concurrent work.
- Reserve dedicated kernel threads for true isolation, realtime work, blocking I/O, or CPU affinity needs.

Design choice:

- The OS should be **message-first and task-rich, not thread-naive**.

Mandates:

- **UI subsystems must be event/message driven.**
- **Agent and service runtimes must not require one kernel thread per logical activity.**
- **The scheduler must support interactive latency and bounded service quality, not just throughput.**

### 4. Safety versus control: TempleOS is a warning and a gift

TempleOS is valuable because it demonstrates how much directness modern systems have lost. It is also valuable because it shows what breaks when safety disappears.

The scheduler comments in [`Kernel/Sched.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/Sched.HC#L1) are revealing:

- tasks are in circular queues,
- scheduling is round-robin,
- task switching avoids address-space changes,
- the system is identity-mapped,
- tasks often yield voluntarily and poll.

The task implementation in [`Kernel/KTask.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/KTask.HC#L242) reinforces the directness: tasks are spawned with simple structures, inherited context, and explicit CPU targeting.

The feature summary in [`Doc/Features.DD`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Doc/Features.DD#L5) states the core design plainly:

- x86_64 only,
- ring-0 only,
- single address map,
- multitasking kernel with multicore support,
- no mode switching cost,
- direct access everywhere.

This yields three useful lessons:

1. Whole-system understandability is worth pursuing.
2. A unified toolchain/runtime/shell has real power.
3. Direct recovery and operator control matter.

It also yields three non-negotiable rejections:

1. Ring-0-only normal operation is unacceptable.
2. Identity-mapped shared trust for all workloads is unacceptable.
3. Poll-and-yield concurrency is unacceptable as a general system model.

Recommended synthesis:

- Keep a **safe default** with protection domains, capability controls, and strong auditability.
- Add a **maintenance mode** or **operator override domain** for recovery, forensic access, bring-up, and emergency control.
- Support **single-user deep control** without making that the default operating posture.

Why this is the best solution:

- TempleOS's best feature is not "no security." It is "no ambiguity about who controls the machine."
- Modern systems often fail operationally because recovery paths are overly indirect.
- A new OS should preserve clear, powerful operator control without sacrificing multi-tenant and agent safety.

Mandates:

- **Normal mode must enforce isolation and capability boundaries.**
- **Recovery mode must allow unusually direct inspection and repair.**
- **Recovery power must be explicit, visible, auditable, and physically or cryptographically gated.**

### 5. Darwin/XNU: the right lesson is not "copy Mach", but "separate task, thread, and message explicitly"

XNU's code demonstrates the structural usefulness of making tasks, threads, and messages independent concepts.

In [`osfmk/kern/task.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/kern/task.c#L238), task-related IPC objects are given explicit typed identities like `IKOT_TASK_CONTROL`, `IKOT_TASK_READ`, and `IKOT_TASK_INSPECT`. In [`osfmk/kern/thread.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/kern/thread.c#L188), thread control/read/inspect capabilities are likewise separated.

This matters because:

- a task is not just a process,
- a thread is not just a schedulable token,
- and capabilities for controlling, observing, and resuming them need not be identical.

The IPC subsystem in [`osfmk/ipc/ipc_kmsg.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/osfmk/ipc/ipc_kmsg.c#L136) shows a message system sophisticated enough to distinguish kernel and user descriptor layouts, inline versus out-of-line data, and typed message transport.

The lesson worth taking:

- **make the object model explicit.**

The lesson not worth taking wholesale:

- **do not reproduce XNU's accumulated hybrid complexity.**

Recommended interpretation for the new OS:

- Define explicit kernel object classes for:
  - cells,
  - processes,
  - threads,
  - ports,
  - areas,
  - stores,
  - capabilities,
  - devices,
  - agent principals.
- Keep the rights model fine-grained enough that inspection, control, suspension, mutation, and delegation are distinct rights.

Why this is better than Unix-style everything-is-a-PID:

- agentic systems need precise delegation,
- remote orchestration needs least privilege,
- and rollback/inspection require stable object identity.

Mandate:

- **Task, thread, process, and agent principal must be distinct system concepts.**

### 6. Archy: the shell should center persistent work, not app switching

Archy is not an operating system kernel, but it is important evidence about interaction models.

The global state in [`archy_state.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/archy_state.py#L26) centers around:

- a main text/document,
- a command/quasimode text layer,
- command history,
- style pools,
- key state.

The initialization path in [`archy_state.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/archy_state.py#L85) constructs a `HumaneDocumentText` and `CommandMessageText`, and the content creation flow in [`archy_state.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/archy_state.py#L110) is literally building interaction by document edits, locks, commands, and leap operations.

The viewer layer in [`text_viewer.py`](/Volumes/ThunderBlade/QOS/research/archy/archy/text_viewer.py#L46) describes the system as document/view interaction with selection, layout, and screen mapping. This is not app-centric interaction. It is persistent workspace-centric interaction.

Conclusion:

- Raskin/Archy ideas should **absolutely influence the shell**, especially:
  - command-as-quasimode,
  - persistent workspace state,
  - search/leap-centric navigation,
  - document continuity.

But they should not dictate kernel architecture prematurely.

Recommended adoption:

- The OS should provide a **workspace/document/agent shell option** where canonical user activity is a persistent workspace graph or journal.
- Traditional windows can remain available as one shell policy.
- App-switching should not be the only mental model.

Mandate:

- **The shell contract must allow document-centric and agent-centric interfaces, not only app/window-centric ones.**

### 7. Window managers: valuable policy ideas, weak foundation candidates

The window manager sample is useful precisely because it shows how much UI behavior is policy rather than ontology.

Evidence:

- bspwm recursively applies binary space partitioning in [`bspwm/src/tree.c`](/Volumes/ThunderBlade/QOS/research/window-managers/bspwm/src/tree.c#L73)
- xmonad models workspaces and focus with a zipper-based `StackSet` in [`XMonad/StackSet.hs`](/Volumes/ThunderBlade/QOS/research/window-managers/xmonad/src/XMonad/StackSet.hs#L141)
- PaperWM defines horizontally scrolled tiled spaces and a clone-based workspace view in [`PaperWM/tiling.js`](/Volumes/ThunderBlade/QOS/research/window-managers/PaperWM/tiling.js#L43)
- i3's `manage_window()` in [`i3/src/manage.c`](/Volumes/ThunderBlade/QOS/research/window-managers/i3/src/manage.c#L106) shows classic X11 window-manager responsibilities around discovery, properties, geometry, and reparenting

These are all useful. None should be treated as a kernel-level architectural truth.

Recommendation:

- Treat tiling, floating, monocle, scrolling, spatial, and zooming workspace models as **shell strategies**.
- The kernel and core services should expose enough primitives for multiple shells.
- The MVP should support at least one pragmatic shell, but the architecture must not hardcode its worldview.

Mandate:

- **Window-management style is policy, not kernel architecture.**

### 8. System architecture recommendation

The best architecture for this project is:

#### 8.1 Kernel style

- A **hybrid kernel**, not a monolithic Unix clone and not a pure academic microkernel.
- Kernel responsibilities:
  - memory management,
  - scheduler,
  - capability/object table,
  - ports/messages,
  - process/thread/task primitives,
  - cell isolation,
  - minimal storage substrate,
  - minimal device framework,
  - audit/event log hooks.
- User-space responsibilities:
  - most services,
  - shells and compositors,
  - package/install/runtime services,
  - network daemons where possible,
  - distributed control plane,
  - object-store schemas and projections.

Reasoning:

- FreeBSD teaches coherence.
- XNU teaches explicit object and IPC separation.
- Haiku teaches UI responsiveness through message orientation.
- TempleOS warns against moving too much trust into one domain.

#### 8.2 Isolation model

Three layers:

1. **Cell**
   - administrative/security/deployment boundary
   - namespace scope
   - device grants
   - network scope
   - storage quotas and attached stores
   - agent policy domain

2. **Process / service**
   - address-space boundary
   - principal for executable service code

3. **Task / actor / fiber**
   - lightweight unit of work inside a process
   - scheduled mostly in user space

This is the cleanest answer to "jails vs containers" and "Haiku threads vs responsiveness":

- use **cell isolation** at the top,
- **processes** where memory protection matters,
- **cheap tasks** for high-concurrency responsiveness.

#### 8.3 IPC

- Ports/messages should be first-class kernel objects.
- Support:
  - synchronous request/reply,
  - asynchronous delivery,
  - shared-memory transfer via areas,
  - capability passing,
  - structured messages with typed descriptors.

This takes the strongest lesson from Haiku ports and Mach messages without inheriting XNU's total complexity.

#### 8.4 Storage

- Native persistence is an **object store**.
- Filesystems exist as:
  - import/export views,
  - build trees,
  - compatibility projections,
  - archival formats.

Core storage objects:

- store
- soup/collection
- object
- schema
- index
- snapshot
- projection
- replication log

This is the best answer to "soups vs filesystems":

- **soups win as the native semantic model**
- **files win as a projection and interchange model**

#### 8.5 Security and control

- Capability-based rights.
- Safe default mode.
- Recovery / maintenance mode with explicit elevation.
- Comprehensive audit/event log for:
  - human actions,
  - agent actions,
  - remote orchestration,
  - object-store mutation,
  - capability delegation.

This is the best answer to "Unix safety vs TempleOS control":

- keep Unix-like safety properties where they matter,
- reject Unix's coarse and legacy-shaped user/process/file worldview,
- recover TempleOS's directness in controlled modes.

#### 8.6 UI and shell

- Shell is pluggable.
- Core shell contract should support:
  - windows,
  - spaces,
  - tiling,
  - floating,
  - scrolling workspaces,
  - zoomable/document-centric views,
  - agent surfaces,
  - command/search overlays.

The MVP should not try to solve every UI idea at once. It should expose a shell protocol that keeps those futures open.

### 9. Architecture choice for MVP hardware

#### Recommendation: x86_64 first, arm64 second

Use **x86_64** for the first working computer and MVP operating system bring-up.

Reasons:

- TempleOS's strongest lessons are tied to x86_64 boot and execution in [`KStart64.HC`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Kernel/KStart64.HC#L1) and [`Features.DD`](/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/Doc/Features.DD#L5), which makes x86_64 the common denominator for studying both direct-control and conventional protected execution.
- XNU still contains explicit x86 and arm64 pathways in [`mach_init.c`](/Volumes/ThunderBlade/QOS/research/darwin/xnu/libsyscall/mach/mach_init.c#L118), showing that dual-architecture thinking is practical, but not requiring arm64-first.
- Haiku carries multiple architecture trees, including x86 and arm64, in [`src/system/kernel/arch`](/Volumes/ThunderBlade/QOS/research/haiku/haiku/src/system/kernel/arch).
- FreeBSD's architecture spread in [`sys/`](/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/sys) confirms that portability can be added without sacrificing an x86_64 MVP.

Practical MVP platform profile:

- x86_64 only
- UEFI boot
- ACPI first
- framebuffer first, accelerated graphics later
- NVMe storage
- USB keyboard/mouse
- basic Ethernet
- SMP required

Why not arm64 first:

- arm64 is strategically important,
- but it adds platform variance earlier,
- increases boot and device-tree/firmware complexity,
- and weakens the overlap with TempleOS-inspired experimentation.

End-state architecture target:

- x86_64 and arm64 both tier-1
- riscv64 as exploratory tier later

Mandates:

- **MVP is x86_64 UEFI on commodity PC-class hardware.**
- **Portability hooks are designed from day one.**
- **arm64 is a second-stage product goal, not the first bring-up blocker.**

### 10. Agentic, edge, and IoT implications

This project should assume that computers are becoming increasingly agentic.

That changes the architecture in four important ways:

#### 10.1 Principals

The system should treat the following as distinct principals:

- human user
- local service
- local autonomous agent
- remote delegated agent
- device/edge node

#### 10.2 Intent and auditability

Every agent action should carry:

- who requested it,
- what capability it used,
- what objects it changed,
- whether it is reversible,
- what remote systems it touched.

#### 10.3 Control plane

Edge and IoT control should be built above the OS as a native service layer, not as an afterthought.

The control plane should support:

- remote command execution by capability
- local policy enforcement
- object-store replication and synchronization
- offline queueing
- rollback and snapshot restore
- emergency revocation

#### 10.4 Safety model

An agent-capable OS cannot rely on traditional "user launched process, process touched files" assumptions.

It needs:

- object-level authorization,
- delegation tokens,
- immutable event history,
- explicit side-effect domains,
- kill-switch semantics,
- and recovery workflows that remain comprehensible under automation.

## Conclusion With Recommendations

### Final recommendation

Build a **cohesive hybrid operating system** with:

- **cell-based isolation**
- **message-first execution**
- **object-native persistence**
- **file projections**
- **safe default mode plus explicit maintenance mode**
- **pluggable shell architecture**
- **agent-native control plane**

This is the best solution because it takes the highest-value ideas from the studied systems without copying their failure modes:

- from FreeBSD: coherence and jail-like administrative isolation
- from Haiku: ports, loopers, responsiveness, UI message orientation
- from XNU: explicit object classes and typed IPC/capability boundaries
- from Newton: object persistence and soup/store thinking
- from TempleOS: simplicity, directness, unified operator control
- from Archy: persistent workspace and command-centric interaction
- from window managers: layout systems as shell policy, not core truth

### Explicit recommendations

1. Make **cells** the native deployment and isolation boundary.
2. Make **ports/messages/capabilities** the native coordination mechanism.
3. Make a **native object store** the canonical persistence layer.
4. Expose **filesystem projections** for tooling and compatibility.
5. Build the MVP on **x86_64 UEFI hardware** first.
6. Keep the shell architecture open enough to support traditional windows and more radical document/agent interfaces.
7. Treat **agentic operation, edge compute, and IoT control** as primary design drivers, not later add-ons.

### Mandates

- **No compatibility-first architecture.**
- **No container-first kernel abstraction.**
- **No file-only worldview.**
- **No app/window model baked into the kernel.**
- **No ring-0-only default operation.**
- **No one-thread-per-idea runtime model.**
- **No architecture choice that blocks a real working computer in the MVP.**

## Detailed Technical Description

### Core system object model

The kernel should expose stable handles for:

- cell
- process
- thread
- task
- port
- area
- store
- soup
- object
- snapshot
- device
- agent principal
- capability

Each handle should have:

- globally unique identity within the system,
- typed rights,
- audit hooks,
- optional persistence semantics,
- delegation controls.

### Process and task model

- A **process** owns an address space and capability set.
- A **thread** is a kernel-scheduled execution stream.
- A **task** is a logical execution unit that may be multiplexed onto threads.
- A **port** is the default IPC ingress/egress primitive.

The kernel scheduler should schedule threads.
The user-space runtime should schedule tasks/fibers/actors.

### Cell model

A cell should optionally own:

- its own service namespace,
- storage roots,
- one or more soups/stores,
- network interfaces or virtual stacks,
- CPU/memory quotas,
- device grants,
- agent policies,
- audit scopes.

FreeBSD's `prison` shows this kind of model is coherent when fields like root, cpuset, VNET, and policy travel together in one object, instead of being reconstructed indirectly from multiple unrelated subsystems.

### Storage model

Storage should have three layers:

1. **physical store layer**
   - block device, flash region, or replicated remote store

2. **object persistence layer**
   - persistent heaps
   - object graphs
   - typed collections / soups
   - indexes and snapshots

3. **projection layer**
   - files
   - directories
   - package views
   - export mounts
   - source trees

This gives the system:

- queryability,
- replication,
- stable identity,
- rollback,
- and human-operable views.

### Shell protocol

The shell protocol should define:

- surfaces and views
- focus model
- input routing
- workspace model
- selection/search/command overlays
- agent interaction panes
- shell persistence

This allows:

- a conventional window shell,
- a tiling shell,
- a scrolling/spatial shell,
- a document-centric shell,
- an agent operations shell.

### Recovery and maintenance mode

Maintenance mode should permit:

- direct store inspection,
- capability override with explicit logging,
- repair of projections and indexes,
- emergency rollback,
- device and boot troubleshooting,
- single-user intrusive diagnostics.

TempleOS proves the importance of control. Modern systems prove the need to constrain it.

## Agile Delivery Plan

### MVP definition

The MVP is not "all ideas implemented." The MVP is:

- one bootable x86_64 system,
- one coherent kernel object model,
- one working message-based userspace,
- one working shell,
- one object store,
- one file projection layer,
- one real hardware target,
- one auditable agent/control-plane prototype.

### MVP scope

#### Phase 0: Research to executable specification

- finish orientation notes
- define kernel object model
- define capability model
- define storage model
- define cell model
- define boot and hardware assumptions

#### Phase 1: Emulator-first bring-up

- UEFI boot on QEMU x86_64
- early memory manager
- interrupt/timer setup
- basic scheduler
- kernel handle table
- debug console

#### Phase 2: Core execution substrate

- threads
- ports
- areas
- process creation
- basic capability passing
- userspace bootstrap

#### Phase 3: Storage substrate

- persistent store format
- object allocator / persistent heap
- soup/collection API
- snapshot support
- debug inspection tools

#### Phase 4: Cell isolation

- cell object
- per-cell namespaces
- resource quotas
- device grants
- cell lifecycle tools

#### Phase 5: Shell and interaction

- minimal compositor or framebuffer shell
- command/search overlay
- basic workspace model
- file projection browser
- object-store browser

#### Phase 6: Agent and edge control

- local agent runtime
- audit log
- reversible command framework
- remote edge control prototype
- IoT/device command model

#### Phase 7: Real hardware MVP

- commodity x86_64 machine
- NVMe
- USB HID
- framebuffer / display
- Ethernet
- system install and recovery flow

### End-state vision

The end state is:

- tier-1 x86_64 and arm64 support
- stable cell/service/task model
- robust object-native persistence
- pluggable shells
- serious local and remote agent orchestration
- a system equally comfortable as:
  - a personal workstation,
  - an autonomous lab machine,
  - an edge controller,
  - or a secure local-first appliance

## Project Gantt Chart

```mermaid
gantt
    title New OS Research And Build Plan
    dateFormat  YYYY-MM-DD
    axisFormat  %b %Y

    section Research
    Source orientation notes            :done,    a1, 2026-03-21, 45d
    Comparative architecture analysis   :active,  a2, 2026-03-25, 75d
    Technical specification v1          :         a3, after a2, 45d

    section Kernel MVP
    Boot and memory bring-up            :         b1, 2026-05-15, 60d
    Scheduler, threads, ports, areas    :         b2, after b1, 90d
    Userspace bootstrap                  :         b3, after b2, 45d

    section Storage
    Persistent heap and store format    :         c1, 2026-09-01, 75d
    Soup/object layer                    :         c2, after c1, 60d
    File projection layer                :         c3, after c2, 45d

    section Isolation
    Cell model and quotas                :         d1, 2026-12-01, 75d
    Capability and audit model           :         d2, after d1, 60d

    section UX
    MVP shell and compositor             :         e1, 2027-03-01, 90d
    Command/search/document workflows    :         e2, after e1, 60d

    section Agentic Systems
    Local agent runtime                  :         f1, 2027-06-15, 60d
    Remote edge and IoT control plane    :         f2, after f1, 90d

    section Hardware
    x86_64 real hardware MVP             :         g1, 2027-09-15, 90d
    arm64 port planning and bring-up     :         g2, after g1, 120d
```

## Immediate Next Plan

1. Produce code-oriented orientation notes for FreeBSD, Haiku, Darwin/XNU, TempleOS, Newton, Archy, and the window-manager set.
2. Define the kernel object model in a dedicated spec document.
3. Write a first-cut storage specification centered on object stores plus file projections.
4. Write a first-cut cell/capability specification.
5. Define the x86_64 MVP hardware and boot assumptions in detail.
6. Build a decision ledger that records what is borrowed, layered, deferred, or rejected.
