# QOS Boot Artifacts

Updated: 2026-03-21

This note describes the first real boot artifact path for QOS.

## Goal

Produce two build outputs:

- `build/kernel/qos-kernel.elf`
- `build/dist/EFI/BOOT/BOOTX64.EFI`

These are the minimum artifacts needed to put QOS on a FAT-formatted EFI
system partition and attempt a first boot.

## Current Flow

```mermaid
flowchart LR
    A[kernel .c/.S files] --> B[Cross-compile objects]
    B --> C[qos-kernel.elf via ld.lld]

    D[boot/uefi/main.c] --> E[Compile PE/COFF-compatible object]
    E --> F[BOOTX64.EFI via lld-link]

    C --> G[FAT EFI partition]
    F --> G
    G --> H[UEFI firmware]
    H --> I[BOOTX64.EFI]
    I --> J[load qos-kernel.elf]
    J --> K[qos_x86_64_kernel_entry]
```

## Artifact Layout

```text
EFI/
  BOOT/
    BOOTX64.EFI
qos-kernel.elf
```

The loader currently expects `\qos-kernel.elf` on the boot volume root.

## Build Targets

```bash
make kernel-objs
make loader-objs
make kernel-elf
make uefi-app
make boot-artifacts
```

## Tooling Requirements

The repository now assumes two explicit cross-link tools for full artifact
production:

- `ld.lld` for the ELF kernel image
- `lld-link` for the UEFI PE/COFF application

This macOS host currently has Apple `clang` and Apple `ld`, but not `ld.lld`
or `lld-link`. That means object compilation works here, but full artifact
linking requires installing LLVM linker tools.

## Boot Contract

The boot contract is now:

1. firmware launches `BOOTX64.EFI`
2. loader finds `\qos-kernel.elf`
3. loader validates ELF64 headers
4. loader loads all `PT_LOAD` segments at linked addresses
5. loader captures:
   - UEFI memory map
   - ACPI RSDP
   - GOP framebuffer info when present
6. loader exits boot services
7. loader calls `qos_x86_64_kernel_entry(const qos_boot_info_t *)`

## Kernel Entry Expectations

`kernel_entry.S` now establishes its own bootstrap stack before calling
`qos_kernel_main`. This avoids relying on firmware or loader stack state after
handoff.

`boot.c` now validates essential boot-info fields and logs:

- kernel base and size
- memory-map base and size
- framebuffer base when GOP is available

## Immediate Follow-on

The next steps after artifact production are:

1. add a script to assemble a bootable FAT image directory
2. add GOP text/pixel output for non-serial machines
3. add `qemu-system-x86_64` launch wiring once the tool is available
4. add a retry path around `ExitBootServices`
