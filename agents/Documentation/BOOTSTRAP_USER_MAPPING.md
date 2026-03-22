# Bootstrap User Mapping

Updated: 2026-03-22

This slice turns the bootstrap contract into real process-visible memory.

## What Changed

`kernel/src/boot.c` now does two additional things after creating the bootstrap
process:

- allocates a read-only anonymous area for the bootstrap manifest
- allocates a writable anonymous area for the first user stack

Both areas are mapped into the bootstrap process address space with
`qos_area_map()` through that process's `qos_vspace_t`.

## Resulting Invariants

- `manifest.entry_arg0` is now a user-space virtual address, not a kernel pointer
- `manifest.entry_arg1` is the manifest size in bytes
- `manifest.user_stack_top` is the top of the mapped bootstrap user stack
- `manifest.flags` records whether the manifest page and stack are mapped
- `manifest.boot_info` is copied by value, but embedded pointers inside it still
  describe raw boot-time addresses and are marked by `QOS_BOOTSTRAP_FLAG_BOOT_INFO_RAW_PTRS`

## Bring-Up Flow

```mermaid
flowchart TD
    A[qos_process_create init] --> B[qos_thread_create_kernel bootstrap]
    B --> C[qos_process_attach_thread]
    C --> D[qos_process_set_state ALIVE]
    D --> E[qos_area_create manifest page]
    D --> F[qos_area_create user stack]
    E --> G[qos_area_map into init vspace]
    F --> H[qos_area_map into init vspace]
    G --> I[copy bootstrap manifest bytes]
    H --> J[compute user_stack_top]
    I --> K[manifest.entry_arg0 = user manifest VA]
    J --> L[manifest.user_stack_top = stack top]
```

## Why This Matters

This is the first point where the bootstrap ABI is not hypothetical. The init
process now has:

- a concrete manifest page at a stable user virtual address
- a concrete initial stack range
- a kernel-generated record that already matches the future entry convention

That sharply reduces risk in the next slice. The remaining missing piece is no
longer "what should init receive?" but only "how do we switch into it safely on
x86_64?".

## Remaining Gaps

- there is still no CPL3 entry trampoline
- the scheduler still only runs kernel threads
- the bootstrap user thread object is not yet bound to these addresses
- boot-info embedded pointers are not yet projection-safe for user mode
