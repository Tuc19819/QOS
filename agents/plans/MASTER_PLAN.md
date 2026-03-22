# QOS Master Plan

## Purpose

This document is the consolidated master plan for QOS.

It synthesizes:

- [`INITIAL_ANALYSIS_REPORT.md`](/Volumes/ThunderBlade/QOS/archive/INITIAL_ANALYSIS_REPORT.md)
- [`Claude_execution_plan.md`](/Volumes/ThunderBlade/QOS/archive/Claude_execution_plan.md)

Check these for details in the context of this master plan. Both plans independently converged on the same core architecture. That convergence is meaningful. It suggests the design direction is not an arbitrary preference but the result of the same evidence pushing toward the same answer.

This master plan captures the strongest shared conclusions, keeps the parts that are clearly better from each plan, and makes a few adjustments after reflecting on both together. We are calling this, not just a modern OS, but the first post modern OS.

## Reflection

## Where both plans strongly agree

Both plans independently select:

- a **64-bit-only** system
- a **hybrid kernel**
- **cell-based isolation** instead of container-first architecture
- **message-first IPC** with ports and typed messages
- a **canonical object store** with **filesystem projections**
- a **safe default mode** with explicit **maintenance mode**
- a **pluggable shell model**
- **x86_64 with UEFI and ACPI** as the MVP hardware target
- an **agent-native** future with auditability, delegation, rollback, and edge/IoT control

That shared core is now the foundation of QOS.

## What my earlier plan got right

- It was stronger on the architectural tradeoffs:
  - why cells beat containers
  - why soups plus file projections beat pure files or pure object databases
  - why Haiku's message-first model should be adopted but not copied literally as one-thread-per-activity
  - why TempleOS should influence recovery and directness, not default safety
- It more clearly framed shell policy as separate from kernel truth.

## What Claude's plan got right

- It was stronger on execution structure and subsystem sequencing.
- It more clearly emphasized:
  - brokered capability issuance
  - maintenance mode as cryptographically gated
  - user-space-first service placement for some higher-risk subsystems
  - explicit phased delivery from kernel bring-up through control plane

## What changes after seeing both together

Three clarifications become stronger:

1. **Capabilities should usually be broker-issued, not ambiently created everywhere.**
2. **The network stack and distributed control plane should start user-space first**, not kernel first.
3. **Distributed replication, edge fleet behavior, and advanced agent orchestration must be designed early but deferred operationally out of the MVP critical path.**

Those are the main refinements from the synthesis.

## Final Direction

QOS will be:

- a **64-bit-only hybrid operating system**
- with **cell-based isolation**
- **ports/messages** as the native coordination mechanism
- a **canonical object store** with **filesystem projections**
- a **preemptive kernel scheduler**
- **user-space async runtimes** for high-fanout concurrency
- a **safe default mode**
- an explicit **maintenance mode**
- a **pluggable shell contract**
- an **agent-ready control plane**

## Architectural Decisions

## 1. Kernel style

Use a **hybrid kernel**, not:

- a monolithic Unix clone
- a pure microkernel ideology project

Kernel responsibilities:

- memory management
- scheduler
- interrupt handling
- capability/object table
- ports/messages
- cells/processes/threads/areas
- minimal storage substrate
- minimal device substrate
- audit hooks

User-space responsibilities:

- shells and compositors
- network stack initially
- service registry and brokers
- distributed control plane
- projection services
- most policy

## 2. Isolation

The primary administrative boundary is the **cell**.

Cells scope:

- processes
- namespaces
- quotas
- stores
- mounted projections
- device grants
- policy bundles
- audit scopes
- agent rules

Containers, images, and package layering are not kernel ontology.

## 3. Authority

The primary authority model is **capabilities**.

Capabilities must be:

- explicit
- attenuable
- delegable
- revocable
- auditable

High-risk capabilities should typically be issued by brokers:

- device broker
- projection broker
- remote-control broker
- maintenance broker

## 4. IPC

The primary IPC primitive is the **port**.

Ports support:

- async messaging
- request/reply
- capability transfer
- area transfer
- typed message descriptors

Everything important should compose through this model.

## 5. Storage

Canonical persistence is:

- store
- soup
- object

Filesystems remain available as projections for:

- source trees
- build artifacts
- compatibility
- import/export
- debugging

This means:

- files are not the only truth
- but files remain first-class tooling surfaces

## 6. Execution model

Use three layers:

1. kernel threads
2. ports/messages
3. user-space async tasks/fibers/actors

This keeps responsiveness without forcing one kernel thread per conceptual activity.

## 7. Safety and control

Default mode:

- isolated
- capability-enforced
- audited

Maintenance mode:

- explicit
- physically or cryptographically gated
- highly privileged
- fully audited
- time- or scope-bounded when practical

TempleOS's directness belongs here, not in normal operation.

## 8. Object Scripting Protocol

Every live QOS object is scriptable through a structured, typed,
capability-gated message protocol. This is derived from and substantially
extends the BeOS/Haiku `hey` / `BMessage` scripting model.

Key decisions:

- Every kernel object type (cell, process, thread, port, area, store, audit
  stream) exposes a **property suite** — a named, versioned schema of
  scriptable properties.
- Property access requires a **capability with explicit property rights**
  (`PROP_READ`, `PROP_WRITE`, `PROP_DO`, `PROP_WATCH`, etc.). No ambient
  access, unlike BeOS where any process can script any app.
- The same protocol works **locally and remotely** — remote scripting is
  identical syntax, authenticated via the cell gateway principal.
- **Watch/subscribe**: callers can subscribe to property change events on any
  watchable property, receiving typed notifications through a port.
- **Transactional mutations**: groups of scripted changes can be bundled into
  atomic transactions with rollback support.
- **Automatic audit trail**: every mutation appends a typed record to the
  cell's audit stream — who, what, when, old value, new value.
- **Cross-cell read-only caps**: a monitor cell can be granted narrow
  PROP_READ capabilities for specific suites in other cells — the foundation
  for AI operations agents and system health dashboards.
- The native shell `qsh` is a **typed object scripting language** — not a
  text-processing language. Variables are typed QOS values; operations
  go through the scripting protocol.

This is far more powerful than POSIX shell scripting for system management,
AI agent integration, and remote operations.

Full spec: `agents/plans/OBJECT_SCRIPTING_SPEC.md`
Design doc + BeOS comparison: `agents/Documentation/OBJECT_SCRIPTING_PROTOCOL.md`

## 9. Shell model

The shell is policy, not kernel truth.

QOS must support:

- conventional windows
- tiling
- floating
- scrolling workspaces
- document-centric workspaces
- command/search overlays
- agent surfaces

The MVP shell should be pragmatic, but the architecture must not trap the system in one shell worldview.

## 9. MVP hardware

The MVP target is:

- `x86_64`
- `UEFI`
- `ACPI`
- `SMP`
- `NVMe`
- framebuffer first

`arm64` is second-stage tier-1.

## Bring-Up Phase Gate

The current first-CPL3 path is a diagnostic milestone, not final userspace
bootstrap.

Userspace bootstrap is only complete when:

- the bootstrap process executes on its own process CR3
- kernel fault, interrupt, and scheduler re-entry work under that CR3
- the bootstrap contract is broker-oriented rather than direct-cap heavy

Until that gate is crossed, active bring-up is expected to happen on real
`x86_64` tooling rather than through host-only structure work.

## MVP Priorities

The MVP exists to prove:

- the boot path
- the object/capability model
- the port/message model
- the cell/process/thread model
- the object-store foundation
- the file projection bridge
- a usable shell path

The MVP does **not** need to prove:

- full distributed replication
- advanced fleet orchestration
- multi-arch parity
- rich graphics acceleration

## Build Strategy

QOS should be built in this order:

### Phase 0: Documentation to scaffolding

- specs
- headers
- kernel object skeletons
- syscall table
- boot info contract

### Phase 1: Bring-up substrate

- UEFI loader
- boot handoff
- early serial console
- x86_64 exception and syscall entry
- object and cap tables
- timer and scheduler stub

### Phase 2: Core kernel model

- areas
- ports
- thread and process bring-up
- first diagnostic CPL3 entry
- real process-CR3 userspace bootstrap

### Phase 3: Storage substrate

- store object
- soup object
- object insert/get
- snapshots
- readonly file projection

### Phase 4: Isolation and policy

- cells
- quotas
- capability delegation
- broker services

### Phase 5: Shell and usability

- framebuffer shell or minimal compositor
- service discovery
- projection browsing
- object inspection tooling

### Phase 6: Agent and edge path

- audit streams
- reversible commands
- local agent runtime
- remote control prototype

## Mandates

- **No compatibility-first architecture.**
- **No container-first kernel abstraction.**
- **No file-only worldview.**
- **No ring-0-only default operating mode.**
- **No one-thread-per-idea execution model.**
- **No shell policy baked into the kernel.**
- **No agent system without explicit delegation and audit.**
- **No distributed complexity allowed to block the MVP.**

## What QOS Is Optimizing For

QOS is optimizing for:

- coherence
- inspectability
- delegation clarity
- responsiveness
- recovery
- local-first control
- agentic operation
- edge/IoT extensibility

It is not optimizing first for:

- POSIX purity
- binary compatibility
- container ecosystem compatibility
- historical conventions

## Immediate Next Implementation Track

1. Establish a real build system.
2. Add x86_64 syscall entry and kernel ABI glue.
3. Add UEFI loader and boot info handoff.
4. Add early serial console.
5. Add host-side tests for object/cap allocation.
6. Add timer/exception scaffolding next.

## Final Summary

After comparing both plans, the answer is not to average them. The answer is that they already agree on the right core.

The final hybrid is:

- my plan's architectural discipline and tradeoff reasoning
- plus Claude's stronger execution phasing, broker emphasis, and maintenance-mode gating

That combination is now the working direction for QOS.
