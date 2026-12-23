# ORBIX derleme sistemi
CC      ?= gcc
LD      ?= ld
CFLAGS   = -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -ffreestanding -Istubinc -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mcmodel=kernel -mno-sse -mno-sse2 -mno-mmx -mno-80387 -fno-builtin-memcpy -fno-builtin-memset \
           -fno-builtin-memmove -fno-builtin-memcmp -fno-builtin-strlen -fno-lto -Ikernel -Ithird_party/bearssl/inc -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_RDRAND=0 -DBR_USE_UNIX_TIME=0 -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=0 -DBR_USE_WIN32_RAND=0 -DBR_USE_WIN32_TIME=0 -DBR_POWER8=0 -DLIMINE_API_REVISION=2 -Wno-misleading-indentation -MMD -MP
LDFLAGS  = -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld
SRC_C    = $(wildcard kernel/*.c)
SRC_S    = $(wildcard kernel/*.S)
UPROGS   = build/user/hello.elf build/user/sysinfo.elf build/user/crash.elf build/user/fileio.elf build/user/wget.elf build/user/libctest.elf build/user/guidemo.elf build/user/isotest.elf
RPROGS   = build/user/primes.elf build/user/fib.elf build/user/banner.elf
OBJ      = $(patsubst kernel/%.c,build/%.o,$(SRC_C)) $(patsubst kernel/%.S,build/%.o,$(SRC_S))
OBJ     += build/orbrepo.o
SRC_BSSL = $(shell find third_party/bearssl/src -name '*.c')
OBJ     += $(patsubst third_party/bearssl/src/%.c,build/bssl/%.o,$(SRC_BSSL))
LIMINE  ?= limine
ISO      = build/orbix-x86_64.iso

.PHONY: all kernel iso run test clean
all: iso
kernel: build/orbix.elf
build/%.o: kernel/%.c | build
	$(CC) $(CFLAGS) -c $< -o $@
build/bssl/%.o: third_party/bearssl/src/%.c | build
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -w -Ithird_party/bearssl/src -c $< -o $@
build/%.o: kernel/%.S | build
	$(CC) $(CFLAGS) -c $< -o $@
build:
	mkdir -p build
UCF = -ffreestanding -nostdlib -static -fno-pic -fno-pie -fno-stack-protector -mno-red-zone -mno-sse -mno-mmx -O2 -Wl,-Ttext-segment=0x400000 -Wl,-z,max-page-size=0x1000 -Wl,--build-id=none
build/user/hello.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_HELLO $< -o $@
build/user/sysinfo.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_SYSINFO $< -o $@
build/user/isotest.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_ISOTEST $< -o $@
build/user/guidemo.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_GUIDEMO $< -o $@
build/user/wget.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_WGET $< -o $@
build/user/fileio.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_FILEIO $< -o $@
build/user/crash.elf: user/hello.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_CRASH $< -o $@
build/user/primes.elf: user/tools.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_PRIMES $< -o $@
build/user/fib.elf: user/tools.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_FIB $< -o $@
build/user/banner.elf: user/tools.c | build
	mkdir -p build/user && $(CC) $(UCF) -DPROG_BANNER $< -o $@
build/orbrepo.S: tools/mkrepo.py $(RPROGS) | build
	python3 tools/mkrepo.py build/user build/repo $@
build/orbrepo.o: build/orbrepo.S
	$(CC) $(CFLAGS) -c $< -o $@
build/userprogs.o: kernel/userprogs.S third_party/musl/ld-musl-x86_64.so.1 $(UPROGS) | build
	$(CC) $(CFLAGS) -c $< -o $@
build/orbix.elf: $(OBJ)
	$(LD) $(LDFLAGS) $(OBJ) -o $@

iso: $(ISO)
$(ISO): build/orbix.elf boot/limine.conf
	rm -rf build/iso && mkdir -p build/iso/boot/limine build/iso/EFI/BOOT
	cp build/orbix.elf build/iso/boot/orbix.elf
	cp boot/limine.conf build/iso/boot/limine/limine.conf
	cp $(LIMINE)/limine-bios.sys $(LIMINE)/limine-bios-cd.bin $(LIMINE)/limine-uefi-cd.bin build/iso/boot/limine/
	cp $(LIMINE)/BOOTX64.EFI build/iso/EFI/BOOT/
	cp $(LIMINE)/BOOTX64.EFI build/iso/boot/BOOTX64.EFI
	xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
	  -hfsplus -apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image \
	  --protective-msdos-label build/iso -o $(ISO) 2>&1 | tail -n 3
	$(LIMINE)/limine bios-install $(ISO)
	@ls -l $(ISO)

run: iso
	qemu-system-x86_64 -m 512M -cdrom $(ISO) -serial stdio -boot d
test: iso
	python3 tools/qemu_test.py $(ISO)
clean:
	rm -rf build
-include $(wildcard build/*.d)

include Makefile.libc
build/user/libctest.elf: user/libctest.c build/user/libc.a | build
	$(CC) $(LCF) -static -nostdlib -Wl,-Ttext-segment=0x400000 -Wl,-z,max-page-size=0x1000 -Wl,--build-id=none $< build/user/libc.a -o $@
