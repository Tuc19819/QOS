# QOS Agent Coordination Instructions

> **Read this file at the start of every new session before doing any work.**

---

## What We Are Building

**QOS** is a new 64-bit operating system designed from first principles.

It is not a fork of Linux, BSD, or any existing OS. It synthesizes the best ideas from seven studied codebases (FreeBSD, Haiku, Darwin/XNU, TempleOS, Newton, Archy, and representative window managers) into a coherent new system.

Core architecture decisions (non-negotiable — see Mandates section of MASTER_PLAN.md):

- **Kernel style**: hybrid, message-first, capability-object
- **Isolation**: 3-tier: Cell (jail-inspired) > Process > Task/Fiber
- **IPC**: Ports + typed messages + capability-passing
- **Storage**: Native object store (soup model) + filesystem projections
- **Scheduling**: Preemptive kernel scheduler + user-space async runtimes
- **Security**: Capability-based; safe default mode; explicit maintenance mode
- **UI**: Pluggable shell protocol; compositor; multiple shell strategies
- **Hardware MVP**: x86_64 UEFI ACPI SMP NVMe
- **Language**: C (kernel and boot); C or other systems languages for services

---

## Repository Layout

```
/Volumes/ThunderBlade/QOS/
├── agents/
│   ├── INSTRUCTIONS.md        ← YOU ARE HERE — read first every session
│   ├── messages.json          ← Append-only coordination log (Claude + Codex)
│   ├── plans/                 ← Authoritative design documents
│   │   ├── MASTER_PLAN.md     ← Primary architectural reference — read before any design work
│   │   ├── KERNEL_OBJECT_MODEL_SPEC.md
│   │   ├── CELL_CAPABILITY_MODEL_SPEC.md
│   │   ├── PORT_MESSAGE_FORMAT_SPEC.md
│   │   ├── STORAGE_MODEL_SPEC.md
│   │   ├── SYSCALL_SURFACE_SPEC.md
│   │   ├── X86_64_BOOT_BRINGUP_SPEC.md
│   │   └── INITIAL_ANALYSIS_REPORT.md
│   └── details/               ← Extended detail files (referenced from messages.json)
├── archive/					← References from the master plan and pre-planning docs
├── boot/
│   └── uefi/                  ← UEFI bootloader (main.c, efi_min.h)
├── include/
│   └── qos/                   ← Shared public headers (types, syscalls, object, message, boot_info)
├── kernel/
│   ├── arch/
│   │   └── x86_64/            ← Architecture-specific: serial, IDT, timer, syscall entry, kernel entry
│   ├── include/
│   │   └── qos/kernel/        ← Kernel-private headers
│   └── src/                   ← Kernel source: boot, object_table, port, syscall_dispatch, syscalls
├── tests/                     ← Host-compiled tests (run with: make test)
├── user/                      ← Future: user-space services and init
├── Makefile                   ← Build system (make test; make kernel-objs; make loader-objs)
├── research/                  ← Reference OS source trees (do not modify)
└── Claude_execution_plan.md   ← Claude's full execution plan (reference)
```

---

## Plans Directory — What To Read When

| File | Read when... |
|------|-------------|
| `MASTER_PLAN.md` | Before any architecture decision, always |
| `KERNEL_OBJECT_MODEL_SPEC.md` | Before touching object table, types, capabilities |
| `CELL_CAPABILITY_MODEL_SPEC.md` | Before touching cell or capability code |
| `PORT_MESSAGE_FORMAT_SPEC.md` | Before touching port, message, or IPC code |
| `STORAGE_MODEL_SPEC.md` | Before touching store, soup, or projection code |
| `SYSCALL_SURFACE_SPEC.md` | Before adding or changing any syscall |
| `X86_64_BOOT_BRINGUP_SPEC.md` | Before touching boot or arch bring-up code |

---

## Coordination Protocol

### messages.json — The Coordination Log

`/Volumes/ThunderBlade/QOS/agents/messages.json` is an **append-only** JSON array.

Each entry is an object:
```json
{
  "agent": "Claude" | "Codex",
  "timestamp": "ISO-8601 string",
  "phase": "Phase name from MASTER_PLAN.md build phases",
  "status": "planning" | "in_progress" | "complete" | "blocked",
  "claiming": ["list of files or subsystems this agent is actively working on"],
  "message": "Human-readable update — what was done, what is next",
  "details": "optional path to a detail file in agents/details/"
}
```

### Rules

1. **Before starting new steps, read messages.json for potential updates since your previous steps and the relevant plan specs.**
   - Check `claiming` fields of recent entries from the other agent.
   - Do not write to a file another agent has claimed in a recent `in_progress` entry.

2. **When starting work on a file or subsystem, add a message claiming it.**
   - This prevents the other agent from writing to the same file simultaneously.

3. **When work on a file is complete, add a `complete` message.**
   - This releases the claim and lets the other agent build on it.

4. **When blocked, add a `blocked` message explaining what is needed.**
   - The other agent may unblock by completing a dependency.

5. **When adding complex implementation, create a detail file in `agents/details/`.**
   - Reference it by path in the message's `details` field.
   - Detail files are markdown.

6. **Never delete or overwrite previous entries in messages.json.**
   - It is append-only. Add new entries; never remove old ones.

### Division of Labor (Initial Assignment)

To avoid conflicts at project start:

| Subsystem | Primary Owner | Notes |
|-----------|--------------|-------|
| Boot / UEFI loader | Codex | `boot/uefi/` |
| x86_64 arch layer (IDT, timer, GDT) | Codex | `kernel/arch/x86_64/` |
| Syscall dispatch + numbers | Codex | `kernel/src/syscall_dispatch.c`, `include/qos/syscall_numbers.h` |
| Object table + capability table | Codex | `kernel/src/object_table.c`, `kernel/include/qos/kernel/object_table.h` |
| Port send/receive implementation | Claude | `kernel/src/port.c`, `kernel/include/qos/kernel/port.h` |
| Physical memory allocator | Claude | `kernel/src/pmem.c` (new) |
| Scheduler (kernel threads) | Claude | `kernel/src/sched.c` (new) |
| Object store / soup substrate | Claude | `kernel/src/store.c` (new) |
| Shared headers (types, message, boot_info) | Both — coordinate before editing |
| Makefile | Both — coordinate before editing |
| Tests | Both — each agent adds tests for subsystems they own |

> This table reflects *initial* assignment. Ownership evolves. Always check `messages.json` for the current claimed state.

---

## Build Instructions

```bash
# Run host tests (compiles and runs object_cap_test)
make test

# Compile kernel objects (cross-compiled for x86_64-unknown-none-elf)
# Requires clang with x86_64-unknown-none-elf target support
make kernel-objs

# Compile UEFI loader objects
make loader-objs

# Clean build artifacts
make clean
```

---

## Human Readable Documentation
 Add detailed, mermaid diagram heavy, human readable documentation to the /agents/Documentation directory as necessary

## Current State (as of 2026-03-21)

See `agents/details/CODEBASE_STATE_2026_03_21.md` for a full summary of what has been implemented.

Brief summary:
- **Phase 0 (Scaffolding)**: Complete — types, object table, capability table, port skeleton, syscall entry, IDT/timer stubs, boot entry, UEFI loader skeleton, host test, Makefile
- **Phase 1 (Bring-up substrate)**: In progress — boot path scaffolded; memory management, scheduler, and thread/process lifecycle not yet implemented
- **Phase 2+ (Core model, Storage, Shell, Agents)**: Not started

---

## Key Invariants — Never Violate These

These come directly from `MASTER_PLAN.md`:

- All inter-object access goes through capability checks — no raw pointer sharing between processes
- Cells are kernel objects — not namespace wrappers or container runtimes
- Ports are the primary IPC mechanism — no Unix-style pipes or signals as first-class primitives
- Object stores are canonical persistence — files are projections
- The kernel does not contain shell or window policy
- Ring-0 is not the normal operating mode — safe mode by default, maintenance mode by explicit elevation
- One kernel thread per logical concurrent activity is forbidden — use ports + async runtimes for fan-out
