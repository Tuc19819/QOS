# Codex Boot Artifact Path

Date: 2026-03-21
Phase: Phase 1 - Bring-up substrate

## Scope

This slice moved QOS closer to first-machine install by defining and wiring the
first real boot artifact path.

Completed:

- boot artifact build targets in `Makefile`
- explicit kernel ELF link target
- explicit UEFI PE/COFF application target
- GOP framebuffer capture in the UEFI loader
- bootstrap stack establishment in kernel entry
- boot-info validation and early boot logging
- human-readable artifact-path documentation

## Files

- `Makefile`
- `boot/uefi/efi_min.h`
- `boot/uefi/main.c`
- `kernel/arch/x86_64/kernel_entry.S`
- `kernel/arch/x86_64/linker.ld`
- `kernel/src/boot.c`
- `agents/Documentation/BOOT_ARTIFACTS.md`

## Build Changes

The build now has these meaningful targets:

- `make kernel-elf`
- `make uefi-app`
- `make boot-artifacts`

The intended outputs are:

- `build/kernel/qos-kernel.elf`
- `build/dist/EFI/BOOT/BOOTX64.EFI`

The Makefile now fails explicitly when the required cross-linkers are not
installed:

- `ld.lld` for the ELF kernel image
- `lld-link` for the UEFI application

This host does not currently provide those tools, so object compilation works
but final artifact linking stops with a clear message instead of silently
pretending the path exists.

## UEFI Loader Changes

`boot/uefi/main.c` now captures GOP framebuffer information through
`LocateProtocol` when available and writes it into `qos_boot_info_t`.

Boot info now carries:

- kernel base and size
- memory map base, size, descriptor size
- ACPI RSDP
- framebuffer base, dimensions, stride, and pixel format

This closes an important gap from the bring-up spec: the loader now gathers the
firmware display handoff data needed for non-serial boot diagnostics later.

## Kernel Entry / Early Boot Changes

`kernel_entry.S` now allocates and switches to a dedicated bootstrap stack
before calling `qos_kernel_main`. This removes dependence on the loader's
runtime stack after handoff.

`boot.c` now:

- validates essential boot-info fields
- halts immediately on invalid handoff
- logs kernel base/size
- logs memory map base/size
- logs framebuffer base when GOP is present

This is important for the first real boot because early failures will now have
a clearer diagnostic surface over serial.

## Verification

Verified locally:

- `make loader-objs`
- `make kernel-objs`
- `make test`

Expected explicit host-tooling failures:

- `make kernel-elf` -> missing `ld.lld`
- `make uefi-app` -> missing `lld-link`

## Current Installation Blocker

The repository is now structurally ready to produce installable boot artifacts,
but this specific host still lacks the linker tools required to emit them.

That is now the main blocker for the first machine-install attempt.

## Recommended Next Step

Once the linker tools are available, the next Codex step should be:

1. generate `qos-kernel.elf` and `BOOTX64.EFI`
2. assemble a FAT EFI boot tree or image
3. add a reproducible boot recipe for QEMU and physical EFI media

If tool installation is deferred, the next code-only step should be:

1. implement `context_switch.S`
2. add `thread.c`
3. add `gdt.c` / `tss` bring-up
