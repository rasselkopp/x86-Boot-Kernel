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

.PHONY: all clean
all: $(BUILD)/disk.img

# --- NASM-Include aus bootlayout.h erzeugen -----------------------------------
$(BUILD)/bootlayout.inc: include/bootlayout.h
	@mkdir -p $(dir $@)
	sed -n 's/^\#define[[:space:]]\+\([A-Za-z0-9_]\+\)[[:space:]]\+\(0x[0-9A-Fa-f]\+\|[0-9]\+\).*/%define \1 \2/p' $< > $@

# --- Stage 1 (MBR) ------------------------------------------------------------
$(BUILD)/stage1.bin: boot/bios/stage1.asm $(BUILD)/bootlayout.inc
	$(NASM) -f bin -I$(BUILD)/ -DDISK_SECTORS=$(DISK_SECTORS) -o $@ $<

# --- Stage 2 (MBR) -----------------------------------------------------------
$(BUILD)/stage2.bin: boot/bios/stage2.asm $(BUILD)/bootlayout.inc
	$(NASM) -f bin -I$(BUILD)/ -o $@ $<

# --- Dummy File -------------------------------------------------------------
$(BUILD)/dummy_kernel: | $(BUILD)
	echo "Das ist mein dummy Kernel\n" > $@

# --- Hybrid-Image: MBR | Stage 2 | FAT32-Partition ab LBA PART_START ----------
$(BUILD)/esp.img: $(BUILD)/dummy_kernel
	dd if=/dev/zero of=$@ bs=512 count=$(ESP_SECTORS) status=none
	mkfs.fat -F 32 -s 1 -n MYKERNEL $@ > /dev/null
	mcopy -i $@ $< ::KERNEL.ELF

$(BUILD)/disk.img: $(BUILD)/stage1.bin $(BUILD)/stage2.bin $(BUILD)/esp.img
	dd if=/dev/zero of=$@ bs=512 count=$(DISK_SECTORS) status=none
	dd if=$(BUILD)/stage1.bin of=$@ bs=512 count=1 conv=notrunc status=none
	dd if=$(BUILD)/stage2.bin of=$@ bs=512 seek=$(STAGE2_LBA) conv=notrunc status=none
	dd if=$(BUILD)/esp.img    of=$@ bs=512 seek=$(PART_START) conv=notrunc status=none	
clean:
	rm -rf $(BUILD)

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
