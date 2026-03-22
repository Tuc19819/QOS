# x86_64 CPU Tables

Updated: 2026-03-22

This note documents the first real CPU-table bring-up for QOS on x86_64.

## What Exists Now

QOS now initializes:

- a long-mode GDT
- a 64-bit TSS descriptor
- a bootstrap `rsp0` kernel stack for privilege transitions
- segment registers reloaded from the new GDT
- `TR` loaded with the TSS selector

## Current Layout

```mermaid
flowchart TD
    A[qos_kernel_early_init] --> B[qos_x86_64_gdt_init]
    B --> C[build GDT entries]
    B --> D[build TSS descriptor]
    B --> E[lgdt]
    B --> F[reload CS/DS/ES/FS/GS/SS]
    B --> G[ltr]
    G --> H[IDT init/load]
    H --> I[LAPIC timer init]
```

## GDT Entries

The initial table contains:

- null descriptor
- kernel code
- kernel data
- user data
- user code
- TSS low
- TSS high

That is enough for:

- stable ring-0 execution
- future ring-3 entry
- a valid TSS for privilege stack switching

## Why This Matters

Without a real TSS, ring-3 transitions and privilege-stack changes are still
fiction. This slice does not create user mode yet, but it removes one of the
core architectural blockers to doing that next.

## Boot Wiring

While touching early boot, `boot.c` was also updated to initialize the newer
subsystem tables Claude added:

- `qos_store_table_init()`
- `qos_soup_table_init()`
- `qos_audit_table_init()`

That keeps early kernel initialization aligned with the actual subsystem set.

## Remaining Gaps Before User Mode

- no process object yet
- no syscall/user entry validation path
- no user-mode stack or entry trampoline
- no per-CPU TSS yet
- no IST entries yet for exception stacks

## Next Step

The next best step is `process.c`, using:

- `qos_vspace_t`
- `qos_x86_64_pml4_create()`
- `qos_x86_64_pml4_copy_kernel()`
- `qos_cell_attach_process()`

Once that exists, the path to first user bootstrap becomes concrete enough that
moving active bring-up to an x86 machine may become worthwhile.
