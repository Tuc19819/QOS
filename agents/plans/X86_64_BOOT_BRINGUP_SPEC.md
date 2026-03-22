# x86_64 UEFI Boot And Bring-Up Specification v0

## Purpose

This document defines the MVP boot and bring-up plan for the first real hardware target:

- x86_64
- UEFI
- ACPI
- SMP-capable commodity PC hardware

The purpose is to get to a stable early kernel capable of:

- console output
- memory management
- interrupt/timer handling
- scheduler bring-up
- userspace bootstrap

## Why x86_64 First

- It is the fastest path to a real working computer.
- It aligns with TempleOS-derived direct-control study and mainstream PC hardware.
- It preserves later arm64 portability without making arm64 firmware variance the first blocker.

## Target MVP Platform

- x86_64 only
- UEFI boot
- GOP framebuffer
- ACPI tables available
- APIC/x2APIC when available
- HPET or LAPIC timer
- NVMe preferred
- USB keyboard
- serial console optional but recommended

## Boot Stages

## Stage 0: Firmware

Provided by machine:

- UEFI firmware
- memory map
- framebuffer/GOP
- ACPI pointers

## Stage 1: Bootloader

Bootloader responsibilities:

- load kernel image
- load initramfs or bootstrap bundle
- gather UEFI memory map
- gather framebuffer info
- locate ACPI RSDP
- switch to desired paging state if needed
- pass boot information block to kernel

Recommended MVP:

- simple custom UEFI loader
- no GRUB dependency in architecture

## Stage 2: Early kernel entry

Early kernel entry must:

- establish known stack
- validate boot info block
- set up early page tables
- establish kernel virtual base
- initialize early console
- initialize early panic path

Phase gate:

- the first diagnostic CPL3 drop may happen before the final kernel virtual
  base work is complete
- real userspace bootstrap is not complete until the kernel can re-enter safely
  from a process-owned CR3 without depending on the low identity-map shortcut

## Memory Model

Initial memory requirements:

- higher-half kernel mapping preferred
- direct physical memory map window recommended
- separate kernel heap region
- bootstrap allocator before full VM

Bring-up order:

1. parse firmware memory map
2. reserve kernel image and boot structures
3. create physical page allocator
4. create early virtual mappings
5. initialize full VM subsystem

Important constraint:

- as long as the kernel is still executing from a low identity-mapped window,
  process-CR3 userspace bootstrap is diagnostic only
- the production path requires a stable higher-half or otherwise separated
  kernel mapping model

## CPU Bring-Up

Bootstrap processor must:

- establish GDT/IDT
- initialize exception handlers
- enable syscall/sysret path
- set up per-CPU data
- initialize local APIC

Application processor bring-up later in early boot:

- trampoline
- per-CPU stack
- per-CPU state
- scheduler registration

## Required Early Tables And Structures

- GDT
- IDT
- TSS
- per-CPU data block
- physical page bitmap or free list
- early object table stub
- kernel log ring buffer

## Interrupt And Exception Bring-Up

Must support first:

- page fault
- general protection fault
- breakpoint
- invalid opcode
- timer interrupt
- spurious interrupt

MVP goal:

- panic with useful diagnostics on fatal exceptions
- recover only from well-understood faults later

## Timer Bring-Up

Preferred timer order:

1. LAPIC timer
2. HPET as supporting source
3. TSC calibration for timekeeping

Need:

- monotonic clock
- sleep/wakeup
- scheduler tick or tickless scheduling base

## Console Bring-Up

Must support:

- early serial logging if present
- GOP framebuffer text console or minimal graphical console

Recommendation:

- implement serial first for debugging
- framebuffer console second

## ACPI Bring-Up

Need to parse:

- RSDP
- XSDT/RSDT
- MADT for APIC topology
- FADT for basic power info
- MCFG later for PCIe config space

MVP ACPI usage:

- CPU/APIC discovery
- timer/platform setup
- reboot/shutdown path later

## Scheduler Bring-Up

Before userspace:

- idle thread per CPU
- bootstrap kernel thread
- runnable queue
- context switch path
- sleep/wakeup primitives

MVP scheduler:

- preemptive
- priority-based with simple classes
- no hard realtime guarantees initially

## Userspace Bootstrap

The first userspace process should:

- receive bootstrap capabilities
- own initial service ports
- mount initial projection or bootstrap store
- launch system service cell(s)

Required bootstrap capabilities:

- root system cell admin
- early log/audit stream
- bootstrap store or init bundle access
- device-manager bootstrap port

Completion rule:

- a simple CPL3 privilege-drop test does not satisfy this milestone
- this milestone is complete only when the bootstrap process runs on its own
  process CR3, can trap or fault back into the kernel safely, and can launch
  the first broker or service process from userspace

## Storage Bring-Up

Storage order:

1. initramfs/bootstrap image
2. simple block I/O abstraction
3. NVMe driver
4. store backend on NVMe

Do not block early kernel bring-up on full persistent store support.

## Device Bring-Up Order

1. serial
2. framebuffer
3. timer/APIC
4. keyboard input
5. PCIe enumeration
6. NVMe
7. Ethernet

## Debugging Requirements

Must have from early MVP:

- panic screen/log
- stack traces
- register dump
- memory map dump
- boot stage markers

Recommended:

- QEMU debug support
- GDB stub later

## Boot Info Block

Kernel boot info block should include:

- kernel image base and size
- init bundle location
- UEFI memory map pointer and descriptor size
- framebuffer base, width, height, stride, format
- ACPI RSDP pointer
- command line pointer
- boot timestamp or firmware clock info if available

## Bring-Up Milestones

## Milestone 1

- UEFI loader
- kernel entry
- serial output

## Milestone 2

- page allocator
- IDT/GDT/TSS
- exception handlers

## Milestone 3

- LAPIC timer
- scheduler
- context switching

## Milestone 4

- userspace bootstrap
- syscall entry
- port and area syscalls

## Milestone 5

- framebuffer console
- keyboard input
- NVMe

## Non-Goals For First Bring-Up

- accelerated graphics
- suspend/resume
- ACPI deep power management
- arm64 support
- full device hotplug

## Immediate Implementation Plan

1. define boot info block structure
2. write custom UEFI loader
3. bring up serial console
4. bring up physical memory allocator
5. bring up IDT/GDT/TSS and exception handlers
6. bring up LAPIC timer and one-CPU scheduler
7. enter first userspace bootstrap task
