.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

NASM ?= nasm
CLANG ?= clang
CROSS ?= x86_64-elf-
QEMU ?= qemu-system-x86_64

BUILD := build
BOOT := $(BUILD)/boot.bin
KERNEL := $(BUILD)/kernel.bin
KERNEL_OBJECTS := $(BUILD)/kernel.o $(BUILD)/mem.o $(BUILD)/e820.o $(BUILD)/dbg.o \
	$(BUILD)/kvstore.o $(BUILD)/devshell.o
IMAGE := $(BUILD)/zzos.img

.PHONY: all run clean
all: $(IMAGE)

$(BUILD):
	mkdir -p $@

$(BOOT): boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(BUILD)/mem.o $(BUILD)/kvstore.o: mem.h
$(BUILD)/kernel.o $(BUILD)/e820.o: e820.h
$(BUILD)/kernel.o $(BUILD)/dbg.o $(BUILD)/devshell.o: dbg.h
$(BUILD)/kernel.o $(BUILD)/kvstore.o $(BUILD)/devshell.o: kvstore.h
$(BUILD)/kernel.o $(BUILD)/devshell.o: devshell.h

$(BUILD)/%.o: %.c | $(BUILD)
	$(CLANG) --target=x86_64-unknown-none-elf -std=c11 -O2 -Wall -Wextra \
		-ffreestanding -fno-stack-protector -fno-pic -mno-red-zone \
		-mgeneral-regs-only -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld
	$(CROSS)ld -T linker.ld -o $@ $(KERNEL_OBJECTS)

$(KERNEL): $(BUILD)/kernel.elf
	$(CROSS)objcopy -O binary $< $@

$(IMAGE): $(BOOT) $(KERNEL)
	dd if=/dev/zero of=$@ bs=512 count=65
	dd if=$(BOOT) of=$@ conv=notrunc
	dd if=$(KERNEL) of=$@ bs=512 seek=1 conv=notrunc

run: $(IMAGE)
	$(QEMU) -machine pc,accel=tcg -drive format=raw,file=$(IMAGE) \
		-display none -monitor none -serial stdio -no-reboot

clean:
	rm -rf $(BUILD)
