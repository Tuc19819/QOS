CC ?= cc
AS ?= cc
LD ?= ld
CFLAGS_HOST ?= -std=c11 -Wall -Wextra -Werror -Iinclude -Ikernel/include
CFLAGS_KERNEL ?= -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -Iinclude -Ikernel/include
ASFLAGS_KERNEL ?= -ffreestanding -Iinclude -Ikernel/include
BUILD_DIR ?= build
KERNEL_TARGET ?= x86_64-unknown-none-elf
UEFI_TARGET ?= x86_64-unknown-windows
KERNEL_LINKER ?= ld.lld
UEFI_LINKER ?= lld-link
UEFI_CFLAGS ?= -std=c11 -Wall -Wextra -Werror -ffreestanding -fno-builtin -fshort-wchar -Iinclude -Ikernel/include
KERNEL_CFLAGS_TARGET := $(CFLAGS_KERNEL) -target $(KERNEL_TARGET)
KERNEL_ASFLAGS_TARGET := $(ASFLAGS_KERNEL) -target $(KERNEL_TARGET)
UEFI_CFLAGS_TARGET := $(UEFI_CFLAGS) -target $(UEFI_TARGET)

KERNEL_SRCS := \
	kernel/src/kstring.c \
	kernel/src/object_table.c \
	kernel/src/syscall_dispatch.c \
	kernel/src/syscalls.c \
	kernel/src/port.c \
	kernel/src/pmem.c \
	kernel/src/vmem.c \
	kernel/src/area.c \
	kernel/src/cell.c \
	kernel/src/sched.c \
	kernel/src/thread.c \
	kernel/src/store.c \
	kernel/src/soup.c \
	kernel/src/audit.c \
	kernel/src/process.c \
	kernel/src/time.c \
	kernel/src/boot.c \
	kernel/arch/x86_64/serial.c \
	kernel/arch/x86_64/gdt.c \
	kernel/arch/x86_64/idt.c \
	kernel/arch/x86_64/timer.c \
	kernel/arch/x86_64/vmem.c

KERNEL_ASM := \
	kernel/arch/x86_64/syscall_entry.S \
	kernel/arch/x86_64/kernel_entry.S \
	kernel/arch/x86_64/context_switch.S \
	kernel/arch/x86_64/interrupt_stubs.S

KERNEL_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(KERNEL_SRCS)) \
	$(patsubst %.S,$(BUILD_DIR)/%.o,$(KERNEL_ASM))

UEFI_SRCS := \
	boot/uefi/main.c

UEFI_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(UEFI_SRCS))
UEFI_APP := $(BUILD_DIR)/dist/EFI/BOOT/BOOTX64.EFI

OBJECT_CAP_TEST_SRCS := \
	tests/object_cap_test.c \
	kernel/src/kstring.c \
	kernel/src/object_table.c \
	kernel/src/vmem.c \
	kernel/src/pmem.c \
	kernel/src/area.c \
	kernel/src/port.c \
	kernel/src/cell.c \
	kernel/src/store.c \
	kernel/src/time.c \
	kernel/src/soup.c \
	kernel/src/audit.c \
	kernel/src/process.c \
	kernel/src/thread.c \
	kernel/src/syscalls.c

PMEM_TEST_SRCS := \
	tests/pmem_test.c

PORT_TEST_SRCS := \
	tests/port_test.c

ELF_LOADER_TEST_SRCS := \
	tests/elf_loader_test.c

VMEM_TEST_SRCS := \
	tests/vmem_test.c

AREA_TEST_SRCS := \
	tests/area_test.c

CELL_TEST_SRCS := \
	tests/cell_test.c

STORE_TEST_SRCS := \
	tests/store_test.c

SOUP_TEST_SRCS := \
	tests/soup_test.c

THREAD_TEST_SRCS := \
	tests/thread_test.c \
	tests/thread_test_process_stubs.c \
	kernel/src/kstring.c \
	kernel/src/object_table.c \
	kernel/src/thread.c

AUDIT_TEST_SRCS := \
	tests/audit_test.c

PROCESS_TEST_SRCS := \
	tests/process_test.c

THREAD_USER_TEST_SRCS := \
	tests/thread_userspace_test.c

TIME_TEST_SRCS := \
	tests/time_test.c

SNAPSHOT_TEST_SRCS := \
	tests/snapshot_test.c

PORT_CALL_TEST_SRCS := \
	tests/port_call_test.c

OBJECT_CAP_TEST_BIN := $(BUILD_DIR)/tests/object_cap_test
PMEM_TEST_BIN       := $(BUILD_DIR)/tests/pmem_test
PORT_TEST_BIN       := $(BUILD_DIR)/tests/port_test
ELF_LOADER_TEST_BIN := $(BUILD_DIR)/tests/elf_loader_test
VMEM_TEST_BIN       := $(BUILD_DIR)/tests/vmem_test
AREA_TEST_BIN       := $(BUILD_DIR)/tests/area_test
CELL_TEST_BIN       := $(BUILD_DIR)/tests/cell_test
STORE_TEST_BIN      := $(BUILD_DIR)/tests/store_test
SOUP_TEST_BIN       := $(BUILD_DIR)/tests/soup_test
THREAD_TEST_BIN     := $(BUILD_DIR)/tests/thread_test
AUDIT_TEST_BIN      := $(BUILD_DIR)/tests/audit_test
PROCESS_TEST_BIN      := $(BUILD_DIR)/tests/process_test
THREAD_USER_TEST_BIN  := $(BUILD_DIR)/tests/thread_userspace_test
TIME_TEST_BIN         := $(BUILD_DIR)/tests/time_test
SNAPSHOT_TEST_BIN     := $(BUILD_DIR)/tests/snapshot_test
PORT_CALL_TEST_BIN    := $(BUILD_DIR)/tests/port_call_test
HOST_TEST_BINS        := $(OBJECT_CAP_TEST_BIN) $(PMEM_TEST_BIN) $(PORT_TEST_BIN) \
                         $(ELF_LOADER_TEST_BIN) $(VMEM_TEST_BIN) $(AREA_TEST_BIN) \
                         $(CELL_TEST_BIN) $(STORE_TEST_BIN) $(SOUP_TEST_BIN) \
                         $(THREAD_TEST_BIN) $(AUDIT_TEST_BIN) $(PROCESS_TEST_BIN) \
                         $(THREAD_USER_TEST_BIN) $(TIME_TEST_BIN) \
                         $(SNAPSHOT_TEST_BIN) $(PORT_CALL_TEST_BIN)

KERNEL_ELF := $(BUILD_DIR)/kernel/qos-kernel.elf

.PHONY: all kernel-objs loader-objs kernel-elf uefi-app boot-artifacts test clean

all: kernel-objs loader-objs test

kernel-objs: $(KERNEL_OBJS)

loader-objs: $(UEFI_OBJS)

kernel-elf: $(KERNEL_OBJS)
	@mkdir -p $(dir $(KERNEL_ELF))
	@if ! command -v $(KERNEL_LINKER) >/dev/null 2>&1; then \
		echo "Missing kernel linker: $(KERNEL_LINKER)"; \
		echo "Install an ELF-capable linker such as ld.lld and rerun make kernel-elf."; \
		exit 1; \
	fi
	$(KERNEL_LINKER) -flavor gnu -m elf_x86_64 -nostdlib -T kernel/arch/x86_64/linker.ld -o $(KERNEL_ELF) $(KERNEL_OBJS)

uefi-app: $(UEFI_OBJS)
	@mkdir -p $(dir $(UEFI_APP))
	@if ! command -v $(UEFI_LINKER) >/dev/null 2>&1; then \
		echo "Missing UEFI linker: $(UEFI_LINKER)"; \
		echo "Install a PE/COFF-capable linker such as lld-link and rerun make uefi-app."; \
		exit 1; \
	fi
	$(UEFI_LINKER) /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:$(UEFI_APP) $(UEFI_OBJS)

boot-artifacts: kernel-elf uefi-app

test: $(HOST_TEST_BINS)
	@for t in $(HOST_TEST_BINS); do echo "--- $$t ---"; ./$$t || exit 1; done

$(OBJECT_CAP_TEST_BIN): $(OBJECT_CAP_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -DQOS_HOST_TEST=1 -o $@ $(OBJECT_CAP_TEST_SRCS)

$(PMEM_TEST_BIN): $(PMEM_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(PMEM_TEST_SRCS)

$(PORT_TEST_BIN): $(PORT_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(PORT_TEST_SRCS)

$(ELF_LOADER_TEST_BIN): $(ELF_LOADER_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(ELF_LOADER_TEST_SRCS)

$(VMEM_TEST_BIN): $(VMEM_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(VMEM_TEST_SRCS)

$(AREA_TEST_BIN): $(AREA_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(AREA_TEST_SRCS)

$(CELL_TEST_BIN): $(CELL_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(CELL_TEST_SRCS)

$(STORE_TEST_BIN): $(STORE_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(STORE_TEST_SRCS)

$(SOUP_TEST_BIN): $(SOUP_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(SOUP_TEST_SRCS)

$(THREAD_TEST_BIN): $(THREAD_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -DQOS_HOST_TEST=1 -o $@ $(THREAD_TEST_SRCS)

$(AUDIT_TEST_BIN): $(AUDIT_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(AUDIT_TEST_SRCS)

$(PROCESS_TEST_BIN): $(PROCESS_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(PROCESS_TEST_SRCS)

$(THREAD_USER_TEST_BIN): $(THREAD_USER_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -DQOS_HOST_TEST=1 -o $@ $(THREAD_USER_TEST_SRCS)

$(TIME_TEST_BIN): $(TIME_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -DQOS_HOST_TEST=1 -o $@ $(TIME_TEST_SRCS)

$(SNAPSHOT_TEST_BIN): $(SNAPSHOT_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -DQOS_HOST_TEST=1 -o $@ $(SNAPSHOT_TEST_SRCS)

$(PORT_CALL_TEST_BIN): $(PORT_CALL_TEST_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_HOST) -o $@ $(PORT_CALL_TEST_SRCS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	@if echo "$<" | grep -q '^boot/uefi/'; then \
		$(CC) $(UEFI_CFLAGS_TARGET) -c -o $@ $<; \
	else \
		$(CC) $(KERNEL_CFLAGS_TARGET) -c -o $@ $<; \
	fi

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(dir $@)
	$(AS) $(KERNEL_ASFLAGS_TARGET) -c -o $@ $<

clean:
	rm -rf $(BUILD_DIR)
