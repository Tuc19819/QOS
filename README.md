# QOS

This repository currently contains:

- research documents under [`research/`](/Volumes/ThunderBlade/QOS/research)
- initial native interface headers under [`include/qos/`](/Volumes/ThunderBlade/QOS/include/qos)
- initial kernel skeletons under [`kernel/`](/Volumes/ThunderBlade/QOS/kernel)
- initial userspace header passthroughs under [`user/`](/Volumes/ThunderBlade/QOS/user)

The current code is a scaffold, not a bootable kernel yet.

Immediate next implementation targets:

1. LAPIC/IDT exception plumbing
2. real UEFI kernel image loading and jump handoff
3. timer interrupt routing into the scheduler
4. kernel ELF link path with an ELF-capable linker toolchain
5. first userspace bootstrap task
