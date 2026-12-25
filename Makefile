CXX := clang++-20
CC  := clang-20
LD  := ld.lld

CXXFLAGS := --target=x86_64-elf -std=c++23 -O2 -g -Wall -Wextra -Wimplicit-fallthrough \
            -ffreestanding -fno-exceptions -fno-rtti -fno-stack-protector \
            -fno-threadsafe-statics -fno-pic -mno-red-zone \
            -mgeneral-regs-only -mcmodel=kernel -masm=intel -Ikernelsrc -Ishared
# .S files: preprocessed then assembled (start each with .intel_syntax noprefix)
ASFLAGS  := --target=x86_64-elf -g -Ikernelsrc
# shared/*.c compiled for the kernel: C, but with the kernel's code model, no red zone and no SSE
KERNEL_CFLAGS := --target=x86_64-elf -std=c23 -O2 -g -Wall -Wextra -Wimplicit-fallthrough -ffreestanding -fno-stack-protector \
                 -fno-pic -mno-red-zone -mgeneral-regs-only -mcmodel=kernel -Ishared
LDFLAGS  := -static -z max-page-size=0x1000 -T kernelsrc/kernel.ld

# Every .cpp and .S under kernelsrc/, including subfolders; objects mirror the folder layout in build/
# Objects keep the source extension (foo.cpp.o, foo.S.o) so foo.cpp and foo.S can coexist
SRCS   := $(shell find kernelsrc -name '*.cpp' -o -name '*.S')
OBJS   := $(SRCS:kernelsrc/%=build/%.o)
# shared/*.c (code both sides use, e.g. memcpy) is compiled twice, once with each side's flags:
# build/shared/kernel/ is linked into the kernel, build/shared/user/ into every user program
SHARED_SRCS := $(wildcard shared/*.c)
OBJS        += $(SHARED_SRCS:shared/%=build/shared/kernel/%.o)
KERNEL := build/punt.elf # not build/kernel: that is the object folder for kernelsrc/kernel/
ISO    := build/punt.iso
INITRD := build/initrd.tar

# User programs: each folder usersrc/<name>/ (except libc/) becomes build/usersrc/<name>.elf, packed
# into the initrd as <name>.elf, with every libc object linked in. No -Ikernelsrc: user code must not
# include kernel headers; shared/ (on both include paths) holds what both sides use, such as syscall
# numbers and errors, so it must stay valid C and C++. C flags differ from the kernel's on purpose:
# no -mcmodel=kernel (programs sit at 0x400000, the default small model), no -mgeneral-regs-only (user
# tasks have SSE), no -mno-red-zone (interrupts from ring 3 switch to the kernel stack, so the red zone
# is safe)
USER_ASFLAGS := --target=x86_64-elf -g
USER_CFLAGS  := --target=x86_64-elf -ffunction-sections -fdata-sections -std=c23 -O2 -g -Wall -Wextra -Wimplicit-fallthrough -ffreestanding \
                -fno-pic -fno-stack-protector -fno-asynchronous-unwind-tables \
                -Iusersrc/libc/include -Ishared
USER_LDFLAGS := -static --gc-sections -z max-page-size=0x1000 --fatal-warnings -T usersrc/user.ld
USER_PROGS   := $(filter-out libc,$(patsubst usersrc/%/,%,$(wildcard usersrc/*/)))
USER_SRCS    := $(shell find usersrc -name '*.S' -o -name '*.c')
USER_OBJS    := $(USER_SRCS:usersrc/%=build/usersrc/%.o)
USER_ELFS    := $(USER_PROGS:%=build/usersrc/%.elf)
LIBC_SRCS    := $(shell find usersrc/libc -name '*.S' -o -name '*.c' 2>/dev/null)
LIBC_OBJS    := $(LIBC_SRCS:usersrc/%=build/usersrc/%.o) $(SHARED_SRCS:shared/%=build/shared/user/%.o)

# Fullscreen; 1:1 on a 1920x1080 monitor, as limine.conf sets that resolution (Ctrl+Alt+F toggles fullscreen)
QEMU := qemu-system-x86_64 -M q35 -m 256m -cdrom $(ISO) -serial stdio -no-reboot \
        -display gtk,full-screen=on,zoom-to-fit=on

.PHONY: all run debug clean help

all: $(ISO)

help:
	@echo "make            build the kernel, user programs and ISO ($(ISO))"
	@echo "make run        build, then boot in QEMU (serial output in this terminal)"
	@echo "make debug      build, boot with interrupt logging (-d int), and wait for GDB on port 1234"
	@echo "make clean      delete build/ and iso_root/ (keeps the downloaded limine/)"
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

# Compile each user .c (the kernel has no .c rule, so nothing clashes)
build/usersrc/%.c.o: usersrc/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -MMD -MP -c $< -o $@

# The two copies of each shared .c file
build/shared/kernel/%.c.o: shared/%.c
	@mkdir -p $(dir $@)
	$(CC) $(KERNEL_CFLAGS) -MMD -MP -c $< -o $@

build/shared/user/%.c.o: shared/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -MMD -MP -c $< -o $@

# One link rule per program, over the objects in its own folder plus every libc object (plain objects,
# not a libc.a: simpler while libc is small, and _start is always linked in)
define USER_PROGRAM
build/usersrc/$(1).elf: $$(filter build/usersrc/$(1)/%,$$(USER_OBJS)) $$(LIBC_OBJS) usersrc/user.ld
	$$(LD) $$(USER_LDFLAGS) $$(filter %.o,$$^) -o $$@
endef
$(foreach p,$(USER_PROGS),$(eval $(call USER_PROGRAM,$(p))))

# Link all objects into the kernel ELF
$(KERNEL): $(OBJS) kernelsrc/kernel.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

# Pack the user programs into one USTAR archive (the kernel's parser expects this format, not GNU tar's
# default). Bare names (hello.elf, not ./hello.elf), no directory entries, sorted, fixed owner and time,
# so the same programs always give the same bytes.
# build/initrd.list holds the program list and is rewritten only when that list changes (checked every
# time make starts), so adding or deleting a program folder repacks the archive even if no ELF is newer.
INITRD_LIST := build/initrd.list
$(shell mkdir -p build; echo '$(USER_ELFS)' | cmp -s - $(INITRD_LIST) || echo '$(USER_ELFS)' > $(INITRD_LIST))

$(INITRD): $(USER_ELFS) $(INITRD_LIST)
	tar --format=ustar --sort=name --owner=0 --group=0 --numeric-owner --mtime=@0 \
	    -cf $@ -C build/usersrc $(notdir $(USER_ELFS))

# Limine's prebuilt bootloader files, fetched on the first build (limine/ is gitignored). Pinned to the
# release the kernel is tested with; kernelsrc/boot/limine/limine.h should match it. To upgrade, change
# the version and delete limine/.
LIMINE_VERSION := v11.4.1
limine:
	git clone https://github.com/Limine-Bootloader/Limine.git --branch=$(LIMINE_VERSION)-binary --depth=1 $@

# Lay out the ISO contents, pack them, and make it BIOS-bootable.
# limine is order-only (after |): it only has to exist, so its timestamp never forces an ISO rebuild
$(ISO): $(KERNEL) $(INITRD) limine.conf | limine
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

-include $(OBJS:.o=.d) $(USER_OBJS:.o=.d) $(SHARED_SRCS:shared/%=build/shared/user/%.d)