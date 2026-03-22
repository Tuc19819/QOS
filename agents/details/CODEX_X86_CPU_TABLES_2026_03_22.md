# Codex x86 CPU Tables

Date: 2026-03-22
Phase: Phase 1.75 - CPU tables

## Scope

This slice added the first real x86_64 CPU-table substrate:

- long-mode GDT
- 64-bit TSS descriptor
- `lgdt` / segment reload / `ltr`
- boot wiring for store, soup, and audit table init

## Files

- `kernel/arch/x86_64/gdt.c`
- `kernel/include/qos/kernel/x86_64/gdt.h`
- `kernel/src/boot.c`
- `Makefile`
- `agents/Documentation/X86_CPU_TABLES.md`

## What Changed

### GDT/TSS

`kernel/arch/x86_64/gdt.c` now builds and loads:

- null descriptor
- kernel code descriptor
- kernel data descriptor
- user data descriptor
- user code descriptor
- 16-byte TSS descriptor

The TSS currently provides:

- a bootstrap `rsp0` stack for future privilege transitions
- no IST stacks yet
- no per-CPU replication yet

`qos_x86_64_gdt_init()` performs:

1. GDT construction
2. TSS descriptor installation
3. `lgdt`
4. segment reload into the new kernel selectors
5. `ltr`

This removes one of the core prerequisites for eventual ring-3 process entry.

### Boot Wiring

While touching early boot, `kernel/src/boot.c` was brought up to date with the
newer subsystem set by adding:

- `qos_store_table_init()`
- `qos_soup_table_init()`
- `qos_audit_table_init()`
- `qos_x86_64_gdt_init()`

That keeps early init aligned with the actual subsystem inventory present in
the tree.

## Verification

Verified locally:

- `make kernel-objs`
- `make test`

All current host tests pass after this slice.

## Install Readiness Assessment

This is another real step toward first-machine boot, but it is still not the
point where switching fully to an x86 machine is mandatory.

The next step, `process.c`, is the decision boundary to watch. Once we have:

- process objects
- address-space attachment
- clearer user-bootstrap entry requirements

then repeated x86 boot/debug loops become much more valuable than further
host-only structural work.

## Best Next Step

Implement `kernel/src/process.c` using:

- `qos_vspace_t`
- `qos_x86_64_pml4_create()`
- `qos_x86_64_pml4_copy_kernel()`
- `qos_cell_attach_process()`
