# Codex Bootstrap User Mapping

Updated: 2026-03-22

## Scope

This slice makes the bootstrap ABI concrete inside the init process address
space without attempting a real CPL3 transition yet.

## Files

- `include/qos/bootstrap_abi.h`
- `kernel/src/boot.c`
- `agents/Documentation/USER_BOOTSTRAP_CONTRACT.md`
- `agents/Documentation/BOOTSTRAP_USER_MAPPING.md`

## Implementation

### ABI additions

`qos_bootstrap_manifest_v0_t` now includes:

- `user_stack_top`
- manifest flags:
  - `QOS_BOOTSTRAP_FLAG_MANIFEST_USER_MAPPED`
  - `QOS_BOOTSTRAP_FLAG_STACK_USER_MAPPED`
  - `QOS_BOOTSTRAP_FLAG_BOOT_INFO_RAW_PTRS`

### Boot path

`qos_kernel_main()` now:

1. creates the bootstrap process and kernel bootstrap thread as before
2. allocates a writable anonymous stack area for the bootstrap process
3. maps that stack into the process address space
4. records the resulting top-of-stack in `manifest.user_stack_top`
5. allocates a read-only anonymous manifest area
6. maps that area into the process address space
7. copies the bootstrap manifest bytes into the backing page
8. sets:
   - `manifest.entry_arg0 = user-visible manifest virtual address`
   - `manifest.entry_arg1 = sizeof(manifest)`

The early boot log now prints the user-visible manifest address, size, and
stack top, not the kernel address of the static manifest object.

## Why this matters

This removes a major ambiguity in the bring-up path. The next user-entry slice
no longer needs to invent where init reads its manifest from or where its first
stack comes from. Those are now concrete, mapped bootstrap resources.

## Verification

- `make kernel-objs`
- `make test`
