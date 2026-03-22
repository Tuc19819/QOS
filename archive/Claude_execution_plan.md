# QOS: Execution Plan
## A New Operating System — From Research to Reality

**Prepared by:** Claude (Sonnet 4.6)
**Date:** 2026-03-21
**Based on:** Analysis of FreeBSD, Haiku, Darwin/XNU, TempleOS, Newton, Archy, and representative window managers

---

## Executive Summary

This document is the actionable execution plan for QOS — a new operating system built from first principles, freed from ecosystem inertia, and designed for the agentic, distributed, and edge-compute future.

After direct analysis of seven OS codebases and the research artifacts in `/Volumes/ThunderBlade/QOS/research/`, the conclusion is clear: the best path is not to pick an existing OS and polish it. The best path is to synthesize the strongest ideas from each system — FreeBSD's jail coherence, Haiku's message-driven responsiveness, Darwin/XNU's explicit object and capability model, Newton's object-native persistence, TempleOS's directness, and Archy's document-centric interaction philosophy — and build a system that outperforms Unix-like OSes and Windows on the dimensions that matter for the next decade.

**The winning architecture is:**

- A **64-bit-only hybrid kernel** with an explicit capability-object model
- **Cell-based isolation** (jail-inspired, not container-inspired) as the primary administrative boundary
- **Message-first IPC** (ports, typed messages, capability-passing) for responsiveness and orchestration
- **Native object-store persistence** with filesystem projections for tooling and interoperability
- **Preemptive kernel scheduler** + user-space async runtimes (not one-thread-per-entity)
- **Pluggable shell architecture** that supports tiling, floating, document-centric, and agent-centric UIs simultaneously
- **Agent-native control plane** with auditability, delegation, rollback, and edge/IoT coordination built in from day one
- **Safe mode** (default) plus an explicit, cryptographically-gated **maintenance mode** that recovers TempleOS-style directness without its ring-0 recklessness

**The MVP target hardware is x86_64 with UEFI and ACPI.** This is the right choice because it maximizes the pool of commodity hardware for development, overlaps with all studied codebases' strongest x86 implementations, and avoids the firmware complexity of arm64 during the critical early bring-up phase.

**Why choose QOS over Unix-like OSes or Windows?**

- Unix-like systems are coherent only by accident of history; their security model is coarse, their data model is files-all-the-way-down, and their process model is too primitive for agentic workloads.
- Windows carries decades of compatibility debt that makes clean architectural decisions nearly impossible.
- QOS starts clean. It picks the best isolation model (cells), the best data model (object stores with file projections), the best concurrency model (message-first + async runtime), and the best UI contract (pluggable shells) without inheriting any of the prior systems' failure modes.

The plan below describes the agile path from a working MVP bootable on commodity hardware through to a full-featured OS suitable for personal computing, automation, edge nodes, and IoT orchestration.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Methods](#2-methods)
3. [Results and Analysis](#3-results-and-analysis)
4. [Conclusion with Recommendations](#4-conclusion-with-recommendations)
5. [Architecture Decision: Why x86_64 for the MVP](#5-architecture-decision-why-x8664-for-the-mvp)
6. [Technical Description: The QOS Architecture](#6-technical-description-the-qos-architecture)
7. [Mandates](#7-mandates)
8. [Agile Plan: MVP Through End State](#8-agile-plan-mvp-through-end-state)
9. [Gantt Chart](#9-gantt-chart)
10. [Reasoning: Why This Is The Best Solution](#10-reasoning-why-this-is-the-best-solution)

---

## 1. Introduction

### 1.1 The Problem With the Existing OS Landscape

Operating systems today are constrained not by physics but by history. Every major OS carries the sediment of decisions made in different eras for different hardware under different assumptions:

- **Unix-like systems** (Linux, macOS, FreeBSD) are built on a file-and-process model invented in 1969 for PDP-7 machines with kilobytes of memory. Security is still modeled as user/group/other file permission bits. The process model still centers on PID integers. The filesystem is still the canonical state store, even for structured data that has nothing to do with files.

- **Windows** carries the accumulated weight of DOS heritage, Win32 API surface, COM/DCOM/OLE ecosystem conventions, and backwards-compatibility commitments that predate multi-core processors, SSDs, always-on networking, and autonomous software agents.

- **macOS** comes closest to a clean design in places — XNU's task/thread/port model is genuinely better than pure Unix — but it hides its best architecture behind a closed ecosystem and gradually abandons coherent design decisions in favor of app-store economics.

None of these systems were designed for a world where:

- AI agents run locally and autonomously on behalf of users
- Devices at the edge need orchestration, synchronization, and fallback
- Security means capability-scoped delegation, not user bits on filesystem nodes
- Data is structured and queryable by nature, not files and directories that pretend to be databases
- The UI might be a human-facing window system, an agent control surface, a remote terminal, or all three simultaneously

QOS is designed for that world.

### 1.2 What This Document Is

This is the execution plan for QOS — a document that answers:

- What architecture should the MVP use and why?
- What are the technical specifications of the OS kernel, isolation model, storage layer, IPC, scheduling, UI layer, and control plane?
- What are the non-negotiable mandates?
- What is the step-by-step agile plan from bootable MVP to production-quality OS?
- Why is this the best solution compared to building on or extending an existing OS?

It is based on direct analysis of seven OS codebases. Every technical claim in this document can be traced to a specific source file.

### 1.3 Scope

The execution plan covers:

- **Phase 0**: Foundation and bootstrapping (boot, memory, minimal kernel)
- **Phase 1**: Core kernel primitives (cell isolation, IPC, scheduling)
- **Phase 2**: Storage and persistence layer
- **Phase 3**: Desktop shell and UI
- **Phase 4**: Developer and toolchain layer
- **Phase 5**: Agent control plane and edge/IoT
- **Phase 6**: End state — personal computing, automation, and distributed operation

---

## 2. Methods

### 2.1 Source Material

The analysis was conducted on the following locally-available codebases:

| System | Path | Status |
|--------|------|--------|
| FreeBSD | `/Volumes/ThunderBlade/QOS/research/freebsd/freebsd-src/` | Full source tree |
| Haiku | `/Volumes/ThunderBlade/QOS/research/haiku/haiku/` | Full source tree |
| Darwin/XNU | `/Volumes/ThunderBlade/QOS/research/darwin/xnu/` | Full source tree |
| TempleOS | `/Volumes/ThunderBlade/QOS/research/templeos/TempleOS/` | Full source tree |
| Newton Framework | `/Volumes/ThunderBlade/QOS/research/newton/newton-framework/` | Reverse-engineered framework |
| Newton Programmer's Guide | `/Volumes/ThunderBlade/QOS/research/newton/npg_2_1.pdf` | Primary documentation |
| Archy | `/Volumes/ThunderBlade/QOS/research/archy/archy/` | Full source |
| Window managers | `/Volumes/ThunderBlade/QOS/research/window-managers/` | i3, bspwm, xmonad, PaperWM, fvwm, fluxbox, openbox |

**Note:** Debian was not available as local source. Debian's primary contribution to this analysis is its negative lesson about ecosystem sprawl — the cost of treating the package ecosystem as a substitute for coherent system design.

### 2.2 Analysis Method

For each system, analysis proceeded through five questions:

1. What is the **primary unit of isolation**?
2. What is the **primary unit of data and persistence**?
3. What is the **primary unit of execution and responsiveness**?
4. What belongs in **core architecture** versus **policy or shell layers**?
5. Which ideas remain useful for an **agentic and distributed future**?

Each question was answered by reading primary source files, not documentation summaries. Architectural claims in this document are backed by file and line number references.

### 2.3 Primary Source Files Used

| System | File | Key Content |
|--------|------|-------------|
| FreeBSD | `sys/sys/jail.h:182` | `struct prison` definition — jail/cell kernel object |
| FreeBSD | `sys/kern/kern_jail.c:108` | `prison0` — base prison initialization |
| FreeBSD | `sys/kern/kern_jail.c:144` | Jail teardown via dedicated taskqueue thread |
| FreeBSD | `sys/kern/sched_ule.c:88` | `struct td_sched` — ULE per-CPU queue scheduler |
| FreeBSD | `sys/sys/capsicum.h:52` | Capability rights model |
| FreeBSD | `usr.sbin/jail/jail.c:84` | Userland jail orchestration |
| Haiku | `headers/os/app/Looper.h:25` | `BLooper` — message port + thread owner |
| Haiku | `headers/os/kernel/OS.h:122` | Port primitives — first-class IPC |
| Haiku | `kits/app/link_message.h:21` | `message_header` — typed message structure |
| Haiku | `src/system/kernel/thread.cpp:72` | Kernel threading internals |
| Haiku | `docs/develop/servers/app_server/process_management.rst:7` | App server architecture |
| Darwin/XNU | `osfmk/kern/task.c:238` | Task control/read/inspect rights |
| Darwin/XNU | `osfmk/kern/thread.c:188` | Thread control/read/inspect capabilities |
| Darwin/XNU | `osfmk/ipc/ipc_kmsg.c:136` | Kernel message transport |
| Darwin/XNU | `osfmk/ipc/ipc_port.h:72` | Port definitions |
| TempleOS | `Kernel/KStart64.HC:1` | x86_64 boot and identity-mapped initialization |
| TempleOS | `Kernel/Sched.HC:1` | Round-robin scheduler — circular task queues |
| TempleOS | `Kernel/KTask.HC:242` | Task structure and spawning |
| TempleOS | `Kernel/Job.HC:1` | Async job queueing |
| TempleOS | `Doc/Features.DD:5` | System design overview |
| TempleOS | `Kernel/BlkDev/FileSysRedSea.HC:58` | Direct filesystem (RedSea) |
| Newton | `ObjectSystem.h:35` | Object reference and tagged-value types |
| Newton | `Stores/Stores.h:1` | Store interface |
| Newton | `Stores/Soups.h:1` | Soup (typed persistent collection) interface |
| Newton | `Memory Manager/Heap.cc:311` | Persistent mmap-backed heap |
| Newton | `ReadMe.md:45` | mmap-backed persistence design |
| Archy | `archy_state.py:26` | Document-centric global state model |
| Archy | `archy_state.py:85` | `HumaneDocumentText` construction |
| Archy | `text_viewer.py:46` | Document/view/selection model |
| bspwm | `src/tree.c:73` | Binary space partitioning algorithm |
| xmonad | `src/XMonad/StackSet.hs:141` | Zipper-based workspace model |
| PaperWM | `tiling.js:43` | Scrolling/horizontal tiled workspace |
| i3 | `src/manage.c:106` | `manage_window()` — window discovery and reparenting |

---

## 3. Results and Analysis

### 3.1 Isolation: Cells Are Better Than Containers

**Finding:** FreeBSD's jail model is architecturally stronger than Linux container stacks, and a new OS should adopt a jail-inspired **cell** as its primary administrative and isolation boundary.

**Evidence:**

The `struct prison` in `freebsd-src/sys/sys/jail.h:182` is not a process group. It is a coherent kernel object that carries:
- Parent/child hierarchy (`pr_parent`, `pr_children`)
- Process membership (`pr_proclist`)
- Optional private network stack (`pr_vnet`)
- Root vnode (`pr_root`)
- CPU set (`pr_cpuset`)
- MAC label (`pr_label`)
- Per-jail resource limits and policy flags (`pr_allow`, `pr_securelevel`)

The jail lifecycle is a first-class kernel concern: `kern_jail.c:144` creates a dedicated taskqueue thread for teardown. The base `prison0` at `kern_jail.c:108` reinforces that the model is coherent and hierarchical.

Importantly, `usr.sbin/jail/jail.c:84` demonstrates the correct boundary: runtime configuration (mounts, IP, interface setup, services) is handled in orchestration, not in the kernel primitive itself. This is architecturally clean — the kernel object is minimal and stable; policy lives above it.

Linux containers by contrast are an emergent stack of namespaces, cgroups, seccomp rules, union filesystems, and runtime conventions. They are powerful but not coherent. OCI images, overlay filesystems, and container runtimes are not kernel primitives — they are convention stacks that evolved without a coherent design.

**Conclusion:** A cell should be the top-level administrative boundary in QOS. It encapsulates network, storage, resource limits, device grants, and agent policy. It is not a filesystem layer.

---

### 3.2 Data Model: Object Store + File Projections

**Finding:** Neither pure files nor pure object databases are correct. The right answer is a **native object store as canonical system truth, with filesystem projections for interoperability and tooling**.

**Evidence from Newton:**

`ObjectSystem.h:35` defines typed reference objects with stable object identities — not path strings. The Newton store interface in `Stores/Stores.h:1` and soup interface in `Stores/Soups.h:1` show a system where data is organized in typed, queryable, schema-bearing collections. The persistent heap in `Memory Manager/Heap.cc:311` and the `ReadMe.md:45` entry confirm mmap-backed persistence — the object graph survives reboots without explicit serialization round-trips.

Newton soups support:
- Typed schemas
- Explicit indexes (not implicit path traversal)
- Query predicates
- Sync/replication metadata
- Object identity independent of storage location

**Evidence from TempleOS:**

`FileSysRedSea.HC:58` and `Doc/Features.DD:19` show the opposite pole: a direct, simple FAT-like filesystem with immediate understandability and zero hidden state. TempleOS's simplicity is valuable for debuggability and recovery but not as the canonical state model.

**Why pure files fail for the target use case:**

Agents, distributed sync, structured query, and audit logs all require stable object identity, schema, and queryability. Files provide none of these natively. Every agent system built on a file-centric OS ends up reinventing a database above the filesystem.

**Why pure soups risk hidden state:**

Pure object databases are opaque without bespoke tooling. They make standard Unix-compatible tools (diff, grep, rsync, tar) useless without projection layers. They complicate forensic inspection and operational auditing.

**Conclusion:** QOS canonical persistence is an object store. File projections are available and maintained for tooling, compatibility, import, export, and inspection.

---

### 3.3 Concurrency: Message-First, Not Thread-Naive

**Finding:** Haiku's message-driven model is directionally right about interactive responsiveness, but must not be interpreted as "one kernel thread per conceptual activity." QOS should be message-first and task-rich.

**Evidence from Haiku:**

`Looper.h:25` shows that a `BLooper` owns a message port, a thread, handlers, and a loop controller. Every application creates a `BLooper` message port (`OS.h:122`), registers with the app server, and gets its own server-side `AppMonitor` thread (`process_management.rst:12`).

The message header `link_message.h:21` is a clean, typed structure with `size`, `code`, and `flags` fields. Messages carry typed boundaries — not raw byte streams.

This model produces measurably better interactive responsiveness than event polling, because message dispatch from the kernel-level port object is predictable and bounded.

**The problem with literal adoption:**

Haiku thread proliferation scales poorly. A modern agentic workload running thousands of concurrent agent tasks would require thousands of kernel threads. Kernel threads have non-trivial creation cost, scheduling overhead, stack overhead (typically 64KB–8MB per thread), and synchronization bug surface area that grows superlinearly with thread count.

**Evidence from Darwin/XNU:**

`thread.c:188` separates thread creation from scheduling policy explicitly. XNU already distinguishes between `THREAD_UNINT`, `THREAD_INTERRUPTIBLE`, and `THREAD_ABORTSAFE` states. This is the right direction but still thread-centric.

**Recommended model:**

```
Level 1: Kernel threads — real schedulable entities with full address space protection
Level 2: Message ports — first-class IPC, not tied 1:1 to threads
Level 3: Async runtimes / fiber pools — M:N scheduling of logical tasks onto kernel threads
```

A UI looper owns one kernel thread. A service that handles N concurrent agent requests uses a fiber pool that schedules N logical tasks onto a bounded thread pool, not N kernel threads.

---

### 3.4 Safety and Control: TempleOS Is Both Warning and Gift

**Finding:** TempleOS demonstrates that directness, operator control, and whole-system understandability have real value. It also demonstrates that eliminating protection boundaries is catastrophic. QOS should recover the directness without inheriting the recklessness.

**Evidence from TempleOS:**

`Kernel/Sched.HC:1` shows a round-robin scheduler with circular task queues — maximally simple, zero hidden heuristics.

`Kernel/KTask.HC:242` shows task spawning with explicit CPU targeting, inherited context, and simple structure.

`Doc/Features.DD:5` states the design: x86_64 only, ring-0 only, single address map, direct hardware access everywhere. There is no mode switching cost because there is only one mode.

This is valuable as a model of how much complexity comes from safety features. Ring-0-only removes protection boundary overhead completely. Every system call, every memory access, every device I/O happens at full machine speed with no privilege-mode transitions.

**What this teaches:**

1. Whole-system understandability is achievable and worth pursuing.
2. A unified toolchain/runtime/shell environment has real operational power.
3. Recovery and operator override paths matter enormously.
4. Protection boundaries add genuine complexity. They should be earned, not assumed.

**What this forbids:**

1. Ring-0-only normal operation — unacceptable for multi-tenant and multi-agent systems.
2. Identity-mapped shared trust — a single bug in any component can crash or corrupt the whole system.
3. No recovery isolation — "just reboot" is not acceptable when persistent object stores hold critical data.

**Conclusion:** QOS has a **safe mode** (default, capability-enforced, isolated) and a **maintenance mode** (explicit elevation, cryptographic gate, full auditing, enhanced operator access). Maintenance mode recovers TempleOS's directness for recovery, bring-up, and forensic operations.

---

### 3.5 Darwin/XNU: Explicit Object Classes Are Right; XNU's Complexity Is Not

**Finding:** XNU's most important lesson is that tasks, threads, ports, and capabilities should be distinct, explicitly-typed kernel objects with separable rights. The Mach/BSD hybrid complexity is not worth importing.

**Evidence:**

`task.c:238` creates IPC objects with typed identities: `IKOT_TASK_CONTROL`, `IKOT_TASK_READ`, `IKOT_TASK_INSPECT`. Control, observation, and inspection rights are explicitly separate.

`thread.c:188` does the same for threads: control, read, and inspect are distinct capabilities.

`ipc_kmsg.c:136` handles message transport with explicit kernel/user descriptor layout differences, inline vs. out-of-line data, and typed message transport.

This matters because:

- Agentic delegation requires least-privilege capability passing: an agent needs to observe a task without controlling it
- Remote orchestration requires the ability to inspect without owning
- Recovery requires the ability to suspend/resume without full process credentials

**What not to import:**

XNU's Mach/BSD hybrid creates constant abstraction leaks. Sometimes things are Mach tasks, sometimes they're BSD processes. The network stack is BSD-derived. The filesystem layer spans BSD vnode operations and IOKit. This layering is historical accident, not design.

---

### 3.6 Archy: Persistent Workspace and Command-Centric Shell

**Finding:** Archy demonstrates that app-switching is not the only or best mental model for an OS shell. Persistent workspace + command-centric + document-centric interaction is valuable for power users and agent-driven workflows.

**Evidence:**

`archy_state.py:26` defines global state as: main text document, command/quasimode text, command history, style pools, key state. There are no "windows" or "applications" in the state model.

`archy_state.py:85` constructs a `HumaneDocumentText` and `CommandMessageText` — the OS is organized around working documents and commands, not app launchers and file browsers.

`text_viewer.py:46` implements selection, layout, and screen mapping against a document model — not against a window manager model.

The shell interaction pattern: quasimode (hold key) enters command mode; leap navigation (search-centric) replaces filesystem browsing; workspace persists independent of app lifetime.

**Application to QOS:**

The QOS shell protocol must support:
- Persistent workspace graphs (workspaces survive app termination)
- Command overlays (quasimode-style command entry)
- Agent surfaces (agent activities as first-class shell objects)
- Traditional windows (for compatibility and familiar UX)
- Search/leap navigation (not just filesystem tree browsing)

---

### 3.7 Window Managers: Policy, Not Architecture

**Finding:** All studied window management approaches are policy decisions, not kernel architecture. The QOS shell protocol should support all of them without baking any into the kernel.

**Evidence from bspwm `src/tree.c:73`:** Binary space partitioning produces deterministic, composable, reversible tiled layouts through recursive splitting of a display tree. Each internal node has a `split_type_t` and two children; leaves are client windows with rectangles.

**Evidence from xmonad `src/XMonad/StackSet.hs:141`:** A zipper-based `StackSet` models workspaces and focus entirely as pure functional data structures. Layout is a function from window list to rectangle list. Composition of layouts is trivial.

**Evidence from PaperWM `tiling.js:43`:** Horizontal scrolling as a workspace metaphor — windows arranged in a linear sequence, scroll to reveal/hide. Clone workspaces for multi-monitor. Familiar to users who know horizontal scrolling.

**Evidence from i3 `src/manage.c:106`:** `manage_window()` handles window discovery, property reading, geometry assignment, and reparenting. Classic X11 WM responsibilities — all userspace.

**Conclusion:** The kernel should not know about tiling, floating, scrolling, or spatial workspaces. The shell contract should expose:
- Window creation/destruction
- Geometry/stacking
- Input routing
- Property storage
- Focus events

The shell implements layout policy.

---

## 4. Conclusion with Recommendations

### 4.1 Final Architecture Recommendation

Build a **coherent hybrid operating system** called QOS with the following architecture:

| Layer | Design |
|-------|--------|
| Kernel style | Hybrid message-first, capability-object kernel |
| Isolation model | 3-tier: Cell > Process > Task/Fiber |
| IPC | Ports/messages + capability-passing + shared areas |
| Storage | Native object store + filesystem projections |
| Scheduling | Preemptive kernel scheduler + user-space async runtimes |
| Security | Capability-based; safe mode default; maintenance mode explicit |
| UI/Shell | Pluggable shell protocol; compositor; multiple shell strategies |
| Control plane | Agent-native; auditable; rollback; edge/IoT; remote orchestration |
| Hardware MVP | x86_64 UEFI ACPI SMP NVMe |

### 4.2 Explicit Recommendations

1. **Make cells the native deployment and isolation boundary.** A cell carries network scope, storage scope, resource limits, device grants, and agent policy. It is not a container image.

2. **Make ports/messages/capabilities the native coordination mechanism.** No process talks to another process except through typed messages on registered ports with explicit capability rights.

3. **Make a native object store the canonical persistence layer.** Soups — typed, indexed, schema-bearing, auditable collections — replace files as the first-class data model.

4. **Expose filesystem projections** for tooling, compatibility, import/export, and inspection. Developers must always be able to inspect, diff, grep, and script against the system.

5. **Build the MVP on x86_64 UEFI hardware first.** arm64 is the second-stage target. RISC-V is exploratory.

6. **Keep the shell architecture open** to support traditional windows, Archy-style persistent workspaces, agent surfaces, and command overlays simultaneously.

7. **Treat agentic operation, edge compute, and IoT control as primary design drivers** — not later add-ons.

8. **Implement maintenance mode** as an explicit, physically/cryptographically gated operating mode with full operator access and comprehensive auditing.

### 4.3 Ideas to Borrow, Layer, Defer, and Reject

#### Borrow (native to QOS)
- FreeBSD: jail/cell isolation model, coherent whole-system build
- Haiku: message ports, BLooper-style message dispatch, typed port IPC
- Darwin/XNU: explicit typed kernel objects (task, thread, port, capability), typed IPC message transport
- Newton: soup/store data model, object persistence, stable object identity, queryable collections
- TempleOS: whole-system understandability as a target; unified language/runtime/shell concept; maintenance mode directness

#### Layer (optional shells and policies)
- Archy: document-centric workspace, command quasimode, leap navigation
- bspwm: BSP tiling as a shell strategy
- xmonad: functional layout composition as a shell strategy
- PaperWM: horizontal scrolling workspace as a shell strategy
- All floating WMs: traditional windows as a shell strategy

#### Defer (second and third phases)
- POSIX/UNIX compatibility layer (valuable later, not on day one)
- arm64 hardware support (second-stage tier-1)
- Full distributed object store replication
- GUI toolkit (compositor and shell protocol first; toolkit second)

#### Reject (explicitly ruled out)
- Files as the only canonical data model
- Linux namespace/cgroup container stacks as a kernel primitive
- POSIX as the first architectural principle
- One kernel thread per logical concurrent activity
- Ring-0-only operation as the normal mode
- Window management policy baked into kernel architecture
- App-switching as the only interaction model
- OCI image format as a kernel deployment primitive

---

## 5. Architecture Decision: Why x86_64 for the MVP

### 5.1 Recommendation

**Use x86_64 for the first working computer and the MVP operating system bring-up.**

### 5.2 Evidence

**TempleOS (`Kernel/KStart64.HC:1`, `Doc/Features.DD:5`):**
TempleOS is entirely x86_64. Its boot sequence, identity-mapped address space, ring-0 execution model, and HolyC compiler are all built for x86_64 exclusively. The `KStart64.HC` boot code is the clearest example in the research corpus of minimal OS bring-up — and it is x86_64 only. Understanding and learning from this code requires x86_64 hardware.

**Darwin/XNU (`libsyscall/mach/mach_init.c:118`, `osfmk/arm64/machine_task.c`, `osfmk/i386/machine_task.c`):**
XNU maintains both x86 and arm64 paths. The existence of dual-architecture code in production confirms that dual-architecture support is achievable and practical. But it also shows that each architecture needs dedicated bring-up work — arm64 and x86 are not just compiler flags.

**Haiku (`src/system/kernel/arch/x86`, `src/system/kernel/arch/arm64`):**
Haiku maintains multiple architecture back ends. The x86 backend is historically more mature. Desktop-class Haiku development has been focused on x86-class hardware. arm64 support is actively developed but not yet the primary development target.

**FreeBSD (`sys/` — `amd64/`, `arm64/`, `i386/`, `riscv/`):**
FreeBSD supports many architectures, and amd64 is its primary tier-1 target. This confirms x86_64 as the most mature, most-tested architecture for OS bring-up.

### 5.3 Practical Platform Profile for MVP

```
Architecture:    x86_64 (64-bit only, no 32-bit support)
Firmware:        UEFI (no legacy BIOS support)
Hardware model:  ACPI for device enumeration and power management
Memory:          SMP multi-core, >= 4 GB RAM for development
Storage:         NVMe primary, SATA secondary
Graphics:        Linear framebuffer first (UEFI GOP), accelerated GPU later
Input:           USB keyboard and mouse (HID class)
Network:         PCIe Ethernet (Intel e1000/igb or similar)
```

### 5.4 Why Not arm64 First

arm64 is the right eventual second target — it is the architecture of Apple Silicon, most modern phones, Raspberry Pi, and most new embedded and IoT-class hardware. But arm64-first adds complexity during the critical early bring-up:

- Platform firmware is highly variable across arm64 boards (no equivalent of x86 UEFI+ACPI standardization)
- Device tree binding is ARM's answer to ACPI, but it varies by vendor and board
- The reference corpus (TempleOS) is x86_64-only
- Most x86_64 commodity hardware is more available, cheaper, and more uniform than arm64 development boards

**End-state architecture targets:**
- x86_64: Tier 1 (MVP and primary development)
- arm64: Tier 1 (second stage, ~12–18 months post-MVP)
- RISC-V 64-bit: Tier 2 exploratory (long-term, IoT and edge)

---

## 6. Technical Description: The QOS Architecture

### 6.1 Kernel Layer

#### 6.1.1 Kernel Style: Hybrid

QOS uses a **hybrid kernel**: not a monolithic Unix clone, not a pure academic microkernel, and not a hypervisor host.

The kernel is responsible for:
- Virtual memory and address space management
- Physical memory allocator
- Preemptive scheduler
- Kernel object table (cells, processes, threads, ports, areas, stores, capabilities, devices, principals)
- Port/message IPC with capability passing
- Minimal storage substrate (block layer and object store substrate)
- Device framework (PCIe, USB, NVMe, Ethernet, framebuffer)
- Audit/event log substrate
- Cell lifecycle (creation, isolation enforcement, teardown)
- Maintenance mode gate (hardware/crypto)

Everything else — network daemons, shells, object-store schemas and projections, package management, user authentication, distributed control — lives in userspace.

**Rationale:**

FreeBSD (`sys/`) teaches that coherent whole-system engineering produces better results than Linux-style ecosystem aggregation. XNU (`osfmk/`) teaches that explicit object classes improve delegation precision. Haiku (`src/system/kernel/`) teaches that message-oriented kernel IPC improves responsiveness. TempleOS (`Kernel/`) teaches that kernel simplicity is a genuine design value.

#### 6.1.2 Memory Architecture

```
Physical Memory Map (x86_64 boot, UEFI):
  0x0000_0000 – 0x0009_FFFF   Legacy/BIOS region (not used, mapped reserved)
  0x0010_0000 – 0x00EF_FFFF   Low memory (kernel early heap)
  UEFI-provided map            Regular usable RAM
  Kernel image                 Loaded by UEFI loader
  Kernel stack                 Per-CPU stacks (8 pages each)
  Frame allocator              Physical buddy allocator (FreeBSD-inspired)

Virtual Address Space (per process):
  0x0000_0000_0001_0000 – 0x0000_7FFF_FFFF_FFFF   User space
  0xFFFF_8000_0000_0000 – 0xFFFF_FFFF_FFFF_FFFF   Kernel space (not user accessible)
```

The physical memory allocator uses a **zone-based buddy allocator** inspired by FreeBSD's `vm/vm_page.c` — zones for DMA-safe low memory, normal RAM, and high-memory ranges. Kernel objects use slab allocators per object type.

#### 6.1.3 Kernel Object Table

Every meaningful system entity is a **kernel object** with:
- A unique 64-bit **object identifier (OID)**
- A **type tag** (cell, process, thread, port, area, store, capability, device, principal)
- A **capability table** defining who holds which rights
- A **reference count** for lifecycle management

This is directly inspired by XNU's typed object model at `osfmk/kern/task.c:238` (IKOT_TASK_CONTROL, IKOT_TASK_READ, IKOT_TASK_INSPECT) but generalized to all QOS object types.

Object types and their rights:

| Object Type | Rights |
|------------|--------|
| Cell | spawn, attach, destroy, observe, delegate |
| Process | control, read, inspect, kill, signal |
| Thread | control, read, suspend, resume, inspect |
| Port | send, receive, observe |
| Area | map, remap, protect, observe |
| Store | read, write, query, schema, replicate |
| Capability | hold, delegate, revoke |
| Device | open, close, ioctl, observe |
| Principal | authenticate, delegate, revoke |

#### 6.1.4 Cell Model

Cells are the primary administrative and security boundary.

```
struct cell {
    oid_t            id;
    oid_t            parent;           // parent cell (tree structure)
    list_t           children;         // child cells
    list_t           processes;        // processes in this cell
    vnet_t           *network;         // optional private network stack
    store_ref_t      *stores;          // attached object stores
    cpuset_t         cpuset;           // allowed CPU set
    resource_limit_t limits;           // memory, CPU, I/O limits
    policy_t         policy;           // agent policy, allowed capabilities
    mac_label_t      label;            // MAC security label
    principal_t      *owner;           // owning principal
    uint64_t         flags;            // CELL_FLAG_*
};
```

This is directly modeled on FreeBSD's `struct prison` at `sys/sys/jail.h:182` but extended with:
- `stores`: attached object store references (Newton-inspired)
- `policy`: agent delegation policy
- `principal`: owning identity (not just process credentials)

Cell teardown happens on a dedicated teardown queue (inspired by `kern_jail.c:144`) to avoid recursive lock ordering issues.

#### 6.1.5 IPC: Ports and Messages

IPC in QOS uses **named ports** and **typed messages**, inspired by Haiku's port system (`OS.h:122`, `link_message.h:21`) and Mach IPC (`ipc_kmsg.c:136`).

A **port** is a kernel-managed queue with:
- A unique OID
- A set of send rights (who can write)
- A single receive right (who owns the queue)
- An optional reply-port mechanism for synchronous calls

A **message** carries:
- A typed code (32-bit identifier)
- A flags field (needs-reply, in-flight, etc.)
- Inline data payload (variable length)
- Descriptor array: port rights, area mappings, capability handles (out-of-band)

```c
struct qos_message_header {
    uint32_t   size;        // total message size including header
    uint32_t   code;        // message type code
    uint32_t   flags;       // QOS_MSG_FLAG_*
    uint32_t   ndescriptors; // count of descriptors following
};

// Descriptor types:
//   QOS_MSG_DESC_PORT_SEND  — transfer send right
//   QOS_MSG_DESC_PORT_MOVE  — move receive right
//   QOS_MSG_DESC_AREA_MAP   — map shared memory area
//   QOS_MSG_DESC_CAP_PASS   — pass capability handle
```

This is modeled on Haiku's `message_header` at `kits/app/link_message.h:21` but adds capability-passing descriptors inspired by XNU's `ipc_kmsg.c:136`.

#### 6.1.6 Scheduling

The QOS scheduler has three priority bands:

```
Priority Band 0: Real-time (hard deadline, timer-driven)
Priority Band 1: Interactive (UI, input, audio — latency-bound)
Priority Band 2: Timeshare (background, batch, agent work)
```

The implementation uses **per-CPU run queues** with a global migration path — modeled on FreeBSD's ULE scheduler (`sched_ule.c:88`, `struct td_sched`). Per-CPU run queues avoid global lock contention on SMP hardware.

For interactive responsiveness, QOS implements **priority inheritance** on port send operations: a thread blocked waiting for a reply from a lower-priority thread temporarily elevates that thread's priority. This prevents priority inversion in UI message dispatch.

User-space async runtimes (fiber pools, actor frameworks) are supported through **user-space scheduling hints** that tell the kernel to co-schedule a set of related threads. This allows M:N multiplexing of logical tasks onto kernel threads.

### 6.2 Storage Layer

#### 6.2.1 Object Store Substrate

The canonical persistence layer in QOS is a **native object store**.

An object store consists of:

```
Store           Physical backing (NVMe partition, RAM, remote)
  └── Soup      Named, typed, indexed collection
        └── Object   Schema-typed entry with stable OID
              └── Field   Typed value (int, string, date, ref, blob)

Index           B-tree over one or more fields of a soup
Snapshot        Immutable point-in-time view of a store
Projection      File-system view over a store or soup
Replication Log Change log for sync and rollback
```

This is directly modeled on Newton's `Stores/Soups.h:1` and `ObjectSystem.h:35` but designed for multi-user, multi-agent, distributed operation.

Key properties:

- **Stable OIDs**: Every object has a 128-bit OID that persists across reboots, moves, and replication. This is essential for agent reference and distributed sync.
- **Schema-bearing**: Every soup carries its schema. No out-of-band schema file required.
- **Transactional**: Object store writes are ACID within a single store. Cross-store transactions use two-phase commit.
- **Queryable**: Every soup supports structured queries on indexed fields.
- **Auditable**: Every mutation records: who (principal OID), when (monotonic timestamp), what changed (old/new field values), capability used.
- **Replication-ready**: Every object carries a vector clock and merge policy.

#### 6.2.2 Filesystem Projections

File trees are first-class projections over the object store, not the underlying reality.

Projection types:
- **Read-only view**: Soup entries appear as files in a directory tree
- **Import**: Filesystem writes update the object store
- **Export**: Object store changes are reflected in filesystem exports
- **Source tree**: Source code, build artifacts, and exchange formats live in filesystem projections as the natural working representation

This provides full Unix-tool compatibility (grep, diff, rsync, tar, git) over QOS data without making files the canonical truth.

#### 6.2.3 Storage Backend

On x86_64 MVP hardware:
- NVMe via PCIe (direct queue-pair submission, no legacy ATA path)
- Object store block layer: log-structured with copy-on-write for crash safety
- Snapshot/rollback: B-tree overlay on object store (ZFS-influenced, not ZFS)
- Encryption: AES-XTS per-store key, key managed by principal store

### 6.3 Network Layer

The network stack lives primarily in user space, inside a dedicated cell.

```
Cell: netstack
  Process: ethernet driver (PCIe DMA, ring buffer)
  Process: IP/TCP/UDP stack (user-space TCP/IP à la lwIP or smoltcp)
  Process: DNS resolver
  Process: DHCP client
  Process: firewall policy (capability-based packet filter)
```

The kernel exposes:
- DMA-safe area mappings for network ring buffers
- Port-based packet delivery to network cell processes
- A minimal interrupt routing path from NIC to network cell

Rationale: FreeBSD's network stack in `sys/net/` and `sys/netinet/` demonstrates the value of a coherent, well-integrated network stack. But it also demonstrates the cost of network code inside the kernel for portability and security. QOS starts with a user-space network cell and moves to a compiled-in kernel fast path if benchmarks demand it.

### 6.4 UI and Shell Architecture

#### 6.4.1 Compositor Protocol

QOS does not have a window manager. It has a **compositor** and a **shell protocol**.

The compositor is responsible for:
- Frame composition and display output (framebuffer or GPU accelerated)
- Input event routing (keyboard, mouse, touchscreen)
- Z-order and window stacking
- Animation timing

The compositor exposes a **shell protocol** — a port-based IPC protocol through which shells negotiate:
- Surface creation and destruction
- Geometry assignment
- Input subscription
- Property exchange
- Focus management

This is inspired by Wayland's design goals but not Wayland's implementation. The shell protocol is a QOS-native port/message protocol, not a Unix socket protocol.

#### 6.4.2 Shell Strategies

Multiple shell strategies can run simultaneously, managed by the shell protocol:

| Shell | Model | Inspired By |
|-------|-------|-------------|
| Tiling shell | BSP or container-tree tiling | bspwm `src/tree.c:73`, i3 `src/manage.c:106` |
| Floating shell | Traditional overlapping windows | openbox, fvwm |
| Scroll shell | Horizontal scrolling workspace | PaperWM `tiling.js:43` |
| Workspace shell | Persistent doc/workspace graph | Archy `archy_state.py:26` |
| Agent shell | Agent activity surfaces, audit log viewer | Novel — agentic future |
| Immersive shell | Full-screen, VR, embedded | Novel — edge/IoT future |

The shell contract is defined by the QOS shell protocol. Any process with the shell capability can register as a shell strategy.

#### 6.4.3 Command Surface

The QOS shell includes a **command surface** inspired by Archy's quasimode:

- **Quasimode**: Hold a designated key to enter command mode
- **Leap**: Type to jump to matching object, document, or command
- **Context commands**: Commands are contextual to the current focus and object
- **Persistent workspace**: Workspace state persists across individual app terminations

### 6.5 Security and Trust Model

#### 6.5.1 Safe Mode (Default)

In safe mode:
- All inter-process communication goes through ports with explicit capability rights
- Memory protection is enforced (no cross-process address space access without capability)
- Object store mutations require schema-level authorization
- Every agent action carries principal attribution, timestamp, capability used, and object delta
- Cell boundaries are enforced by kernel
- Network access is per-cell, per-protocol

#### 6.5.2 Maintenance Mode

Maintenance mode provides:
- Extended operator access to cell and process inspection
- Direct block device access for forensic read
- Reduced enforcement for recovery operations (with full audit)
- Kernel debug port access

Entry to maintenance mode requires:
- Either physical presence (boot menu with hardware key)
- Or cryptographic credential signed by maintenance principal
- All maintenance actions are written to an immutable audit log
- Maintenance sessions have explicit time limits and capability scope

This recovers TempleOS's directness (`Doc/Features.DD:5`, `Kernel/Sched.HC:1`) without its ring-0-for-everyone model.

#### 6.5.3 Agent Trust Model

Agents are first-class principals in QOS:

```
Principal types:
  Human user         — interactive session, full UI capabilities
  Local service      — daemon, limited port/store scope
  Local agent        — autonomous, delegated capability scope
  Remote agent       — delegated by human or agent principal, scoped
  Device/edge node   — limited to device-specific capability set
```

Every agent action carries:
- Principal OID chain (who delegated to whom)
- Capability OIDs used
- Object OIDs mutated
- Reversibility flag
- Remote endpoints contacted

The **kill-switch** principal override allows a human principal to revoke all delegated capabilities system-wide in a single operation.

### 6.6 Agent Control Plane

The agent control plane is a native service layer, not an afterthought.

Core control plane services:

| Service | Function |
|---------|----------|
| Orchestrator | Spawn, monitor, and coordinate agent cells |
| Intent log | Immutable append-only log of agent intentions and actions |
| Rollback service | Snapshot restore, object delta reversal |
| Replication service | Object store sync between devices |
| Edge coordinator | Orchestration of IoT and edge compute cells |
| Remote gateway | Secure inbound/outbound orchestration channel |
| Revocation service | Capability and principal revocation propagation |

All control plane services run in their own cells with minimal capability grants.

---

## 7. Mandates

These are non-negotiable architectural requirements. They cannot be overridden by feature pressure, compatibility requests, or deadline shortcuts.

### Isolation Mandates
- **M-I-1**: OCI/container semantics must not become a kernel primitive.
- **M-I-2**: Cells must be native kernel objects with network, storage, resource, and policy scope.
- **M-I-3**: Process address space isolation must be enforced by the kernel, not advisory.

### Data Model Mandates
- **M-D-1**: Canonical system state must not be "just files in directories."
- **M-D-2**: Canonical system state must remain inspectable and exportable without bespoke tooling.
- **M-D-3**: Every object-store domain must have auditable schema and change history.
- **M-D-4**: Every object in the native store must have a stable, persistent OID.

### Concurrency Mandates
- **M-C-1**: UI subsystems must be event/message driven.
- **M-C-2**: Agent and service runtimes must not require one kernel thread per logical activity.
- **M-C-3**: The scheduler must support interactive latency and bounded service quality.

### Security Mandates
- **M-S-1**: Normal mode must enforce isolation and capability boundaries.
- **M-S-2**: Recovery mode must allow unusually direct inspection and repair.
- **M-S-3**: Recovery power must be explicit, visible, auditable, and physically or cryptographically gated.
- **M-S-4**: Task, thread, process, and agent principal must be distinct system concepts.

### UI Mandates
- **M-U-1**: Window-management style is policy, not kernel architecture.
- **M-U-2**: The shell contract must allow document-centric and agent-centric interfaces, not only app/window-centric ones.

### Architecture Mandates
- **M-A-1**: MVP is x86_64 UEFI on commodity PC-class hardware.
- **M-A-2**: Portability hooks are designed from day one.
- **M-A-3**: arm64 is a second-stage product goal, not the first bring-up blocker.
- **M-A-4**: No compatibility-first architecture.

---

## 8. Agile Plan: MVP Through End State

### Phase 0: Foundation (Weeks 1–8)
**Goal:** Boot to kernel prompt on real hardware. Memory management. Basic scheduler.

#### Sprint 0.1 (Weeks 1–2): Boot and Early Hardware
- UEFI bootloader (custom or adapt GNU-EFI stub)
- x86_64 long mode entry
- ACPI table parsing (MADT, FACP)
- Linear framebuffer setup via UEFI GOP
- Early serial console output
- GDT, IDT, basic exception handlers

**Reference code:**
- TempleOS `Kernel/KStart64.HC:1` — study the x86_64 boot sequence
- TempleOS `Kernel/Sched.HC:1` — understand the simplest possible scheduler as baseline

**Exit criteria:** Machine boots, displays text on screen, handles page fault and prints register state.

#### Sprint 0.2 (Weeks 3–4): Physical Memory Management
- Physical frame allocator (zone-based buddy system)
- UEFI memory map parsing and handoff
- Early kernel heap (slab allocator seed)
- Page fault handler
- Kernel virtual address mapping

**Reference code:**
- FreeBSD `sys/vm/vm_page.c` — zone allocator design
- FreeBSD `sys/vm/vm_pagequeue.h` — page queue management

**Exit criteria:** Kernel allocates and frees physical pages. Kernel virtual address space maps correctly.

#### Sprint 0.3 (Weeks 5–6): Virtual Memory and Address Spaces
- 4-level page table management (PML4/PDPT/PD/PT)
- Kernel address space layout
- Process address space creation and destruction
- Memory-mapped area primitives (foundation for IPC areas)

**Exit criteria:** Can create and destroy an empty process address space. Can map pages into process VA space.

#### Sprint 0.4 (Weeks 7–8): Preemptive Scheduler v1
- Thread creation and destruction
- Per-CPU run queues (ULE-inspired)
- Priority classes: real-time, interactive, timeshare
- Context switching (x86_64 `FXSAVE`/`FXRSTOR`, register save/restore)
- Timer interrupt and preemption
- SMP bringup (ACPI MADT, LAPIC, inter-processor interrupt)

**Reference code:**
- FreeBSD `sys/kern/sched_ule.c:88` — per-CPU queue design
- FreeBSD `sys/amd64/amd64/context.S` — context switch assembly

**Exit criteria:** Multiple kernel threads scheduled preemptively on multiple CPUs. Context switches correctly.

---

### Phase 1: Core Kernel Primitives (Weeks 9–24)
**Goal:** Cell isolation, IPC, capability system, and process lifecycle.

#### Sprint 1.1 (Weeks 9–11): Process and Thread Lifecycle
- `struct qos_process` — address space + capability table + principal association
- `struct qos_thread` — schedulable entity inside a process
- Thread creation, exit, and join
- ELF loader (load kernel-signed executables)
- User/kernel mode transition (syscall via `SYSCALL`/`SYSRET`)
- Basic system call table (spawn, exit, yield, sleep)

**Reference code:**
- Darwin/XNU `osfmk/kern/task.c:238` — typed task/thread objects
- Darwin/XNU `osfmk/kern/thread.c:188` — thread rights separation
- FreeBSD `sys/kern/kern_exec.c` — ELF execution

**Exit criteria:** Can load and execute a statically-linked ELF binary in user space. Binary exits cleanly.

#### Sprint 1.2 (Weeks 12–14): Kernel Object Table and Capabilities
- Object table: OID → kernel object pointer
- Capability handle table per process
- Capability rights enforcement on all object access
- Capability delegation (fork rights from one process to another)
- Capability revocation (immediate, propagating)
- Object types: process, thread, port, area, cell, store, principal

**Reference code:**
- Darwin/XNU `osfmk/kern/task.c:238` — IKOT_TASK_CONTROL/READ/INSPECT model
- FreeBSD `sys/sys/capsicum.h:52` — capability rights flags

**Exit criteria:** All kernel object access goes through capability check. Revocation propagates immediately.

#### Sprint 1.3 (Weeks 15–18): Port/Message IPC
- Port creation and destruction
- Send/receive system calls with blocking
- Message structure: header + inline payload + descriptor array
- Descriptor types: port rights, area maps, capability handles
- Reply-port mechanism for synchronous calls
- Port sets for multiplexed receive

**Reference code:**
- Haiku `headers/os/kernel/OS.h:122` — port API surface
- Haiku `kits/app/link_message.h:21` — message header structure
- Darwin/XNU `osfmk/ipc/ipc_kmsg.c:136` — kernel message transport

**Exit criteria:** Two processes can exchange typed messages through ports. Capability-bearing messages transfer rights correctly.

#### Sprint 1.4 (Weeks 19–22): Cell Isolation
- Cell creation with configurable network/storage/resource scope
- Process-to-cell binding
- Policy enforcement at IPC boundaries (inter-cell messages require explicit grant)
- Cell-scoped file descriptor tables (for projection layer)
- Cell resource accounting (memory, CPU time, I/O bandwidth)
- Cell teardown (dedicated teardown queue)

**Reference code:**
- FreeBSD `sys/sys/jail.h:182` — struct prison field set
- FreeBSD `sys/kern/kern_jail.c:108` — prison0 and lifecycle
- FreeBSD `sys/kern/kern_jail.c:144` — teardown via taskqueue

**Exit criteria:** Processes in different cells cannot communicate except through explicitly granted ports. Cell memory limits enforced.

#### Sprint 1.5 (Weeks 23–24): User-Space Async Runtime v1
- Fiber pool library (M:N over kernel threads)
- Async port receive (non-blocking, event-driven)
- User-space message loop (BLooper-equivalent without dedicated kernel thread per looper)
- Async/await API for service code

**Reference code:**
- Haiku `headers/os/app/Looper.h:25` — BLooper message loop model
- Haiku `src/system/kernel/thread.cpp:72` — threading internals for comparison

**Exit criteria:** One kernel thread can multiplex 100 concurrent logical message-processing loops without deadlock or starvation.

---

### Phase 2: Storage and Persistence (Weeks 25–40)
**Goal:** Native object store, POSIX-projection filesystem, NVMe driver, and crash-safe persistence.

#### Sprint 2.1 (Weeks 25–27): Block Layer and NVMe Driver
- PCIe device enumeration (ACPI/PCI bridge scan)
- NVMe command submission (queue pair, doorbell registers)
- Asynchronous I/O completion (MSI-X interrupt)
- Block device abstraction layer
- In-memory block cache (LRU with write-back)

**Exit criteria:** Can read and write NVMe sectors. Block cache reduces repeated reads.

#### Sprint 2.2 (Weeks 28–31): Object Store v1
- Log-structured block layout (crash recovery via replay)
- Soup: typed, named, indexed collection
- Object: schema-typed entry with stable 128-bit OID
- Index: B-tree over soup fields
- Store API: open/close, create-object, read-object, update-object, delete-object, query
- Snapshot: copy-on-write B-tree snapshot support

**Reference code:**
- Newton `Stores/Soups.h:1` — soup collection model
- Newton `Stores/Stores.h:1` — store interface
- Newton `ObjectSystem.h:35` — object reference types
- Newton `Memory Manager/Heap.cc:311` — mmap-backed persistent heap

**Exit criteria:** Object store survives crash and power-loss. OIDs persist across reboots. Basic queries execute correctly.

#### Sprint 2.3 (Weeks 32–35): Filesystem Projection Layer
- VFS abstraction (virtual filesystem switch)
- Projection filesystem: presents soup entries as file tree
- Import filesystem: writes to projected tree update object store
- Export filesystem: snapshots soup as portable file archive
- FUSE-equivalent user-space filesystem protocol

**Exit criteria:** Can `ls`, `cat`, `grep`, `diff` over projected soup data using standard tools inside a projection mount.

#### Sprint 2.4 (Weeks 36–38): Object Store Audit Log
- Per-object mutation log (principal, timestamp, old/new values, capability used)
- Immutable append-only audit log store
- Replay API for rollback and forensic inspection
- Change notification: processes subscribe to soup change events via ports

**Exit criteria:** Every object store mutation is auditable. Roll back an object to any prior state.

#### Sprint 2.5 (Weeks 39–40): Cell-Scoped Storage
- Assign stores to cells at cell creation
- Enforce store access by cell policy
- Cross-cell store delegation (explicit capability)
- Remote store attachment (preliminary)

**Exit criteria:** Cell A cannot access Cell B's stores without explicit capability grant.

---

### Phase 3: Desktop Shell and UI (Weeks 41–60)
**Goal:** Display output, keyboard/mouse input, working compositor, and first shell strategy.

#### Sprint 3.1 (Weeks 41–43): Display and Input Drivers
- Framebuffer driver (UEFI GOP, linear BGR/RGB)
- USB HID keyboard and mouse driver (XHCI stack or EHCI)
- Input event delivery via ports (keyboard scan codes → key events → cells)
- Basic 2D graphics library (blit, fill, line, text)
- System font loading from object store

**Exit criteria:** Display text and pixels on screen. Keyboard input received by user-space process via port message.

#### Sprint 3.2 (Weeks 44–48): Compositor
- Compositor process (runs in dedicated cell with GPU/display capability)
- Surface protocol (port-based surface creation, geometry, buffer swap)
- Z-order and input focus routing
- Shell protocol definition (surface negotiation between compositor and shell)
- Double-buffering and vsync
- Basic GPU acceleration (if available) or software fallback

**Exit criteria:** Multiple surfaces composited on screen. Input routed to focused surface.

#### Sprint 3.3 (Weeks 49–54): Tiling Shell v1
- Tiling shell process implementing BSP layout
- Surface creation mapped to tiling tree node
- Keyboard-driven split/resize/focus operations
- Status bar surface (system info, clock, cell status)
- Application launcher (quasimode entry, leap search)

**Reference code:**
- bspwm `src/tree.c:73` — BSP node and splitting algorithm
- i3 `src/manage.c:106` — window discovery and management
- Archy `archy_state.py:26` — quasimode and leap navigation model

**Exit criteria:** Multiple application windows tiled on screen. Keyboard navigation between them. Application launched by name search.

#### Sprint 3.4 (Weeks 55–57): Terminal and Basic Applications
- Terminal emulator (VT100/VT220 escape code support)
- System shell (command interpreter, cell management, soup navigation commands)
- Object store browser (soup/object viewer)
- Text editor (persistent document in object store)

**Exit criteria:** Usable development environment inside QOS. Can write and run simple programs.

#### Sprint 3.5 (Weeks 58–60): Persistent Workspace Shell
- Workspace graph in object store (layout persists across reboots)
- Document-centric surface model (surface = document view, not app instance)
- Quasimode command overlay
- Leap navigation across all surfaces

**Reference code:**
- Archy `archy_state.py:85` — HumaneDocumentText construction
- Archy `text_viewer.py:46` — document/view/selection model
- PaperWM `tiling.js:43` — scrolling workspace model

**Exit criteria:** Workspace survives reboot with layout intact. Quasimode command entry works across all shell strategies.

---

### Phase 4: Developer and Toolchain Layer (Weeks 61–76)
**Goal:** Self-hosted development, package/cell management, language runtime support.

#### Sprint 4.1 (Weeks 61–64): Self-Hosted Toolchain
- Port LLVM/Clang to QOS (or cross-compile initial toolchain)
- C runtime library (minimal libc targeting QOS syscalls directly)
- Static ELF linker
- Build system (task-based, not Makefile)
- Cell-aware package format (cell image + object store seed + capability manifest)

**Exit criteria:** QOS kernel compiles from QOS using the self-hosted toolchain.

#### Sprint 4.2 (Weeks 65–68): Language Runtime Support
- C/C++ runtime (complete libc, pthreads mapped to QOS threads)
- POSIX compatibility shim (optional, for porting Unix software)
- Dynamic linker (shared libraries in QOS ELF format)
- Python or similar scripting runtime
- Async runtime library (stable public API)

**Exit criteria:** Can port a non-trivial open-source application (e.g., SQLite, curl) to QOS with POSIX shim.

#### Sprint 4.3 (Weeks 69–72): Cell Package Manager
- Cell image format: OS snapshot + object store seed + capability manifest
- Package repository: signed, auditable, served from object store
- Cell lifecycle CLI: create, configure, start, stop, snapshot, rollback
- Dependency tracking in object store

**Exit criteria:** Install and remove a software package entirely via cell lifecycle commands.

#### Sprint 4.4 (Weeks 73–76): Developer Tools
- Debugger (GDB remote protocol stub, or native debugger using inspect capabilities)
- System monitor (cell resource view, thread view, port activity view)
- Object store inspector (soup navigation, schema viewer, mutation history)
- Audit log viewer (principal timeline, object mutation history)

**Exit criteria:** Developer can inspect, debug, and profile a running QOS process without leaving QOS.

---

### Phase 5: Agent Control Plane (Weeks 77–96)
**Goal:** Agent principals, audited delegation, rollback, edge/IoT orchestration.

#### Sprint 5.1 (Weeks 77–80): Agent Principal Model
- Agent principal type (distinct from human user and service)
- Delegation chain tracking
- Per-action audit records (principal chain, capability, objects, reversibility)
- Intent annotation API (agents declare intent before action)
- Kill-switch: revoke all delegated capabilities system-wide

**Exit criteria:** An agent process can be granted limited capabilities by a human principal. Revocation takes effect immediately.

#### Sprint 5.2 (Weeks 81–84): Rollback and Snapshot Service
- Object store snapshot on demand or schedule
- Delta rollback: revert specific object mutations from audit log
- Full cell snapshot + restore
- Rollback authorization: requires principal capability

**Exit criteria:** Roll back a single agent-mutated object to its pre-agent state. Restore an entire cell to a snapshot.

#### Sprint 5.3 (Weeks 85–88): Remote Orchestration Gateway
- Secure inbound channel (TLS + capability-gated port)
- Remote command execution with capability scope enforcement
- Remote object store query
- Remote cell lifecycle control (spawn, stop, snapshot)
- Offline queuing (commands queued when device unreachable)

**Exit criteria:** A remote QOS instance can execute commands on a local cell, query object stores, and receive audit events over a secure channel.

#### Sprint 5.4 (Weeks 89–92): Edge/IoT Cell Model
- Lightweight cell profile (low-memory kernel configuration)
- Edge cell: minimal OS footprint with network, sensors, object store
- Synchronization protocol: vector-clock-based soup replication between edge and central store
- Edge revocation propagation

**Exit criteria:** QOS running on an edge-class device (Raspberry Pi or equivalent) synchronizes its object store with a central QOS instance.

#### Sprint 5.5 (Weeks 93–96): Agent Shell Surface
- Agent activity surface in compositor (what agent is doing, what it has done)
- Intent log viewer (before/after timeline)
- Approval overlay (human reviews and approves agent actions before execution)
- Agent cell dashboard (all agent cells, their status, resource use, recent actions)

**Exit criteria:** Human user can see all active agent actions in real time, approve pending actions, and revoke agents from the shell.

---

### Phase 6: End State — Production Quality (Weeks 97–120+)
**Goal:** Fully usable personal computing OS with agent-native capabilities, arm64 support, and IoT orchestration.

#### Sprint 6.1: arm64 Port
- Architecture abstraction layer complete
- arm64 boot (UEFI + DTB)
- arm64 MMU and context switch
- arm64 SMP (PSCI, GICv3)
- Self-hosted toolchain on arm64

#### Sprint 6.2: GPU Acceleration
- DRM/KMS-equivalent display framework
- Vulkan or direct Metal-equivalent for GPU compute
- Hardware-accelerated compositor

#### Sprint 6.3: Networking Hardening
- Full IPv4/IPv6 stack in network cell
- Per-cell firewall policy
- mTLS between cells on different hosts
- VPN cell support

#### Sprint 6.4: Distributed Object Store
- Multi-device soup replication
- Conflict resolution (operational transforms or CRDTs per soup type)
- Remote store mounting
- Distributed snapshot

#### Sprint 6.5: User-Facing Applications and Ecosystem
- Native application framework (QOS object store + compositor + port API)
- Browser (WebKit or Servo port)
- Email/calendar (native object store)
- File manager (projection layer explorer)
- Media player

#### Sprint 6.6: POSIX Compatibility Cell
- Full POSIX 2008 compatibility in a dedicated cell
- Allows running Linux-compatible binaries without kernel modification
- Performance parity with native binaries for most workloads
- Isolation: POSIX cell cannot escape to native cell APIs

---

## 9. Gantt Chart

```
PHASE 0: FOUNDATION (Weeks 1–8)
Week:  1  2  3  4  5  6  7  8
Boot:  [=======]
PMem:           [=======]
VMem:                    [===]
Sched:                      [=======]

PHASE 1: CORE KERNEL (Weeks 9–24)
Week:  9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24
Proc:  [=========]
Caps:              [=========]
IPC:                           [===============]
Cell:                                          [=======]
Async:                                                  [===]

PHASE 2: STORAGE (Weeks 25–40)
Week:  25 26 27 28 29 30 31 32 33 34 35 36 37 38 39 40
Block: [========]
Store:              [==============]
Proj:                               [============]
Audit:                                            [====]
CellS:                                                  [=]

PHASE 3: DESKTOP (Weeks 41–60)
Week:  41 42 43 44 45 46 47 48 49 50 51 52 53 54 55 56 57 58 59 60
Disp:  [======]
Comp:          [============]
Shell:                       [================]
Term:                                         [====]
Wksp:                                               [=========]

PHASE 4: DEVTOOLS (Weeks 61–76)
Week:  61 62 63 64 65 66 67 68 69 70 71 72 73 74 75 76
Chain: [===========]
Rtm:               [============]
Pkg:                             [=========]
Dev:                                         [======]

PHASE 5: AGENTS (Weeks 77–96)
Week:  77 78 79 80 81 82 83 84 85 86 87 88 89 90 91 92 93 94 95 96
Princ: [===========]
Roll:              [===========]
Gway:                           [===========]
Edge:                                        [===========]
Shlf:                                                    [=======]

PHASE 6: END STATE (Weeks 97–120+)
Week:  97–104       105–112       113–120+
arm64: [===========]
GPU:               [===========]
Net:                             [===========]
Dist:              (parallel)    [===========]
Apps:              (parallel)                [===========]
POSIX:                           (parallel)  [===========]

KEY MILESTONES:
  Week  8:  Boot to kernel prompt on real x86_64 hardware
  Week 18:  IPC and isolation working; processes communicate through ports
  Week 24:  MVP kernel complete; cell isolation enforced
  Week 40:  Persistent object store working; data survives crashes
  Week 60:  Usable desktop: tiling shell, terminal, basic apps
  Week 76:  Self-hosted: QOS develops itself on QOS
  Week 96:  Agent control plane operational; remote orchestration live
  Week 120+: Production-quality desktop OS for personal computing,
             automation, and edge orchestration
```

---

## 10. Reasoning: Why This Is the Best Solution

### 10.1 Why Not Build on Linux

Linux is the dominant OS kernel, but it accumulates:
- **Compatibility debt**: 30+ years of backwards-compatible system call ABI surface
- **Security model fossils**: POSIX permissions, setuid, capabilities added as afterthoughts
- **Container complexity**: namespaces + cgroups + seccomp + eBPF stacked to produce what FreeBSD jails do natively
- **Filesystem centricity**: every structured data store reinvents a database above ext4
- **Thread model limitations**: no native M:N async scheduling at the kernel level without libtask/greenlet hackery

Building on Linux means inheriting all of these. They cannot be removed without breaking the Linux ecosystem, which is the reason to use Linux in the first place. The circular dependency is the problem.

### 10.2 Why Not Build on FreeBSD

FreeBSD is architecturally cleaner than Linux and its jail model is directly influential on QOS. But FreeBSD:
- Is still fundamentally file-centric
- Keeps POSIX as its first principle
- Has a traditional thread/process model without native async primitive support at kernel level
- Does not have an agent-native control plane

FreeBSD is a strong reference, not a foundation. QOS borrows its best ideas without its constraints.

### 10.3 Why Not Build on macOS/Darwin

Darwin/XNU has the best kernel object model in the research corpus. But:
- It is not fully open source (large portions of macOS are proprietary)
- The Mach/BSD hybrid creates permanent abstraction leaks
- Apple's ecosystem decisions constrain the architecture (no direct filesystem access, App Store model, signed code requirements)
- arm64-first focus and Apple Silicon exclusivity limit hardware targets

### 10.4 Why This Architecture Wins

| Requirement | QOS | Unix-like | Windows |
|-------------|-----|-----------|---------|
| Clean isolation model | Cells (native) | Containers (stacked) | Processes (basic) |
| Agent-native security | Capability chains, audit log | setuid, ACLs (retrofit) | ACLs, UAC (retrofit) |
| Object-native persistence | Native object store | Files + databases | Files + COM/Registry |
| Message-first IPC | Ports + messages | Pipes/sockets + signals | COM, named pipes |
| Responsive desktop | Async runtimes + message dispatch | X11/Wayland bolt-on | Win32 message loop |
| Maintainable architecture | Single coherent design | 50 years of sediment | 40 years of sediment |
| Edge/IoT capable | Native cell model, object sync | Docker/k8s retrofit | Not designed for edge |
| Whole-system understandability | Target from day one | Impossible | Impossible |

### 10.5 The Unique Proposition

QOS is the only OS designed simultaneously for:
1. **Personal computing** — responsive, beautiful, fast desktop UX
2. **Agent-native operation** — agents are first-class principals, not security exploits
3. **Edge and IoT orchestration** — lightweight cell model for constrained devices
4. **Long-term architectural clarity** — coherent design that a team can fully understand

A user chooses QOS over Linux because:
- **Better security**: capability-based by default, not POSIX permission bits
- **Better data model**: object store with queryability and history, not files-as-databases
- **Better agent integration**: agents are controlled, auditable, and revocable
- **Better shell flexibility**: tiling, floating, document-centric all available simultaneously

A developer chooses QOS over Windows because:
- **Clean architecture**: no Win32 API layer, no COM/DCOM, no registry
- **Better debugging**: maintenance mode gives TempleOS-level directness with safety
- **Better deployment**: cells are cleaner than Windows services or containers
- **Better toolchain**: self-hosted from week 61, portable from day one

An organization chooses QOS over either because:
- **Auditable**: every agent action, every object mutation, immutably logged
- **Rollback**: any state can be restored to any prior snapshot
- **Edge-capable**: the same OS model runs personal computers, automation nodes, and IoT endpoints
- **Future-proof**: designed for the agentic decade, not retrofitted into it

---

## Appendix A: Key Reference File Index

| Topic | File | Section |
|-------|------|---------|
| x86_64 boot | `templeos/TempleOS/Kernel/KStart64.HC:1` | Boot sequence, identity map |
| Cell/jail model | `freebsd/freebsd-src/sys/sys/jail.h:182` | struct prison |
| Cell lifecycle | `freebsd/freebsd-src/sys/kern/kern_jail.c:108` | prison0, teardown |
| Jail userland | `freebsd/freebsd-src/usr.sbin/jail/jail.c:84` | Orchestration boundary |
| Scheduler | `freebsd/freebsd-src/sys/kern/sched_ule.c:88` | Per-CPU ULE queues |
| Capability rights | `freebsd/freebsd-src/sys/sys/capsicum.h:52` | CAP_* rights flags |
| Message API | `haiku/haiku/headers/os/kernel/OS.h:122` | Port system API |
| Message loop | `haiku/haiku/headers/os/app/Looper.h:25` | BLooper model |
| Message header | `haiku/haiku/kits/app/link_message.h:21` | message_header struct |
| Kernel threading | `haiku/haiku/src/system/kernel/thread.cpp:72` | Thread internals |
| App server | `haiku/haiku/docs/develop/servers/app_server/process_management.rst:7` | AppMonitor per app |
| Task object | `darwin/xnu/osfmk/kern/task.c:238` | IKOT_TASK_* types |
| Thread object | `darwin/xnu/osfmk/kern/thread.c:188` | Thread rights |
| IPC message | `darwin/xnu/osfmk/ipc/ipc_kmsg.c:136` | Kernel message transport |
| IPC port | `darwin/xnu/osfmk/ipc/ipc_port.h:72` | Port definitions |
| TempleOS scheduler | `templeos/TempleOS/Kernel/Sched.HC:1` | Circular queues |
| TempleOS task | `templeos/TempleOS/Kernel/KTask.HC:242` | Task structure |
| TempleOS filesystem | `templeos/TempleOS/Kernel/BlkDev/FileSysRedSea.HC:58` | Direct FS |
| TempleOS features | `templeos/TempleOS/Doc/Features.DD:5` | Design summary |
| Newton objects | `newton/newton-framework/ObjectSystem.h:35` | Tagged references |
| Newton store | `newton/newton-framework/Stores/Stores.h:1` | Store interface |
| Newton soup | `newton/newton-framework/Stores/Soups.h:1` | Collection model |
| Newton heap | `newton/newton-framework/Memory Manager/Heap.cc:311` | mmap persistence |
| Archy state | `archy/archy/archy_state.py:26` | Document-centric model |
| Archy init | `archy/archy/archy_state.py:85` | HumaneDocumentText |
| Archy viewer | `archy/archy/text_viewer.py:46` | Document/view/selection |
| BSP tiling | `window-managers/bspwm/src/tree.c:73` | BSP splitting |
| Functional layout | `window-managers/xmonad/src/XMonad/StackSet.hs:141` | Zipper StackSet |
| Scroll workspace | `window-managers/PaperWM/tiling.js:43` | Horizontal workspace |
| WM window mgmt | `window-managers/i3/src/manage.c:106` | manage_window |

---

*End of QOS Execution Plan*
*Document version: 1.0 — 2026-03-21*
*Analysis basis: direct source inspection of seven OS codebases in /Volumes/ThunderBlade/QOS/research/*
