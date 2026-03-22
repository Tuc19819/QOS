# Operating System Analysis Plan

## Purpose

This project starts from scratch.

The goal is not to reproduce an existing operating system, desktop model, or ecosystem. The goal is to identify the best ideas across operating systems, interface models, data models, security boundaries, and execution environments, then determine which of those ideas still make sense when freed from ecosystem inertia, historical accident, and compatibility pressure.

We will study existing systems as evidence, not as templates. We will reuse code when it accelerates understanding or enables a strong design. We will avoid reusing code when it drags old assumptions, weak abstractions, or legacy constraints into the new system.

## Core Thesis

We are building toward a new operating system that should:

- Prefer coherent design over tradition.
- Prefer understandable mechanisms over accidental complexity.
- Prefer long-term leverage over short-term familiarity.
- Stay open to radical models if they outperform file/process/window conventions.
- Treat the future as agentic, distributed, and embedded across edge devices, local machines, and IoT environments.

This means analysis must cover both historical lessons and future pressures:

- Human-driven desktop responsiveness.
- Agent-driven automation and orchestration.
- Local-first control with optional remote delegation.
- Edge and IoT control surfaces.
- Trust, containment, and recovery in systems that may act autonomously.

## Research Position

We are not starting with decisions already made.

We are explicitly willing to challenge:

- Filesystems as the default data model.
- Processes and containers as the dominant isolation unit.
- Unix permission and safety models as the only sane baseline.
- Conventional desktop metaphors.
- Existing window management assumptions.
- App-centric versus document-centric versus agent-centric computing.

We are also explicitly not rejecting established ideas just because they are old. If jails, filesystems, processes, tiling, floating windows, or zooming/spatial interfaces remain the best answer after analysis, we will keep them. The standard is fitness, not novelty.

## Primary Research Questions

### Data Model

- Should the system center files, objects, soups, capabilities, or some hybrid?
- What does Newton-style soup storage offer that modern filesystems do not?
- Can object databases become first-class system primitives without becoming opaque or fragile?
- How should agents, users, and services address data: path, identity, capability, query, graph, or memory object?
- What is the right persistence model for local devices, edge nodes, and distributed peers?

### Isolation and Control

- Are jails a better base abstraction than containers for system integrity and simplicity?
- Which isolation model scales best across local processes, services, agents, edge nodes, and devices?
- When is Unix-style safety a feature, and when is it needless friction?
- What does TempleOS teach about direct control, whole-system understandability, and the cost of removing protection boundaries?
- Can the system expose high-control modes without inheriting TempleOS-level risk?

### Concurrency and Responsiveness

- Is Haiku’s heavy multithreading model genuinely better for responsiveness, or does it shift complexity into debugging and correctness?
- Which concurrency model best supports interactive UX, background agents, and distributed coordination?
- What should be the unit of scheduling: thread, task, actor, message loop, fiber, capability domain, or something else?
- How do we design for deterministic behavior where it matters, without sacrificing throughput?

### System Cohesion

- What do complete systems like FreeBSD teach about kernel-userland coherence?
- What does Debian teach about ecosystem scale, packaging discipline, and the cost of modular sprawl?
- What does Darwin teach about hybrid kernel lineage and partial openness?
- Where should we optimize for a unified system versus replaceable components?

### Interface Model

- Should the system expose applications, documents, spaces, commands, objects, or agents as its primary interaction model?
- What can be learned from Archy and Raskin-style interface ideas without committing to them up front?
- Are window managers merely policy layers, or are they evidence for deeper interaction patterns worth preserving?
- If zooming, spatial, tiling, floating, or scrolling workspace concepts are valuable, can they be incorporated later as optional shells rather than core architecture?

### Agentic and Distributed Future

- How should an operating system behave when local and remote agents are first-class participants?
- How should permissions, intent, auditability, and rollback work when software acts on behalf of users?
- How should the system coordinate control of IoT and edge compute infrastructure?
- Can one OS model support personal computing, automation nodes, and embedded control endpoints without collapsing into lowest-common-denominator design?

## Source Bases and What We Expect to Learn

### FreeBSD

- Study jails, system cohesion, base system layout, init and service structure, networking, storage, and operational simplicity.
- Key lens: coherent whole-system engineering versus Linux-style ecosystem aggregation.

### Debian

- Study packaging, dependency management, policy, system integration, and the consequences of extreme ecosystem scale.
- Key lens: where modularity enables growth and where it becomes architectural fog.

### Haiku

- Study responsiveness, messaging, desktop architecture, pervasive threading, and BeOS-derived system assumptions.
- Key lens: whether thread-heavy design produces a materially better interactive system.

### Newton Research + Documentation

- Study soups, object persistence, sync model, identity of data, and post-file paradigms.
- Key lens: whether a modern object-centered OS can outperform file-centered models for both humans and agents.

### Archy

- Study text-centric and application-light interaction concepts.
- Key lens: whether continuous information space models should influence shell, search, command, or agent interaction layers.

### Window Managers

- Study tiling, floating, spatial, and scrolling workspace approaches.
- Key lens: what belongs in core system architecture versus optional UI policy.

### Darwin / XNU

- Study hybrid design, IPC lineage, kernel boundaries, and what Apple exposes versus withholds.
- Key lens: how partial openness and mixed lineage affect system coherence.

### TempleOS

- Study radical simplicity, full-system control, no-protection environments, unified language-runtime-shell ideas, and single-author comprehensibility.
- Key lens: what we can borrow from its directness without inheriting its unsafe operating model.

## Method

We will analyze in stages.

### Stage 1: Source Intake and Orientation

- Confirm local source availability.
- Record revisions, caveats, and build constraints.
- Identify key directories, subsystems, and documentation entry points.
- Produce a short orientation note for each code base.

### Stage 2: Thematic Reading

For each source base, extract evidence related to:

- Data model
- Isolation model
- Scheduling and concurrency
- Security and trust
- UI and interaction model
- Developer ergonomics
- Build and system composition
- Extensibility

### Stage 3: Cross-System Comparison

Create comparative notes that directly answer project questions, such as:

- Soups vs filesystems
- Jails vs containers
- Unix safety vs TempleOS control
- Haiku multithreading vs alternative concurrency models
- Unified OS versus package ecosystem composition
- App-centric UI versus text, object, or agent-centric models

### Stage 4: Future Pressure Testing

Evaluate each promising idea against future requirements:

- Agent-driven operation
- Local autonomy with auditability
- Edge and IoT control
- Intermittent connectivity
- Human override and emergency recovery
- Secure remote orchestration
- Distributed state and synchronization

### Stage 5: Decision Framing

Only after evidence gathering, produce candidate architectural directions:

- Core data model options
- Isolation and security options
- Execution model options
- UI model options
- Distribution model options

At this stage we will decide:

- What must be native.
- What can be layered.
- What can be imported.
- What should be rejected.

## Rules for Reuse

Reuse is allowed when it is enabling.

Reuse should be favored when:

- It saves time without imposing conceptual debt.
- It already embodies a design we independently want.
- It can remain modular and replaceable.
- It provides reference implementations for benchmarking and comparison.

Reuse should be rejected when:

- It smuggles in assumptions we have not accepted.
- It forces compatibility constraints too early.
- It introduces ecosystem dependency as a design substitute.
- It makes later simplification harder.

## Rules for Architectural Commitment

We will avoid premature commitment in the following areas:

- Files versus objects as the core storage model.
- Process, jail, actor, or agent as the primary isolation boundary.
- POSIX compatibility as a first principle.
- Desktop shell assumptions.
- Window manager style as core architecture.
- Raskin-style zooming or text-centric paradigms as mandatory UI foundations.

If concepts like Archy, zooming interfaces, or advanced window management can be incorporated later with low architectural cost, that is preferred over baking them into the foundation before the evidence supports it.

## Deliverables

The analysis phase should produce:

- One orientation note per code base.
- One thematic note per major question.
- One comparison matrix across systems.
- One future-pressure assessment document.
- One shortlist of candidate OS architecture directions.
- One explicit list of ideas to borrow, layer, defer, and reject.

## Immediate Next Steps

1. Create orientation notes for FreeBSD, Haiku, Newton, Debian, Darwin, TempleOS, Archy, and the window-manager set.
2. Build a comparison framework so every source is read against the same questions.
3. Start with the highest-leverage themes: data model, isolation, concurrency, and control.
4. Delay UI architecture conclusions until the system model is clearer.
5. Treat agentic and edge/IoT operation as first-class evaluation criteria from the start, not as later add-ons.
