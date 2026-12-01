.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

NASM ?= nasm
CLANG ?= clang
CROSS ?= x86_64-elf-
QEMU ?= qemu-system-x86_64
NVME_IMAGE ?=
LWIP_DIR ?= lwip

ifneq ($(strip $(NVME_IMAGE)),)
NVME_ARGS = -drive if=none,id=ssd,format=raw,file="$(NVME_IMAGE)" \
	-device nvme,drive=ssd,serial=zzos
endif

BUILD := build
BOOT := $(BUILD)/boot.bin
KERNEL := $(BUILD)/kernel.bin
KERNEL_OBJECTS := $(BUILD)/kernel.o $(BUILD)/mem.o $(BUILD)/e820.o $(BUILD)/dbg.o \
	$(BUILD)/kvstore.o $(BUILD)/devshell.o $(BUILD)/pci.o $(BUILD)/nvme.o \
	$(BUILD)/kvsave.o $(BUILD)/enet.o
IMAGE := $(BUILD)/zzos.img

ifeq ($(NETWORK),1)
ifeq ($(wildcard $(LWIP_DIR)/src/include/lwip/init.h),)
$(error lwIP checkout missing at $(LWIP_DIR). Clone lwIP there or set LWIP_DIR)
endif
LWIP_SOURCES := core/init core/def core/inet_chksum core/ip core/mem core/memp \
	core/netif core/pbuf core/stats core/tcp core/tcp_in core/tcp_out core/timeouts \
	core/ipv4/etharp core/ipv4/icmp core/ipv4/ip4 core/ipv4/ip4_addr netif/ethernet
LWIP_OBJECTS := $(addprefix $(BUILD)/lwip-obj/,$(addsuffix .o,$(LWIP_SOURCES)))
LWIP_HEADERS := $(wildcard lwip_port/*.h lwip_port/arch/*.h)
KERNEL_OBJECTS += $(BUILD)/serverd.o $(BUILD)/lwip_port/platform.o $(LWIP_OBJECTS)
NETWORK_FLAGS := -Os -DZZOS_NETWORK -I. -Ilwip_port -I$(LWIP_DIR)/src/include -MMD -MP
NETWORK_ARGS := -nic user,model=e1000,hostfwd=tcp:127.0.0.1:7379-:7379
-include $(KERNEL_OBJECTS:.o=.d)
endif

.PHONY: all run run-server clean
all: $(IMAGE)

$(BUILD):
	mkdir -p $@

$(BOOT): boot.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(BUILD)/mem.o $(BUILD)/kvstore.o $(BUILD)/nvme.o $(BUILD)/kvsave.o: mem.h
$(BUILD)/kernel.o $(BUILD)/e820.o: e820.h
$(BUILD)/kernel.o $(BUILD)/dbg.o $(BUILD)/devshell.o $(BUILD)/pci.o: dbg.h
$(BUILD)/kernel.o $(BUILD)/kvstore.o $(BUILD)/devshell.o $(BUILD)/kvsave.o: kvstore.h
$(BUILD)/kernel.o $(BUILD)/devshell.o: devshell.h
$(BUILD)/devshell.o $(BUILD)/pci.o $(BUILD)/nvme.o $(BUILD)/enet.o: pci.h
$(BUILD)/devshell.o $(BUILD)/enet.o: enet.h
$(BUILD)/devshell.o $(BUILD)/nvme.o $(BUILD)/kvsave.o: nvme.h
$(BUILD)/kernel.o $(BUILD)/devshell.o $(BUILD)/kvsave.o: kvsave.h
$(BUILD)/enet.o: mem.h

ifeq ($(NETWORK),1)
$(BUILD)/kernel.o $(BUILD)/devshell.o $(BUILD)/serverd.o: serverd.h
$(BUILD)/serverd.o $(BUILD)/lwip_port/platform.o: $(LWIP_HEADERS) Makefile
$(BUILD)/serverd.o: enet.h mem.h kvsave.h kvstore.h

$(BUILD)/lwip-obj/%.o: $(LWIP_DIR)/src/%.c $(LWIP_HEADERS) Makefile
	mkdir -p $(dir $@)
	$(CLANG) $(KERNEL_CFLAGS) $(NETWORK_FLAGS) -c $< -o $@
endif

KERNEL_CFLAGS := --target=x86_64-unknown-none-elf -std=c11 -O2 -Wall -Wextra \
	-ffreestanding -fno-stack-protector -fno-pic -mno-red-zone -mgeneral-regs-only

$(BUILD)/%.o: %.c | $(BUILD)
	mkdir -p $(dir $@)
	$(CLANG) $(KERNEL_CFLAGS) $(NETWORK_FLAGS) -c $< -o $@

$(BUILD)/kernel.elf: $(KERNEL_OBJECTS) linker.ld
	$(CROSS)ld -T linker.ld -o $@ $(KERNEL_OBJECTS)

$(KERNEL): $(BUILD)/kernel.elf
	$(CROSS)objcopy -O binary $< $@

$(IMAGE): $(BOOT) $(KERNEL)
	dd if=/dev/zero of=$@ bs=512 count=257
	dd if=$(BOOT) of=$@ conv=notrunc
	dd if=$(KERNEL) of=$@ bs=512 seek=1 conv=notrunc

run: $(IMAGE)
	$(QEMU) -machine pc,accel=tcg -drive format=raw,file=$(IMAGE) \
		$(NVME_ARGS) $(NETWORK_ARGS) -display none -monitor none -serial stdio -no-reboot

run-server:
	$(MAKE) NETWORK=1 BUILD=$(BUILD)/server run

clean:
	rm -rf $(BUILD)
