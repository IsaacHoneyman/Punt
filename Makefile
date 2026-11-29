CXX := clang++
LD  := ld.lld

CXXFLAGS := --target=x86_64-elf -std=c++23 -O2 -g -Wall -Wextra \
            -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
            -fno-threadsafe-statics -fno-pic -mno-red-zone \
            -mgeneral-regs-only -mcmodel=kernel -masm=intel -Isrc
# .S files: preprocessed then assembled (start each with .intel_syntax noprefix)
ASFLAGS  := --target=x86_64-elf -g -Isrc
LDFLAGS  := -static -z max-page-size=0x1000 -T linker.ld

# Every .cpp and .S under src/, including subfolders; objects mirror the folder layout in build/
# Objects keep the source extension (foo.cpp.o, foo.S.o) so foo.cpp and foo.S can coexist
SRCS   := $(shell find src -name '*.cpp' -o -name '*.S')
OBJS   := $(SRCS:src/%=build/%.o)
KERNEL := build/punt.elf # not build/kernel: that is the object folder for src/kernel/
ISO    := build/punt.iso

# Fullscreen, with the framebuffer scaled to fill the screen (Ctrl+Alt+F toggles fullscreen)
QEMU := qemu-system-x86_64 -M q35 -m 256M -cdrom $(ISO) -serial stdio -no-reboot \
        -display gtk,zoom-to-fit=on,full-screen=on

.PHONY: all run debug clean

all: $(ISO)

# Compile each .cpp to a .o (plus a .d file listing the headers it uses)
build/%.cpp.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -c $< -o $@

# Assemble each .S to a .o
build/%.S.o: src/%.S
	@mkdir -p $(dir $@)
	$(CXX) $(ASFLAGS) -MMD -c $< -o $@

# Link all objects into the kernel ELF
$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# Lay out the ISO contents, pack them, and make it BIOS-bootable
$(ISO): $(KERNEL) limine.conf
	rm -rf iso_root
	mkdir -p iso_root/boot/limine iso_root/EFI/BOOT
	cp $(KERNEL) iso_root/boot/kernel
	cp limine.conf limine/limine-bios.sys limine/limine-bios-cd.bin \
	   limine/limine-uefi-cd.bin iso_root/boot/limine/
	cp limine/BOOTX64.EFI iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin \
	    -no-emul-boot -boot-load-size 4 -boot-info-table -hfsplus \
	    -apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin \
	    -efi-boot-part --efi-boot-image --protective-msdos-label \
	    iso_root -o $@

run: $(ISO)
	$(QEMU)

# Log every interrupt/exception and wait for GDB on port 1234
debug: $(ISO)
	$(QEMU) -d int -s -S

clean:
	rm -rf build iso_root

-include $(OBJS:.o=.d)