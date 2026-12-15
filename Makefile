# =============================================================================
# MyKernel -- Build des BIOS-Pfads (Phase 1)
#
# Benoetigt: nasm
#
#   make          -> build/disk.img
# =============================================================================

BUILD        := build
IMG_MB       ?= 64

NASM         ?= nasm
CC           ?= gcc
LD           ?= ld
LLD          ?= lld-link-20
CLANG        ?= clang-20
OBJCOPY      ?= objcopy
STRIP        ?= strip
QEMU         ?= qemu-system-x86_64

# --- Werte aus include/bootlayout.h (einzige Quelle der Wahrheit) -------------
layout_val    = $(shell awk '/^#define[ \t]+$(1)[ \t]/ { print $$3 }' include/bootlayout.h)
STAGE2C_ADDR := $(call layout_val,STAGE2C_ADDR)
STAGE2_LBA   := $(call layout_val,STAGE2_LBA)
PART_START   := $(call layout_val,PART_START_LBA)

DISK_SECTORS := $(shell echo $$(( $(IMG_MB) * 2048 )))
ESP_SECTORS  := $(shell echo $$(( $(DISK_SECTORS) - $(PART_START) )))

# --- Compiler-Flags -----------------------------------------------------------
COMMON_CFLAGS := -std=gnu17 -O2 -g -Wall -Wextra \
                 -ffreestanding -fno-pic -fno-pie -fno-stack-protector \
                 -fno-asynchronous-unwind-tables -fno-delete-null-pointer-checks \
                 -fno-tree-loop-distribute-patterns \
                 -mno-red-zone -mgeneral-regs-only \
                 -Iinclude -Iboot/common -MMD -MP
STAGE2_CFLAGS := $(COMMON_CFLAGS) -mcmodel=small -Iboot/bios

LDFLAGS       := -nostdlib -static -z noexecstack \
                 $(shell $(LD) --help 2>/dev/null | grep -q no-warn-rwx-segments && echo --no-warn-rwx-segments)
KERNEL_CFLAGS := $(COMMON_CFLAGS) -mcmodel=kernel

UEFI_CFLAGS   := --target=x86_64-unknown-windows -std=gnu17 -O2 -Wall -Wextra \
               -ffreestanding -fshort-wchar -mno-red-zone -fno-stack-protector \
               -fno-builtin -Iboot/uefi -Iinclude -Iboot/common

# Exceptions testen:  make clean && make KTEST=3 run     (KTEST 1..6, siehe README)
KTEST ?=
ifneq ($(KTEST),)
KERNEL_EXTRA := -DKERNEL_TEST_EXC=$(KTEST)
endif
KERNEL_CFLAGS += -Ikernel $(KERNEL_EXTRA)

# --- Quellen ------------------------------------------------------------------
STAGE2_SRC := boot/bios/stage2_main.c boot/bios/console.c boot/common/memmap.c boot/common/elf64.c boot/common/mem.c boot/bios/rsdp.c boot/common/paging.c
UEFI_SRC := boot/uefi/loader.c boot/common/elf64.c boot/common/mem.c boot/common/memmap.c boot/uefi/uefi_memmap.c boot/uefi/uefi_info.c \
	    boot/uefi/handoff.c boot/uefi/uefi_console.c boot/common/paging.c boot/uefi/exit.c

STAGE2_OBJ := $(patsubst %.c,$(BUILD)/stage2/%.o,$(STAGE2_SRC))
UEFI_OBJ := $(patsubst %.c,$(BUILD)/uefi/%.obj,$(UEFI_SRC))

KERNEL_C_SRC := kernel/kernel.c kernel/fbcon.c kernel/serial.c kernel/idt.c kernel/gdt.c kernel/exceptions.c
KERNEL_ASM   := entry cpu isr
KERNEL_OBJ   := $(patsubst %,$(BUILD)/kernel/%.o,$(KERNEL_ASM)) \
	        $(patsubst %.c,$(BUILD)/kernel/%.o,$(KERNEL_C_SRC))

# --- BUILD -------------------------------------------------------------------
.PHONY: all test clean run
all: $(BUILD)/disk.img

# --- NASM-Include aus bootlayout.h erzeugen -----------------------------------
$(BUILD)/bootlayout.inc: include/bootlayout.h
	@mkdir -p $(dir $@)
	sed -n 's/^\#define[[:space:]]\+\([A-Za-z0-9_]\+\)[[:space:]]\+\(0x[0-9A-Fa-f]\+\|[0-9]\+\).*/%define \1 \2/p' $< > $@

# --- Stage 1 (MBR) ------------------------------------------------------------
$(BUILD)/stage1.bin: boot/bios/stage1.asm $(BUILD)/bootlayout.inc
	$(NASM) -f bin -I$(BUILD)/ -DDISK_SECTORS=$(DISK_SECTORS) -o $@ $<

# --- UEFI asm -----------------------------------------------------------------
$(BUILD)/efi.obj: boot/uefi/efi.asm
	$(NASM) -f win64 -I$(BUILD)/ -o $@ $<

$(BUILD)/handoff.obj: boot/uefi/handoff.asm
	$(NASM) -f win64 -I$(BUILD)/ -o $@ $<

# --- UEFI C -------------------------------------------------------------------
$(BUILD)/uefi/%.obj: %.c
	@mkdir -p $(dir $@)
	$(CLANG) $(UEFI_CFLAGS) -c $< -o $@

$(BUILD)/BOOTX64.EFI: $(BUILD)/efi.obj $(BUILD)/handoff.obj $(UEFI_OBJ)
	$(LLD) /subsystem:efi_application /entry:efi_main /nodefaultlib /machine:x64 /out:$@ $^

# --- Stage 2: C-Teil (64 Bit, flach an STAGE2C_ADDR) + asm-Teil ---------------
$(BUILD)/stage2/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(STAGE2_CFLAGS) -c $< -o $@

$(BUILD)/stage2c.elf: $(STAGE2_OBJ) boot/bios/stage2.ld
	$(LD) $(LDFLAGS) --defsym=STAGE2C_ADDR=$(STAGE2C_ADDR) -T boot/bios/stage2.ld -o $@ $(STAGE2_OBJ)

$(BUILD)/stage2c.bin: $(BUILD)/stage2c.elf
	$(OBJCOPY) -O binary $< $@

# --- Stage 2 (MBR) -----------------------------------------------------------
$(BUILD)/stage2.bin: boot/bios/stage2.asm $(BUILD)/bootlayout.inc $(BUILD)/stage2c.bin
	$(NASM) -f bin -I$(BUILD)/ -o $@ $<

# --- Kernel (Higher Half, ELF64) ----------------------------------------------
$(BUILD)/kernel/%.o: kernel/%.asm
	@mkdir -p $(dir $@)
	$(NASM) -f elf64 -o $@ $<

$(BUILD)/kernel/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJ) linker/kernel.ld
	$(LD) $(LDFLAGS) -z max-page-size=0x1000 -T linker/kernel.ld -o $@ $(KERNEL_OBJ)

$(BUILD)/kernel.stripped.elf: $(BUILD)/kernel.elf
	$(STRIP) --strip-debug -o $@ $<

# --- Hybrid-Image: MBR | Stage 2 | FAT32-Partition ab LBA PART_START ----------
$(BUILD)/esp.img: $(BUILD)/kernel.stripped.elf $(BUILD)/BOOTX64.EFI
	dd if=/dev/zero of=$@ bs=512 count=$(ESP_SECTORS) status=none
	mkfs.fat -F 32 -s 1 -n MYKERNEL $@ > /dev/null
	mcopy -i $@ $(BUILD)/kernel.stripped.elf ::KERNEL.ELF
	mmd   -i $@ ::EFI ::EFI/BOOT
	mcopy -i $@ build/BOOTX64.EFI ::EFI/BOOT/BOOTX64.EFI		

$(BUILD)/disk.img: $(BUILD)/stage1.bin $(BUILD)/stage2.bin $(BUILD)/esp.img
	dd if=/dev/zero of=$@ bs=512 count=$(DISK_SECTORS) status=none
	dd if=$(BUILD)/stage1.bin of=$@ bs=512 count=1 conv=notrunc status=none
	dd if=$(BUILD)/stage2.bin of=$@ bs=512 seek=$(STAGE2_LBA) conv=notrunc status=none
	dd if=$(BUILD)/esp.img    of=$@ bs=512 seek=$(PART_START) conv=notrunc status=none	

# --- Test -----------------------------------------------------
$(BUILD)/test: test/host_test.c boot/common/paging.c boot/common/memmap.c boot/common/elf64.c boot/bios/rsdp.c
	gcc -g -fsanitize=address,undefined -Iboot/uefi/ -Iinclude/ -Iboot/common/ -Iboot/bios/ -include sim.h '-DELF64_PHYS_PTR(p)=sim_ptr(p)' -o $@ $^

$(BUILD)/test_gdt_idt: test/gdt_idt_test.c kernel/gdt_desc.h kernel/idt_gate.h
	@mkdir -p $(dir $@)
	$(CC) -std=gnu17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -Ikernel -Iinclude -o $@ $<

$(BUILD)/frame_layout: test/frame_layout.c kernel/interrupts.h
	@mkdir -p $(dir $@)
	$(CC) -std=gnu17 -Wall -Wextra -Ikernel -Iinclude -o $@ $<

test: $(BUILD)/test 
	./$(BUILD)/test "build/kernel.elf"
	
run: $(BUILD)/test_gdt_idt $(BUILD)/frame_layout 
	./$(BUILD)/test_gdt_idt
	python3 test/check_isr_layout.py $(BUILD)/frame_layout kernel/isr.asm

clean:
	rm -rf $(BUILD)

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
