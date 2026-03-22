# User Bootstrap Contract

Updated: 2026-03-22

This slice defines the first concrete bootstrap ABI for future user-mode entry.
It now goes beyond a kernel-only contract: the manifest is mapped into the
bootstrap process address space, and a bootstrap user stack is also mapped.

## Public ABI

`include/qos/bootstrap_abi.h` now defines `qos_bootstrap_manifest_v0_t`.

That manifest is the kernel-to-userspace contract for the first process.

## Current Manifest Contents

```c
typedef struct qos_bootstrap_manifest_v0 {
    uint32_t abi_version;
    uint32_t flags;
    uint32_t cap_count;
    qos_object_id_t bootstrap_process_id;
    qos_object_id_t bootstrap_thread_id;
    uint64_t entry_arg0;
    uint64_t entry_arg1;
    uint64_t user_stack_top;
    qos_boot_info_t boot_info;
    qos_bootstrap_cap_slot_v0_t caps[4];
} qos_bootstrap_manifest_v0_t;
```

Current manifest flags:

- `QOS_BOOTSTRAP_FLAG_MANIFEST_USER_MAPPED`
- `QOS_BOOTSTRAP_FLAG_STACK_USER_MAPPED`
- `QOS_BOOTSTRAP_FLAG_BOOT_INFO_RAW_PTRS`

Current cap slots:

- `PROC_SELF`
- `ROOT_CELL_OBSERVE`
- `BOOT_AUDIT`
- `BOOT_STORE`
- `BOOTSTRAP_PORT`

## Current Kernel Behavior

During `qos_kernel_main()` the kernel now:

1. creates the bootstrap process
2. creates and attaches the bootstrap thread
3. transitions the bootstrap process to `ALIVE`
4. creates a concrete bootstrap manifest in kernel memory
5. populates capability slots for:
   - the bootstrap process itself
   - an inspect-only root-cell capability
   - a boot audit stream
   - a boot store
   - a bootstrap coordination port
6. allocates and maps a read-only manifest page into the bootstrap process
7. allocates and maps a writable user stack into the bootstrap process
8. copies the manifest into the mapped user-visible page
9. logs the user-visible manifest address, size, and user stack top

## Planned User Entry ABI

The intended first user entry convention is:

- `rdi = manifest pointer`
- `rsi = manifest size`
- stack 16-byte aligned

Those are already mirrored in:

- `manifest.entry_arg0`
- `manifest.entry_arg1`
- `manifest.user_stack_top`

so the eventual user-thread trampoline can use the same convention directly.

## Why This Matters

This stops the bootstrap path from being vague. The system now has:

- a defined manifest structure
- a defined initial capability set
- a defined register-level entry convention
- a real user-visible page containing the manifest
- a real mapped user stack region
- a first broker-ready bootstrap port for service-manager evolution

That means the next step can focus on executing a user thread against a known
contract instead of inventing the contract at the same time.

## Next Step

The next logical implementation step is:

1. define the x86_64 user-thread launch record and entry trampoline
2. bind a user thread object to the mapped manifest + stack contract
3. switch from kernel bootstrap thread to first user bootstrap thread

That is the point where frequent x86/QEMU boot-debug loops start becoming much
more valuable than continued host-only work.
