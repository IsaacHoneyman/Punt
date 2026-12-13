CXX := clang++
LD  := ld.lld

CXXFLAGS := --target=x86_64-elf -std=c++23 -O2 -g -Wall -Wextra \
            -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
            -fno-threadsafe-statics -fno-pic -mno-red-zone \
            -mgeneral-regs-only -mcmodel=kernel -masm=intel -Ikernelsrc
# .S files: preprocessed then assembled (start each with .intel_syntax noprefix)
ASFLAGS  := --target=x86_64-elf -g -Ikernelsrc
LDFLAGS  := -static -z max-page-size=0x1000 -T kernelsrc/kernel.ld

# Every .cpp and .S under kernelsrc/, including subfolders; objects mirror the folder layout in build/
# Objects keep the source extension (foo.cpp.o, foo.S.o) so foo.cpp and foo.S can coexist
SRCS   := $(shell find kernelsrc -name '*.cpp' -o -name '*.S')
OBJS   := $(SRCS:kernelsrc/%=build/%.o)
KERNEL := build/punt.elf # not build/kernel: that is the object folder for kernelsrc/kernel/
ISO    := build/punt.iso
INITRD := build/initrd.tar

# User programs: each folder usersrc/<name>/ becomes build/usersrc/<name>.elf, packed into the initrd
# as <name>.elf. No -Ikernelsrc: user code must not include kernel headers.
USER_ASFLAGS := --target=x86_64-elf -g
USER_LDFLAGS := -static -z max-page-size=0x1000 --fatal-warnings -T usersrc/user.ld
USER_PROGS   := $(patsubst usersrc/%/,%,$(wildcard usersrc/*/))
USER_SRCS    := $(shell find usersrc -name '*.S')
USER_OBJS    := $(USER_SRCS:usersrc/%=build/usersrc/%.o)
USER_ELFS    := $(USER_PROGS:%=build/usersrc/%.elf)

# Fullscreen, with the framebuffer scaled to fill the screen (Ctrl+Alt+F toggles fullscreen)
QEMU := qemu-system-x86_64 -M q35 -m 256m -cdrom $(ISO) -serial stdio -no-reboot \
        -display gtk,zoom-to-fit=on,full-screen=on

.PHONY: all run debug clean help

all: $(ISO)

help:
	@echo "make            build the kernel, user programs and ISO ($(ISO))"
	@echo "make run        build, then boot in QEMU (serial output in this terminal)"
	@echo "make debug      build, boot with interrupt logging (-d int), and wait for GDB on port 1234"
	@echo "make clean      delete build/ and iso_root/"
	@echo "make help       show this list"
	@echo ""
	@echo "Outputs: kernel $(strip $(KERNEL)), initrd $(INITRD) holding $(USER_ELFS)"

# Compile each .cpp to a .o (plus a .d file listing the headers it uses)
build/%.cpp.o: kernelsrc/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

# Assemble each .S to a .o
build/%.S.o: kernelsrc/%.S
	@mkdir -p $(dir $@)
	$(CXX) $(ASFLAGS) -MMD -MP -c $< -o $@

# Assemble each user .S (more specific than the kernel rule above, so make picks this one)
build/usersrc/%.S.o: usersrc/%.S
	@mkdir -p $(dir $@)
	$(CXX) $(USER_ASFLAGS) -MMD -MP -c $< -o $@

# One link rule per program, over the objects in its own folder
define USER_PROGRAM
build/usersrc/$(1).elf: $$(filter build/usersrc/$(1)/%,$$(USER_OBJS)) usersrc/user.ld
	$$(LD) $$(USER_LDFLAGS) $$(filter %.o,$$^) -o $$@
endef
$(foreach p,$(USER_PROGS),$(eval $(call USER_PROGRAM,$(p))))

# Link all objects into the kernel ELF
$(KERNEL): $(OBJS) kernelsrc/kernel.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# Pack the user programs into one USTAR archive (the kernel's parser expects this format, not GNU tar's
# default). Bare names (hello.elf, not ./hello.elf), no directory entries, sorted, fixed owner and time,
# so the same programs always give the same bytes.
$(INITRD): $(USER_ELFS)
	tar --format=ustar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 \
	    -cf $@ -C build/usersrc $(notdir $(USER_ELFS))

# Lay out the ISO contents, pack them, and make it BIOS-bootable
$(ISO): $(KERNEL) $(INITRD) limine.conf
	rm -rf iso_root
	mkdir -p iso_root/boot/limine iso_root/EFI/BOOT
	cp $(KERNEL) iso_root/boot/kernel
	cp $(INITRD) iso_root/boot/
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

-include $(OBJS:.o=.d) $(USER_OBJS:.o=.d)