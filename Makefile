.DEFAULT_GOAL := all
.DELETE_ON_ERROR:

NASM ?= nasm
CLANG ?= clang
CROSS ?= x86_64-elf-
QEMU ?= qemu-system-x86_64
BUILD ?= build
SQLITE_DIR ?= sqlite
SQLITE_GEN := $(BUILD)/sqlite-src
SQLITE_OUT := $(BUILD)/sqlite-kernel
SQLITE_FLAGS := -DNDEBUG -DSQLITE_OS_OTHER=1 -DSQLITE_THREADSAFE=0 \
	-DSQLITE_ENABLE_MEMSYS5 -DSQLITE_ZERO_MALLOC -DSQLITE_OMIT_WAL \
	-DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_OMIT_LOCALTIME \
	-DSQLITE_OMIT_JSON -DSQLITE_TEMP_STORE=3
SQLITE_CFLAGS := --target=x86_64-unknown-none-elf -std=c11 -Oz -Wall -Wextra \
	-ffreestanding -fno-stack-protector -fno-pic -mno-red-zone \
	-I. -Isqlite_port/include -I$(SQLITE_GEN)
SQLITE_HEADERS := $(wildcard sqlite_port/include/*.h)
SQLITE_OBJECTS := $(SQLITE_OUT)/entry.o $(SQLITE_OUT)/port.o \
	$(SQLITE_OUT)/runtime.o $(SQLITE_OUT)/sqlite3.o $(SQLITE_OUT)/dbg.o $(SQLITE_OUT)/mem.o

.PHONY: all run run-sqlite clean
all: $(SQLITE_OUT)/kernel.elf

run-sqlite: run

run: $(SQLITE_OUT)/kernel.elf
	$(QEMU) -machine pc,accel=tcg -kernel $< -display none -monitor none \
		-serial stdio -no-reboot

$(SQLITE_GEN)/sqlite3.c: $(SQLITE_DIR)/manifest.uuid $(SQLITE_DIR)/Makefile.linux-generic
	mkdir -p $(SQLITE_GEN)
	$(MAKE) -C $(SQLITE_GEN) -f "$(abspath $(SQLITE_DIR))/Makefile.linux-generic" \
		TOP="$(abspath $(SQLITE_DIR))" sqlite3.c

$(SQLITE_OUT):
	mkdir -p $@

$(SQLITE_OUT)/entry.o: sqlite_port/entry.asm | $(SQLITE_OUT)
	$(NASM) -f elf64 $< -o $@

$(SQLITE_OUT)/sqlite3.o: $(SQLITE_GEN)/sqlite3.c $(SQLITE_HEADERS) Makefile | $(SQLITE_OUT)
	$(CLANG) $(filter-out -Wall -Wextra,$(SQLITE_CFLAGS)) $(SQLITE_FLAGS) -c $< -o $@

$(SQLITE_OUT)/port.o: $(SQLITE_GEN)/sqlite3.c dbg.h
$(SQLITE_OUT)/port.o $(SQLITE_OUT)/runtime.o: $(SQLITE_OUT)/%.o: sqlite_port/%.c $(SQLITE_HEADERS) Makefile | $(SQLITE_OUT)
	$(CLANG) $(SQLITE_CFLAGS) -c $< -o $@

$(SQLITE_OUT)/dbg.o $(SQLITE_OUT)/mem.o: $(SQLITE_OUT)/%.o: %.c %.h Makefile | $(SQLITE_OUT)
	$(CLANG) $(SQLITE_CFLAGS) -c $< -o $@

$(SQLITE_OUT)/kernel.elf: $(SQLITE_OBJECTS) sqlite_port/linker.ld
	$(CROSS)ld -T sqlite_port/linker.ld -o $@ $(SQLITE_OBJECTS)

clean:
	rm -rf $(BUILD)
