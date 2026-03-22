# x86 Fault Handling

Updated: 2026-03-22

This slice hardens early x86 bring-up in two ways:

- fatal exceptions now halt cleanly after dumping register state
- the legacy 8259 PIC is masked before relying on LAPIC timer delivery

## Fatal Exceptions

`kernel/arch/x86_64/idt.c` now treats these as fatal:

- invalid opcode (`#UD`)
- general protection (`#GP`)
- page fault (`#PF`)

For those vectors the kernel now:

1. logs the vector number
2. logs `CR2` for page faults
3. dumps saved general-purpose registers plus `RIP`, `CS`, `RFLAGS`, and error code
4. halts forever with `cli; hlt`

This is intentionally conservative. During early bring-up, continuing after one
of these faults is usually less useful than freezing with a complete register
dump.

## Nonfatal Cases

- LAPIC timer interrupts are handled and acknowledged as before
- breakpoint traps are logged and returned from
- spurious interrupts are logged and ignored

## Legacy PIC Masking

`kernel/arch/x86_64/timer.c` now masks the 8259 PIC before enabling the LAPIC
timer path.

That reduces ambiguity during early bring-up by making it explicit that timer
delivery is expected through the local APIC, not through any legacy PIC route.

## Why This Matters

For first x86 boots, the most valuable behavior is:

- clear failure
- stable halt
- enough state in logs to debug the fault

This slice improves exactly that, without needing a full debugger yet.
