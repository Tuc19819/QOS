# Codex x86_64 Bring-up Slice

Date: 2026-03-21
Phase: Phase 1 - Bring-up substrate

## Scope

Completed the next Codex-owned bring-up slice:

- real x86_64 exception/interrupt stubs and IDT vector wiring
- LAPIC timer initialization and interrupt acknowledgement
- UEFI ELF64 kernel loading and transfer to the kernel entry point
- host-side ELF loader verification

## Files

- `kernel/arch/x86_64/interrupt_stubs.S`
- `kernel/arch/x86_64/idt.c`
- `kernel/include/qos/kernel/x86_64/idt.h`
- `kernel/arch/x86_64/timer.c`
- `kernel/include/qos/kernel/x86_64/timer.h`
- `boot/uefi/main.c`
- `boot/uefi/efi_min.h`
- `tests/elf_loader_test.c`
- `Makefile`

## Interrupt / IDT Changes

`kernel/arch/x86_64/interrupt_stubs.S` now provides real entry stubs for:

- default vector
- breakpoint (`#BP`, vector 3)
- invalid opcode (`#UD`, vector 6)
- general protection (`#GP`, vector 13)
- page fault (`#PF`, vector 14)
- LAPIC timer (vector 32)
- spurious interrupt (vector 255)

The common path now:

1. normalizes error-code and no-error-code vectors into one frame shape
2. saves general-purpose registers
3. passes a pointer to `qos_x86_64_interrupt_dispatch`
4. restores registers
5. returns with `iretq`

`kernel/include/qos/kernel/x86_64/idt.h` defines the interrupt frame layout consumed by C code and the concrete vector assignments used in this phase.

`kernel/arch/x86_64/idt.c` now:

- installs explicit gates for the vectors above
- leaves all remaining vectors on a default stub
- logs vector, RIP, and error code over early serial
- reads and logs `CR2` for page faults
- routes the LAPIC timer vector into the timer interrupt handler

## LAPIC Timer Changes

`kernel/arch/x86_64/timer.c` is no longer a pure stub. It now:

- reads `IA32_APIC_BASE`
- enables the local APIC if firmware left it disabled
- derives the LAPIC MMIO base
- enables the spurious interrupt vector in the SVR
- programs the LAPIC timer in periodic mode on vector 32
- increments the kernel tick counter on interrupt
- sends EOI after timer interrupts

Current limitations:

- timer frequency is still a fixed bootstrap constant, not calibrated
- no IOAPIC or legacy PIC masking path yet
- no scheduler integration yet

## UEFI Loader Changes

`boot/uefi/main.c` now contains a minimally real boot flow:

1. open `\\qos-kernel.elf` from the boot volume
2. read it into loader memory
3. validate ELF64 magic/class/endianness/machine/type
4. iterate `PT_LOAD` program headers
5. allocate pages at the linked physical/virtual load addresses
6. zero segment memory and copy file contents
7. capture ACPI RSDP
8. capture the UEFI memory map
9. call `ExitBootServices`
10. transfer to the ELF entry point as `void (*)(const qos_boot_info_t *)`

`boot/uefi/efi_min.h` was extended so the loader now has the minimal ABI surface required for:

- boot services allocation
- memory map capture
- protocol opening
- simple file system access
- exit boot services

## Verification

Verified locally:

- `make loader-objs`
- `make kernel-objs`
- `./build/tests/elf_loader_test`
- `./build/tests/object_cap_test`

Added `tests/elf_loader_test.c` to validate:

- a valid single-segment ELF64 image loads into the requested address
- boot info kernel base/size are set correctly
- the entry point returned matches the ELF entry
- segment data is copied and the remainder is zero-filled
- invalid machine types are rejected

## Known Issues / Follow-on Work

- `make test` is currently failing in Claude-owned `pmem` tests, unrelated to this slice
- loader still assumes the kernel ELF is already linked to final load addresses
- no relocation handling for PIE kernels yet
- no framebuffer/GOP handoff yet
- no retry loop around `ExitBootServices` if the memory map changes between capture and exit

## Recommended Next Codex Steps

1. add real per-vector exception diagnostics and halt/panic behavior
2. add PIC disable / IOAPIC planning so LAPIC timer bring-up is not standing alone
3. add UEFI GOP framebuffer discovery into `qos_boot_info_t`
4. add linker-script-backed kernel ELF output so the loader path can be exercised end-to-end
