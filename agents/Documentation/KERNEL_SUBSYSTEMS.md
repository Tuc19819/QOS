# QOS Kernel Subsystems — Phase 1 + 2 + 3 + 4 + 5 + 6

Human-readable documentation for kernel subsystems through Phase 6.
Updated: 2026-03-22.

---

## 1. Overall Kernel Architecture

```mermaid
graph TD
    UEFI["UEFI Firmware\n(boot info, memory map, GOP, ACPI)"]
    BOOT["boot/uefi/main.c\nUEFI Loader"]
    KENTRY["kernel/arch/x86_64/kernel_entry.S\nKernel Entry Point"]
    KINIT["kernel/src/boot.c\nqos_kernel_early_init()"]

    UEFI --> BOOT
    BOOT --> KENTRY
    KENTRY --> KINIT

    KINIT --> SERIAL["Serial Console\nserial.c"]
    KINIT --> PMEM["Physical Memory\npmem.c"]
    KINIT --> OBJ["Object Table\nobject_table.c"]
    KINIT --> CAP["Capability Table\nobject_table.c"]
    KINIT --> PORT["Port Table\nport.c"]
    KINIT --> IDT["IDT / Exceptions\nidt.c + interrupt_stubs.S"]
    KINIT --> TIMER["Timer / LAPIC\ntimer.c"]
    KINIT --> SCHED["Scheduler\nsched.c"]

    SCHED --> CTX["Context Switch\ncontext_switch.S\n(Codex TODO)"]
```

---

## 2. Physical Memory Allocator (`pmem.c`)

### Purpose

Tracks free physical page frames (4 KiB each).  Initialised from the UEFI
memory map passed in `qos_boot_info_t`.

### Data Structure

A sorted array of up to 64 free contiguous ranges.

```mermaid
classDiagram
    class qos_pmem_range_t {
        uintptr_t base
        size_t page_count
    }
    note for qos_pmem_range_t "Kept sorted by base.\nAdjacent ranges are merged on insert."
```

### Allocation Flow

```mermaid
flowchart LR
    A[qos_pmem_alloc\npage_count] --> B{Find first range\n≥ page_count pages}
    B -- found --> C[Consume pages\nfrom range start]
    C --> D{Range empty?}
    D -- yes --> E[Remove range\nfrom array]
    D -- no --> F[Shrink range base\nby pages consumed]
    B -- none found --> G[Return ERR_LIMIT\nout of memory]
```

### Free / Merge Flow

```mermaid
flowchart LR
    A[qos_pmem_free\nphys, count] --> B[Insert new range\nat end of array]
    B --> C[sort_and_merge:\ninsertion sort by base]
    C --> D[Merge pass:\ncollapse adjacent/overlapping]
    D --> E[Updated free list]
```

### Key Constants

| Constant | Value | Meaning |
|----------|-------|---------|
| `QOS_PMEM_PAGE_SIZE` | 4096 | Page size in bytes |
| `QOS_PMEM_MAX_RANGES` | 64 | Max free regions tracked |

---

## 3. Port / IPC (`port.c`)

### Purpose

Ports are the primary IPC primitive.  A port is a kernel-managed bounded
FIFO queue of typed messages.

### Object Model

```mermaid
classDiagram
    class port_state_t {
        qos_object_id_t object_id
        uint32_t queue_depth
        uint32_t count
        uint32_t head
        uint32_t tail
        uint16_t queue[64]
    }
    class qos_port_msg_t {
        qos_msg_header_v0_t header
        qos_msg_desc_v0_t descs[4]
        uint8_t payload[128]
    }
    class g_msg_pool {
        qos_port_msg_t slots[512]
        uint8_t in_use[512]
    }
    port_state_t --> g_msg_pool : queue indices into pool
    g_msg_pool --> qos_port_msg_t : slot array
```

### Send Flow

```mermaid
sequenceDiagram
    participant Sender
    participant port_state_from_cap
    participant g_msg_pool
    participant CircularQueue

    Sender->>port_state_from_cap: port_cap + WRITE right
    port_state_from_cap-->>Sender: port_state*
    Sender->>Sender: check count < queue_depth
    Sender->>g_msg_pool: msg_slot_alloc()
    g_msg_pool-->>Sender: slot_idx
    Sender->>g_msg_pool: copy header, descs, payload into slot
    Sender->>CircularQueue: queue[tail] = slot_idx; tail++; count++
    Sender-->>Sender: return QOS_OK
```

### Receive Flow

```mermaid
sequenceDiagram
    participant Receiver
    participant CircularQueue
    participant g_msg_pool

    Receiver->>CircularQueue: check count > 0
    alt queue empty
        CircularQueue-->>Receiver: return QOS_ERR_TIMEOUT
    end
    CircularQueue->>CircularQueue: slot_idx = queue[head]; head++; count--
    CircularQueue->>g_msg_pool: copy header, descs, payload to caller
    CircularQueue->>g_msg_pool: msg_slot_free(slot_idx)
    CircularQueue-->>Receiver: return QOS_OK
```

### Capability Rights Enforcement

```mermaid
flowchart TD
    A[port_state_from_cap\nport_cap, required_rights] --> B[qos_cap_lookup]
    B --> C{type == PORT?}
    C -- no --> D[ERR_WRONG_TYPE]
    C -- yes --> E{rights satisfied?}
    E -- no --> F[ERR_NO_RIGHTS]
    E -- yes --> G{revocation_state == 0?}
    G -- no --> H[ERR_INVALID_CAP]
    G -- yes --> I[qos_object_lookup]
    I --> J[return port_state*]
```

### Key Constants

| Constant | Value | Meaning |
|----------|-------|---------|
| `QOS_PORT_MAX_PORTS` | 64 | Max live ports |
| `QOS_PORT_MAX_QUEUE_DEPTH` | 64 | Max messages per port queue |
| `QOS_PORT_MSG_POOL_SZ` | 512 | Global message slot pool |
| `QOS_PORT_MSG_MAX_DESCS` | 4 | Max descriptors per message |
| `QOS_PORT_MSG_INLINE_MAX` | 128 | Max inline payload bytes |

---

## 4. Scheduler (`sched.c`)

### Purpose

Three-priority-band preemptive round-robin scheduler.  Single-CPU for Phase 1.

### Priority Bands

| Band | Constant | Timeslice | Use |
|------|----------|-----------|-----|
| 0 | `QOS_SCHED_BAND_RT` | 1 tick | Hard real-time |
| 1 | `QOS_SCHED_BAND_INTERACTIVE` | 4 ticks | UI, audio, input |
| 2 | `QOS_SCHED_BAND_TIMESHARE` | 10 ticks | Background work |

### Thread State Machine

```mermaid
stateDiagram-v2
    [*] --> RUNNABLE : thread_ready()
    RUNNABLE --> RUNNING : sched_yield() picks this thread
    RUNNING --> RUNNABLE : time slice expired (sched_tick)
    RUNNING --> RUNNABLE : voluntary yield (sched_yield)
    RUNNING --> BLOCKED : thread_block()
    BLOCKED --> RUNNABLE : thread_unblock()
    RUNNING --> DEAD : thread_free()
```

### Scheduler Data Structures

```mermaid
classDiagram
    class runq_t {
        qos_sched_thread_t* head
        qos_sched_thread_t* tail
        uint32_t count
    }
    class qos_sched_thread_t {
        qos_sched_context_t ctx
        int priority_band
        uint32_t state
        uint32_t time_slice_ticks
        uint64_t thread_id
        qos_sched_thread_t* next
        qos_sched_thread_t* prev
    }
    class qos_sched_context_t {
        uint64_t rsp
        uint64_t rbp
        uint64_t rbx
        uint64_t r12
        uint64_t r13
        uint64_t r14
        uint64_t r15
    }
    runq_t --> qos_sched_thread_t : head/tail linked list
    qos_sched_thread_t --> qos_sched_context_t : embedded ctx (must be first)
```

### Yield Flow

```mermaid
flowchart TD
    A[qos_sched_yield] --> B[prev = g_current]
    B --> C[sched_pick_next:\nhighest band with runnable thread]
    C --> D{prev still RUNNING?}
    D -- yes --> E[mark RUNNABLE\nenqueue at tail of band]
    D -- no --> F[skip re-enqueue\nalready BLOCKED or dead]
    E --> G{prev == next?}
    F --> G
    G -- yes --> H[restore state, return\nno switch needed]
    G -- no --> I[dequeue next from runq\nmark RUNNING\nset time_slice]
    I --> J[g_current = next]
    J --> K[qos_arch_context_switch\nfrom_ctx → to_ctx]
    K --> L[... time passes ...\nthread resumes here\nwhen switched back]
```

### Context Switch Convention

The architecture-specific `qos_arch_context_switch(from, to)` must be
implemented by Codex in `kernel/arch/x86_64/context_switch.S`:

```mermaid
sequenceDiagram
    participant OldThread
    participant context_switch.S
    participant NewThread

    OldThread->>context_switch.S: push rbp, rbx, r12-r15
    context_switch.S->>context_switch.S: mov [from_ctx+0], rsp  (save RSP)
    context_switch.S->>context_switch.S: mov rsp, [to_ctx+0]    (load RSP)
    context_switch.S->>NewThread: pop r15, r14, r13, r12, rbx, rbp
    context_switch.S->>NewThread: ret  (pops entry fn / return addr)
    NewThread->>NewThread: continues execution
```

### Initial Thread Stack Layout

When `qos_sched_thread_setup` initialises a new thread, the stack looks like:

```
high address   [entry_fn]    ← ret pops this → jumps to entry
               [rbp = 0]
               [rbx = 0]
               [r12 = 0]
               [r13 = 0]
               [r14 = 0]
low address    [r15 = 0]    ← initial ctx.rsp points here
```

---

## 5. Object and Capability Tables (`object_table.c`)

```mermaid
classDiagram
    class qos_kernel_object_t {
        qos_object_info_t info
        void* payload
    }
    class qos_object_info_t {
        qos_object_type_t type
        qos_object_id_t object_id
        qos_state_t state
        qos_object_id_t parent_id
    }
    class qos_kernel_cap_entry_t {
        qos_cap_info_t info
        qos_flags_t revocation_state
    }
    class qos_cap_info_t {
        qos_cap_t cap
        qos_object_type_t target_type
        qos_object_id_t target_id
        qos_rights_t rights
        qos_flags_t flags
    }
    qos_kernel_object_t --> qos_object_info_t
    qos_kernel_cap_entry_t --> qos_cap_info_t
    qos_kernel_cap_entry_t ..> qos_kernel_object_t : target_id lookup
```

### Object Types

| Constant | Value | Description |
|----------|-------|-------------|
| `QOS_OBJECT_CELL` | 1 | Administrative isolation boundary |
| `QOS_OBJECT_PROCESS` | 2 | Address space + capability table |
| `QOS_OBJECT_THREAD` | 3 | Kernel-scheduled execution context |
| `QOS_OBJECT_TASK` | 4 | User-space async task |
| `QOS_OBJECT_PORT` | 5 | IPC message queue |
| `QOS_OBJECT_AREA` | 6 | Shared memory region |
| `QOS_OBJECT_STORE` | 7 | Object store |
| `QOS_OBJECT_SOUP` | 8 | Typed persistent collection |
| `QOS_OBJECT_PROJECTION` | 10 | Filesystem view over store |
| `QOS_OBJECT_DEVICE` | 11 | Hardware device handle |
| `QOS_OBJECT_PRINCIPAL` | 12 | Identity/authority principal |
| `QOS_OBJECT_AUDIT_STREAM` | 15 | Audit event stream |

---

## 6. Virtual Address Space Allocator (`vmem.c`)

### Purpose

Manages free virtual address ranges within one process's address space.
Arch-neutral: tracks ranges only; does not write page tables.

### Data Structure

```mermaid
classDiagram
    class qos_vspace_t {
        uintptr_t free_base[256]
        size_t free_pages[256]
        size_t free_count
        qos_vmapping_t mappings[256]
        size_t mapping_count
        uintptr_t pml4_phys
    }
    class qos_vmapping_t {
        uintptr_t virt_base
        size_t page_count
        uint32_t prot_flags
        uint32_t map_flags
    }
    qos_vspace_t --> qos_vmapping_t : live mappings array
```

### Allocation with Alignment

```mermaid
flowchart TD
    A[qos_vspace_alloc\npage_count, page_align, hint] --> B{FIXED flag?}
    B -- yes --> C[Find range containing\nhint..hint+size]
    C -- found --> D[Carve out exact region\nsplit into left+right fragments]
    C -- not found --> E[ERR_NOT_FOUND]
    B -- no --> F[Scan free ranges\nfirst-fit with alignment]
    F -- fit found --> G[Calculate aligned start\nwithin range]
    G --> D
    F -- no fit --> H[ERR_LIMIT]
    D --> I[Re-insert fragments\nsort_and_merge]
    I --> J[Add live mapping record]
    J --> K[Return virt address]
```

---

## 7. x86_64 Page Table Management (`arch/x86_64/vmem.c`)

### Purpose

Creates and modifies x86_64 4-level page tables.  Allocates intermediate
page table pages from pmem on demand.

### 4-Level Walk

```mermaid
flowchart LR
    CR3["CR3\n(PML4 phys)"] --> PML4["PML4\n[47:39]"]
    PML4 --> PDPT["PDPT\n[38:30]"]
    PDPT --> PD["PD\n[29:21]"]
    PD --> PT["PT\n[20:12]"]
    PT --> PAGE["Physical Page\n[11:0] offset"]
```

### Map Flow

```mermaid
sequenceDiagram
    participant Caller
    participant vmem as x86_64/vmem.c
    participant pmem

    Caller->>vmem: map_pages(pml4_phys, virt, phys, count, flags)
    loop for each page
        vmem->>vmem: PML4[idx] present?
        alt no
            vmem->>pmem: alloc 1 page for PDPT
            vmem->>vmem: set PML4 entry → PDPT phys
        end
        vmem->>vmem: PDPT[idx], PD[idx] same walk
        vmem->>vmem: PT[idx] = phys | PRESENT | flags
    end
    vmem-->>Caller: QOS_OK
```

### Key Invariant

`qos_x86_64_phys_to_virt()` is the single translation point between
physical and virtual addresses for kernel data structures.  During Phase 2
it is the identity function (kernel runs identity-mapped).  Moving to a
higher-half map requires only this one function to change.

---

## 8. Area Object (`area.c`)

### Purpose

A virtual memory area: contiguous physical+virtual memory region.
Phase 2: anonymous zero-fill only.

### Lifecycle

```mermaid
stateDiagram-v2
    [*] --> CREATED : area_create()\nphysical pages allocated
    CREATED --> MAPPED : area_map()\nvspace + PTE wired
    MAPPED --> CREATED : area_unmap()\nPTEs cleared\nvspace range freed
    CREATED --> DESTROYED : area_destroy()\nphysical pages freed
    MAPPED --> MAPPED : area_get_info() [read-only]
    DESTROYED --> [*]
```

### Area Create Flow

```mermaid
sequenceDiagram
    participant Caller
    participant area.c
    participant pmem
    participant object_table

    Caller->>area.c: area_create(page_count, prot, ANON)
    area.c->>pmem: alloc page_count pages
    area.c->>area.c: zero pages (anonymous = zero-fill)
    area.c->>object_table: object_alloc(AREA)
    area.c->>object_table: cap_alloc(full rights)
    area.c-->>Caller: out_cap
```

---

## 9. Cell Object (`cell.c`)

### Purpose

The top-level administrative isolation boundary.  Cells scope processes,
ports, stores, network namespaces, quotas, and audit scopes.

### Cell State Machine

```mermaid
stateDiagram-v2
    [*] --> CREATING : cell_create()
    CREATING --> ALIVE : cell_set_state(ALIVE)
    ALIVE --> STOPPING : cell_set_state(STOPPING)
    ALIVE --> FROZEN : cell_set_state(FROZEN)
    FROZEN --> ALIVE : cell_set_state(ALIVE)
    FROZEN --> STOPPING : cell_set_state(STOPPING)
    STOPPING --> DESTROYED : cell_set_state(DESTROYED)
    DESTROYED --> [*]
```

### Cell Data Structure

```mermaid
classDiagram
    class qos_cell_state_t {
        qos_object_id_t object_id
        qos_object_id_t parent_cell_id
        uint32_t state
        char name[64]
        qos_object_id_t process_ids[64]
        uint32_t process_count
    }
    note for qos_cell_state_t "Root cell: parent_cell_id == 0\nAll other cells have a parent"
```

### Process Creation Integration (for Codex's process.c)

```c
/* 1. Initialise the process virtual address space */
qos_vspace_init(&proc->vspace, 1, 0x7FFFFFFF);

/* 2. Create a PML4 for the new address space */
qos_x86_64_pml4_create(&proc->vspace.pml4_phys);

/* 3. Copy kernel upper-half mappings into the new PML4 */
qos_x86_64_pml4_copy_kernel(proc->vspace.pml4_phys);

/* 4. Register the process with its cell */
qos_cell_attach_process(cell_cap, proc->object_id);
```

---

## 10. Store Object (`store.c`)

### Purpose

The root durable storage object.  Phase 3 is memory-backed; the interface is
designed to admit a journalled block-backed backend (Phase 4+) without
changing callers.

A store is the root of the QOS storage hierarchy:

```
store → soups → entries (typed records)
```

### Data Structure

```mermaid
classDiagram
    class qos_store_state_t {
        qos_object_id_t object_id
        uint32_t state
        uint32_t soup_count
        char name[64]
        qos_object_id_t soup_ids[16]
    }
    note for qos_store_state_t "Limits: 8 stores, 16 soups per store"
```

### Public API

```c
void         qos_store_table_init(void);
qos_status_t qos_store_create(const char *name, qos_cap_t *out_cap);
qos_status_t qos_store_destroy(qos_cap_t store_cap);   /* requires no soups */
qos_status_t qos_store_get_info(qos_cap_t store_cap, qos_store_state_t *out);
/* Internal (used by soup.c): */
qos_status_t qos_store_lookup_cap(qos_cap_t, qos_store_state_t **);
qos_status_t qos_store_register_soup(qos_cap_t store_cap, qos_object_id_t);
qos_status_t qos_store_unregister_soup_by_id(qos_object_id_t, qos_object_id_t);
```

Rights: `QOS_RIGHT_INSPECT` → get_info; `QOS_RIGHT_CONFIGURE` → soup creation;
`QOS_RIGHT_DESTROY` → destroy (only when soup_count == 0).

---

## 11. Soup Object (`soup.c`)

### Purpose

A typed, durable collection of records within a store.  Derived from the
Newton OS "soup" concept with stronger typing, capability gating, and an
explicit schema contract.

### Data Structure

```mermaid
classDiagram
    class qos_soup_state_t {
        qos_object_id_t object_id
        qos_object_id_t store_id
        qos_schema_id_t schema_id
        uint32_t state
        uint32_t entry_count
        char name[64]
    }
    class qos_soup_entry_t {
        qos_object_id_t entry_id
        qos_schema_id_t schema_id
        uint32_t version
        uint64_t created_ns
        uint64_t updated_ns
        uint8_t payload[128]
        uint32_t payload_size
        char tags[4][17]
        uint32_t tag_count
    }
    qos_soup_state_t --> qos_soup_entry_t : "contains (via flat pool)"
```

### Entry Flow

```mermaid
sequenceDiagram
    participant Caller
    participant soup.c
    participant store.c

    Caller->>store.c: qos_store_create("mystore")
    store.c-->>Caller: store_cap

    Caller->>soup.c: qos_soup_create(store_cap, "notes", schema_id)
    soup.c->>store.c: qos_store_register_soup(store_cap, soup_object_id)
    soup.c-->>Caller: soup_cap

    Caller->>soup.c: qos_soup_insert(soup_cap, schema_id, payload, size)
    soup.c-->>Caller: entry_id (monotonic)

    Caller->>soup.c: qos_soup_get(soup_cap, entry_id)
    soup.c-->>Caller: qos_soup_entry_t copy

    Caller->>soup.c: qos_soup_add_tag(soup_cap, entry_id, "important")
    Caller->>soup.c: qos_soup_find_by_tag(soup_cap, "important", out_ids, ...)
    soup.c-->>Caller: matching entry_ids
```

### Phase 3 Limits

| Constant                  | Value | Note                         |
|---------------------------|-------|------------------------------|
| `QOS_SOUP_MAX_SOUPS`      | 16    | System-wide soups            |
| `QOS_SOUP_MAX_ENTRIES`    | 32    | Live entries per soup        |
| Entry pool size           | 512   | 16 × 32 shared pool          |
| `QOS_SOUP_PAYLOAD_MAX`    | 128   | Inline payload bytes         |
| `QOS_SOUP_TAG_MAX_COUNT`  | 4     | Tags per entry               |
| `QOS_SOUP_TAG_MAX_LEN`    | 16    | Chars per tag                |

### Public API

```c
void         qos_soup_table_init(void);
qos_status_t qos_soup_create(qos_cap_t store_cap, const char *name,
                              qos_schema_id_t schema_id, qos_cap_t *out_cap);
qos_status_t qos_soup_destroy(qos_cap_t soup_cap);
qos_status_t qos_soup_insert(qos_cap_t, qos_schema_id_t,
                              const void *payload, uint32_t size,
                              qos_object_id_t *out_entry_id);
qos_status_t qos_soup_get(qos_cap_t, qos_object_id_t, qos_soup_entry_t *out);
qos_status_t qos_soup_update(qos_cap_t, qos_object_id_t,
                              const void *payload, uint32_t size);
qos_status_t qos_soup_delete(qos_cap_t, qos_object_id_t);
qos_status_t qos_soup_count(qos_cap_t, uint32_t *out_count);
qos_status_t qos_soup_get_info(qos_cap_t, qos_soup_state_t *out);
qos_status_t qos_soup_add_tag(qos_cap_t, qos_object_id_t, const char *tag);
qos_status_t qos_soup_find_by_tag(qos_cap_t, const char *tag,
                                   qos_object_id_t *out_ids, uint32_t max_ids,
                                   uint32_t *out_count);
```

Rights: `QOS_RIGHT_READ` → get/count/find/query; `QOS_RIGHT_WRITE` → insert/update/delete/add_tag;
`QOS_RIGHT_INSPECT` → get_info; `QOS_RIGHT_DESTROY` → destroy.

**Phase 6 addition — `qos_soup_query`:**

```c
qos_status_t qos_soup_query(qos_cap_t soup_cap, qos_schema_id_t schema_id,
                             qos_object_id_t *out_ids, uint32_t max_ids,
                             uint32_t *out_count);
```

Returns entry IDs for all live entries in the soup.  If `schema_id != 0`,
filters to entries with matching `schema_id`.  Requires `QOS_RIGHT_READ`.
The primary bulk-discovery API for agents querying system state.

---

---

## 12. Capability Attenuation and Revocation (`object_table.c`)

### Purpose

Enables the least-privilege / broker model: a subsystem hands out capability
tokens with only the rights the recipient needs.  The owner can revoke them
at any time.

### Attenuation

```c
qos_status_t qos_cap_attenuate(qos_cap_t src_cap,
                                qos_rights_t new_rights,
                                qos_cap_t *out_cap);
```

- `new_rights` must be a **non-empty strict or equal subset** of `src_cap`'s rights.
- `src_cap` must not be revoked.
- On success, `*out_cap` is a fresh cap token for the same target object with
  only `new_rights`.
- Returns `QOS_ERR_NO_RIGHTS` if `new_rights` requests rights not in `src_cap`.

### Revocation

```c
qos_status_t qos_cap_revoke(qos_cap_t own_cap, qos_cap_t target_cap);
```

- `own_cap` must have `QOS_RIGHT_OWN` on the same target object as `target_cap`.
- After success, any subsequent lookup of `target_cap` returns
  `QOS_ERR_INVALID_CAP`.
- `own_cap` may equal `target_cap` (self-revocation).
- Returns `QOS_ERR_BAD_STATE` if `target_cap` is already revoked.

### Object Deallocation and Capability Auto-Cascade

```c
qos_status_t qos_object_dealloc(qos_object_id_t id);
```

- Returns the object slot to a LIFO free stack.
- `qos_object_alloc` checks the free stack before advancing the monotonic
  counter — avoids exhausting the 4096-slot table under sustained
  create/destroy cycles.
- **Phase 6:** Automatically revokes all capabilities in the cap table that
  reference this `object_id` (capability auto-cascade).  Callers no longer
  need to manually revoke caps before deallocation.

### Broker Pattern (example)

```mermaid
sequenceDiagram
    participant Root
    participant Broker
    participant Agent
    Root->>Broker: qos_cap_attenuate(store_cap, READ|WRITE, &broker_cap)
    Broker->>Agent: qos_cap_attenuate(broker_cap, READ, &agent_cap)
    Agent->>Kernel: qos_soup_insert(agent_cap, ...)   -- fails: no WRITE
    Root->>Kernel: qos_cap_revoke(store_cap_own, broker_cap)
    Broker->>Kernel: qos_soup_get_info(broker_cap, ...)  -- fails: revoked
```

---

## 13. Audit Stream (`audit.c`)

### Purpose

Every kernel subsystem mutation that matters for accountability, rollback,
or compliance appends a typed event to an audit stream.  The stream is a
named, bounded ring buffer.

### Limits (Phase 4)

| Constant | Value |
|----------|-------|
| `QOS_AUDIT_MAX_STREAMS` | 8 |
| `QOS_AUDIT_MAX_EVENTS` | 128 per stream |
| `QOS_AUDIT_NAME_MAX` | 63 chars |

### Event Record

```c
typedef struct qos_audit_event {
    uint32_t        event_type;    /* see constants below */
    qos_object_id_t subject_id;    /* object being acted on */
    qos_object_id_t actor_id;      /* process/agent performing action */
    uint64_t        timestamp_ns;  /* 0 until kernel clock wired (Phase 5) */
    uint32_t        detail_a;      /* event-specific (rights mask, state…) */
    uint32_t        detail_b;
} qos_audit_event_t;
```

### Event Type Groups

| Range | Subsystem |
|-------|-----------|
| `0x0001–0x000F` | Kernel object lifecycle (create, destroy) |
| `0x0010–0x001F` | Capability lifecycle (issue, attenuate, revoke) |
| `0x0020–0x002F` | Storage (soup insert, update, delete) |
| `0x0030–0x003F` | Cell / process lifecycle |
| `0x0040–0x004F` | Agent actions (start, pause, complete, rollback) |
| `0xFF00` | Generic / caller-defined |

### Ring Buffer Layout

```
g_ring_head[i]  — next write slot (mod DEPTH)
g_ring_fill[i]  — count of valid events currently buffered

Oldest slot:
  fill < MAX_EVENTS → slot 0   (ring not yet wrapped)
  fill == MAX_EVENTS → head    (head is oldest; about to be overwritten)
```

### Public API

```c
void         qos_audit_table_init(void);
qos_status_t qos_audit_stream_create(const char *name, qos_cap_t *out_cap);
qos_status_t qos_audit_stream_destroy(qos_cap_t audit_cap);
qos_status_t qos_audit_append(qos_cap_t, uint32_t event_type,
                               qos_object_id_t subject_id,
                               qos_object_id_t actor_id,
                               uint32_t detail_a, uint32_t detail_b);
qos_status_t qos_audit_read(qos_cap_t, uint32_t start_index,
                             qos_audit_event_t *out_events,
                             uint32_t max_events, uint32_t *out_count);
qos_status_t qos_audit_get_info(qos_cap_t, qos_audit_stream_state_t *out);

/* Kernel-internal: no cap required; silent no-op if stream_id == 0 */
void qos_audit_append_internal(qos_object_id_t stream_id,
                                uint32_t event_type,
                                qos_object_id_t subject_id,
                                qos_object_id_t actor_id,
                                uint32_t detail_a, uint32_t detail_b);
```

Rights: `QOS_RIGHT_INSPECT` → get_info; `QOS_RIGHT_READ` → read;
`QOS_RIGHT_WRITE` → append; `QOS_RIGHT_DESTROY` → destroy.

---

## 14. Process Object (`process.c`) — Phase 5

### Purpose

The execution context for user-mode code within a cell.  Each process has an
embedded virtual address space (`qos_vspace_t`), a lifecycle state machine,
and a list of owned thread IDs.

### Constants

| Constant | Value |
|----------|-------|
| `QOS_PROCESS_MAX_PROCESSES` | 32 |
| `QOS_PROCESS_MAX_THREADS` | 16 per process |
| `QOS_PROCESS_NAME_MAX` | 63 chars |

### State Machine

```mermaid
stateDiagram-v2
    [*] --> CREATING : process_create()
    CREATING --> ALIVE : set_state(ALIVE)
    CREATING --> DESTROYED : set_state(DESTROYED)
    ALIVE --> STOPPING : set_state(STOPPING)
    STOPPING --> DESTROYED : set_state(DESTROYED)
    DESTROYED --> [*]
```

### Public API

```c
void         qos_process_table_init(void);
qos_status_t qos_process_create(qos_cap_t cell_cap, const char *name,
                                 qos_cap_t *out_cap);
qos_status_t qos_process_destroy(qos_cap_t proc_cap);
qos_status_t qos_process_get_info(qos_cap_t proc_cap, qos_process_state_t *out);
qos_status_t qos_process_set_state(qos_cap_t proc_cap, uint32_t new_state);
qos_status_t qos_process_attach_thread(qos_cap_t proc_cap, qos_object_id_t tid);
void         qos_process_detach_thread_by_id(qos_object_id_t proc_id,
                                              qos_object_id_t thread_id);
qos_status_t qos_process_get_vspace(qos_cap_t proc_cap, qos_vspace_t **out);
```

Rights: `create` requires `QOS_RIGHT_OWN` on cell; `destroy` requires
`QOS_RIGHT_DESTROY`; `get_info` requires `QOS_RIGHT_INSPECT`;
`set_state` requires `QOS_RIGHT_CONFIGURE`; `attach_thread` / `get_vspace`
require `QOS_RIGHT_WRITE`.

---

## 15. Userspace Thread Object (`thread.c`) — Phase 6

### Purpose

The schedulable execution unit owned by a process.  Kernel threads (for
early bootstrap) and userspace threads share the same 64-slot pool.  The
kernel thread API (`qos_thread_create_kernel`) is Codex-owned; the userspace
thread API (`qos_thread_create_user`) is Phase 6.

### State Machine

```mermaid
stateDiagram-v2
    [*] --> CREATING : thread_create_user()
    CREATING --> RUNNABLE : thread_resume()
    CREATING --> DESTROYED : thread_destroy()
    RUNNABLE --> SUSPENDED : thread_suspend()
    RUNNABLE --> DESTROYED : thread_destroy()
    SUSPENDED --> RUNNABLE : thread_resume()
    SUSPENDED --> DESTROYED : thread_destroy()
    DESTROYED --> [*]
```

### Public API (userspace threads)

```c
qos_status_t qos_thread_create_user(qos_cap_t proc_cap, const char *name,
                                     qos_cap_t *out_cap);
qos_status_t qos_thread_destroy(qos_cap_t thread_cap);
qos_status_t qos_thread_get_info(qos_cap_t thread_cap, qos_thread_info_t *out);
qos_status_t qos_thread_suspend(qos_cap_t thread_cap);
qos_status_t qos_thread_resume(qos_cap_t thread_cap);
void         qos_thread_detach_by_id(qos_object_id_t proc_id,
                                     qos_object_id_t thread_id);
```

Rights: `create` requires `QOS_RIGHT_WRITE` on proc_cap; `destroy` requires
`QOS_RIGHT_DESTROY`; `get_info` requires `QOS_RIGHT_INSPECT`;
`suspend` / `resume` require `QOS_RIGHT_CONFIGURE`.

### Notes

- `qos_thread_create_user` registers the thread with its process via
  `qos_process_attach_thread`.
- `qos_thread_destroy` calls `qos_process_detach_thread_by_id`, then
  `qos_object_dealloc` which auto-cascades cap revocation.
- `qos_thread_ready` (kernel-thread-only path into the scheduler) is guarded
  with `#ifndef QOS_HOST_TEST` to avoid a sched.c dependency in host tests.

---

## 16. Codex Boot Wiring Status

All kernel subsystem init calls are now wired in `qos_kernel_early_init()`.
The full init sequence (as of Phase 6):

```c
qos_pmem_init(boot_info);
qos_object_table_init();
qos_cap_table_init();
qos_port_table_init();
qos_area_table_init();
qos_cell_table_init();
qos_store_table_init();
qos_soup_table_init();
qos_audit_table_init();
qos_process_table_init();
qos_thread_table_init();
qos_sched_init();
```

---

## 17. Build Targets

```
make test         — compile and run all host tests (12 binaries)
make kernel-objs  — cross-compile all kernel .c and .S for x86_64-unknown-none-elf
make loader-objs  — compile UEFI loader
make clean        — remove build/
```

Current test status: **601 tests, all passing**
(object_cap, pmem, port, elf_loader, vmem, area, cell, store, soup,
thread, audit, process, thread_userspace).
