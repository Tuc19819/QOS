# QOS Plan vs. Implementation Review
*Claude — 2026-03-21*

---

## Overall Assessment

The implementation is architecturally faithful and technically excellent. The object model, capability system, IPC, storage, and bootstrap path all execute the plan's vision with high quality. However, **the execution order has drifted**: the team built deep kernel infrastructure and the bootstrap hardware path faster than planned, while skipping some earlier-phase items that are prerequisites for the next major milestones.

The system is 100% ready to move to x86 hardware for the kernel infrastructure work. Before the shell can exist, a few specific gaps need to close first.

---

## What Is Solid and Correct

**No changes needed here — stay the course:**

**Object/capability model:** Faithful to the plan. Rights, attenuation, delegation, revocation, auto-cascade — all correct. The plan called for broker-issued capabilities; the table infrastructure for that exists. This is a strong foundation.

**Port/IPC:** `send`, `recv`, `call`, `reply` are all wired. The descriptor format supporting capability transfer through messages is clean and matches the spec. Non-blocking semantics are the right interim choice until the scheduler drives timer interrupts.

**Store/soup:** The plan called for a canonical object store with typed collections. What was built is exactly that. Schema enforcement, entry versioning, tag queries, snapshot/rollback — all correct. Memory-backed (no persistence) is the right Phase 3 choice.

**Cells:** Structure is correct. State machine, process attachment, root cell auto-creation — all good.

**Bootstrap/CPL3 path:** This is ahead of the plan and in good shape. The UEFI loader → boot info → kernel init → process/thread creation → user code page → `iretq` chain is working. The bootstrap manifest passing initial capabilities to the first user process is exactly what the plan described.

**Test discipline:** 633 tests, 15 binaries, all passing. This is unusually thorough for a kernel this early and should be maintained.

---

## What Needs to Change Before Phase 5

These are specific items that must be resolved before the shell phase begins. They are not optional.

---

### 1. Per-Process Address Space Isolation — Must Fix Before Shell

**Current state:** The bootstrap user thread enters CPL3 using the *active kernel CR3* (`qos_x86_64_active_cr3_phys()` in boot.c line 605). The process's private PML4 was allocated but is not the live page table on first entry.

**What this means:** CPL3 privilege drop works, but all "user processes" share the kernel's address space view. Any user process can potentially read any kernel memory that is identity-mapped. This is not isolation.

**Plan says:** Each process has its own virtual address space. This is a Phase 2 deliverable per the plan.

**Fix:** When `qos_thread_resume` is called on a user thread with a bound launch state, the context switch must load `launch.cr3` (the process PML4 physical address) not the kernel CR3. The `qos_x86_64_enter_user_launch` function already takes `launch.cr3` as a parameter — the piece missing is ensuring the process's PML4 has the kernel mapped at its canonical high half address (or equivalent supervisor region) so the kernel remains reachable for syscalls and interrupt return.

**This is not a redesign** — the mechanism exists. It's a wiring completion.

---

### 2. Thread Wait / Process Wait — Must Fix Before Init Process

**Current state:** `QOS_SYS_THREAD_WAIT` and `QOS_SYS_PROC_WAIT` are in `syscall_numbers.h` but have no handler in `syscall_dispatch.c`. The dispatch falls through to `QOS_ERR_UNSUPPORTED`.

**Why this matters:** An init process that spawns service processes needs to be able to wait for them to exit. Without `proc_wait`, the first real multi-process scenario (init → service → wait) cannot be written. The shell spawning a command and waiting for it requires this.

**Fix:** When the scheduler is interrupt-driven (which will be the case on real hardware), `thread_wait` blocks the calling thread and wakes it when the target exits. In the interim, a polling variant returning `QOS_ERR_TIMEOUT` if not yet exited is sufficient to unblock userspace work.

---

### 3. Object Scripting Protocol — Critical Path Gap, Needs to Start Now

**This is the biggest divergence from the plan.** The master plan (§8) explicitly calls out the Object Scripting Protocol (OSP) as a first-class feature, not an afterthought. The spec document (`OBJECT_SCRIPTING_SPEC.md`) is written and detailed. It was assigned to Phase 2-3 but was never implemented.

**Why this matters for the shell:** The plan says `qsh` is "a typed object scripting language — not a text-processing language. Variables are typed QOS values; operations go through the scripting protocol." You cannot build `qsh` without OSP. You cannot build a service inspector, a live system browser, or the agent API without OSP.

**What the spec calls for:**
- Each kernel object type exposes a **property suite** — named, versioned, typed properties
- Property access requires capabilities with `PROP_READ`, `PROP_WRITE`, `PROP_DO`, `PROP_WATCH`
- A `sys_scripting_send(cap, verb, specifier_chain, ...)` syscall to query/mutate properties
- A `sys_scripting_introspect(cap, suite_idx, ...)` syscall to discover an object's schema
- Transaction support (BEGIN/COMMIT/ROLLBACK) built on soup snapshot/rollback
- Watch/subscribe for property change notifications (built on port messages)

**What already exists that maps to OSP:**
- `qos_soup_snapshot` / `qos_soup_rollback` = the transaction's rollback backend ✓
- Port `call`/`reply` = the dispatch channel ✓
- Capability system with `PROP_READ` etc. rights bits (defined in the spec, just need adding to `qos_rights_t`)
- Audit streams = the audit trail ✓

**The OSP can be built almost entirely in user space** using the existing primitives. The kernel needs only:
- Two new syscalls: `sys_scripting_introspect` and `sys_scripting_send`
- Property rights constants in `types.h`
- Each kernel object type registering a suite descriptor (a static table of `qos_property_info_t`)

This is not a large kernel change. The heavy lifting is user-space dispatch.

---

### 4. Service Registry — Needed for Shell Service Discovery

**Current state:** Not implemented. No way for user processes to discover services.

**Plan says:** Service registry and brokers are user-space. The kernel doesn't need to know about them. A service registry is a user-space process that listens on a well-known port (cap passed via bootstrap manifest) and accepts registrations from service processes.

**What is needed:**
- One new bootstrap manifest slot for `QOS_BOOTSTRAP_CAP_SERVICE_REGISTRY_PORT`
- A user-space service registry process that starts early and accepts service announcements
- `sys_soup_insert` into a "services" soup (already works) or a dedicated port listener

This is almost entirely user-space work. The kernel infrastructure to support it exists. A minimal service registry can be a single-file C program.

---

### 5. Quota Enforcement — Phase 4 Incomplete

**Current state:** Cells have no resource limits. Any process can exhaust the kernel's flat pools (8192 object slots, 8192 cap slots, 256 thread slots).

**Plan says:** Cells scope quotas. This is a Phase 4 deliverable.

**What's needed:** Each `qos_cell_t` needs quota fields (max threads, max processes, max caps, max areas) that are checked at allocation time. Not complex — it's a counter increment against a cell-scoped limit.

**Priority:** Medium. For early user-space work, the limits are high enough that exhaustion won't happen in practice. This can trail the OSP work but should be done before multi-cell testing.

---

## What Should Change in the Plan Itself

The plan's phase structure is correct in intent but needs one clarification in sequencing.

**Current plan order (Phase 3 → 4 → 5 → 6):**
```
Phase 3: Storage substrate
Phase 4: Isolation & policy
Phase 5: Shell & usability
Phase 6: Agent & edge path
```

**What was actually built:**
- Phase 3 storage: done
- Phase 4 isolation: partial (cells yes, quotas/brokers no)
- Phase 5 shell: not started
- Phase 6 agent/edge: partial infrastructure (audit, port call/reply, snapshot/rollback)

**Revised sequencing for next milestones:**

```
Before shell (immediate):
  1. Fix per-process PML4 activation
  2. Implement thread_wait / proc_wait
  3. Begin Object Scripting Protocol (kernel property suites + 2 syscalls)

Phase 5 (shell) prerequisites:
  1. OSP dispatch in user space
  2. Minimal service registry
  3. qsh skeleton (typed REPL over OSP)

Phase 4 remaining (parallel with shell):
  1. Cell quota enforcement
  2. Device broker skeleton (kernel side: sys_cell_grant_device)
  3. Maintenance mode gating
```

The plan should also be updated to reflect what was completed across Phases 2-7, and to make OSP an explicit prerequisite for Phase 5 rather than an implicit dependency.

---

## What Does Not Need to Change

**Architecture:** The core architecture decisions are all correct and have proven out:
- Cells over containers: cell code is clean and works
- Store/soup over files: the collection model is solid, more useful than a filesystem at this stage
- Port IPC: the message format, descriptor types, and call/reply pattern all compose well
- Hybrid kernel: the split between what lives in kernel vs. user space is correctly drawn

**Object model:** The flat array approach with forward-declared pools is correct for this stage. When the kernel heap exists (after physical memory and vmem are fully working on hardware), the tables can grow. There is no need to refactor this now.

**Bootstrap manifest:** The capability bundle passed via the bootstrap manifest is the right pattern. The current four caps (proc_self, root_cell_observe, boot_audit, boot_store) are the right starting set. The service registry port should be added when that process exists.

**Syscall surface:** The argument-struct pattern is correct and extensible. The existing ~30 implemented syscalls are the right ones. The ones in `syscall_numbers.h` that aren't yet handled (projection, scripting, timer_create) have the right slots reserved.

**Testing infrastructure:** Keep the single-TU test pattern. It has worked well and the 633 passing tests are an asset. As user-space code develops, add integration tests using the same harness.

---

## Summary Table

| Area | Plan Status | Code Status | Verdict |
|------|-------------|-------------|---------|
| Boot path / UEFI | Phase 1 | Complete + CPL3 entry | Ahead of plan |
| Object/cap model | Phase 1 | Complete + auto-cascade | On plan |
| Port / IPC | Phase 2 | Complete + call/reply | Ahead of plan |
| Memory (pmem/vmem/area) | Phase 2 | Complete | On plan |
| Threads/processes | Phase 2 | Complete + user launch | On plan |
| Per-process PML4 | Phase 2 | **Wired to wrong CR3** | Must fix |
| Store/soup | Phase 3 | Complete + snapshot | On plan |
| Audit streams | Phase 6 | Complete | Early delivery |
| Cells | Phase 4 | Partial (no quotas) | Partial |
| Quotas | Phase 4 | Missing | Behind plan |
| Broker services | Phase 4 | Missing | Behind plan |
| Object Scripting Protocol | Phase 2-3 | **Missing entirely** | Critical gap |
| Thread/proc wait | Phase 2 | **Not wired** | Must fix |
| Filesystem projection | Phase 3 | Syscall numbers only | Deferred acceptable |
| Shell / qsh | Phase 5 | Not started | Not yet due |
| Service registry | Phase 5 | Not started | Not yet due |
| Remote control / agent | Phase 6 | Not started | Not yet due |

---

## Immediate Actions Before x86 Hardware Work

1. **Verify QEMU boot** — the existing `make kernel-elf` should boot in QEMU. Confirm serial output and UEFI handoff work.
2. **Fix per-process PML4 activation** — the biggest correctness gap for real hardware.
3. **Wire `sys_thread_wait` / `sys_proc_wait`** — non-blocking variant first; blocking once interrupt scheduling is live.
4. **Start OSP property suites** — even static read-only suite tables registered at boot is a meaningful start. This is the foundation the shell depends on.

The architecture is sound. The kernel infrastructure is excellent. The path to the shell is clear — the OSP is the load-bearing prerequisite that needs to be built next.
