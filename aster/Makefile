CC      = gcc
CFLAGS  = -m32 -ffreestanding -fno-pie -fno-stack-protector -fcf-protection=none \
          -fno-asynchronous-unwind-tables -O2 -Wall -Wextra -std=gnu11
LDFLAGS = -m elf_i386 -T linker.ld -nostdlib -z noexecstack

CSRC = $(wildcard *.c)
OBJS = boot.o isr.o $(CSRC:.c=.o)

all: aster.iso

%.o: %.asm
	nasm -f elf32 $< -o $@

%.o: %.c $(wildcard *.h)
	$(CC) $(CFLAGS) -c $< -o $@

aster.bin: $(OBJS) linker.ld
	ld $(LDFLAGS) $(OBJS) -o $@

aster.iso: aster.bin iso/boot/grub/grub.cfg
	cp aster.bin iso/boot/aster.bin
	grub-mkrescue -o $@ iso


run: aster.iso
	qemu-system-i386 -m 128M -rtc base=localtime \
	  -netdev user,id=n0,net=10.0.2.0/24,dhcpstart=10.0.2.15,dns=10.0.2.3 \
	  -device rtl8139,netdev=n0 \
	  -cdrom aster.iso


run-https: aster.iso
	qemu-system-i386 -m 128M -rtc base=localtime \
	  -netdev user,id=n0,net=10.0.2.0/24,dhcpstart=10.0.2.15,dns=10.0.2.3,\
hostfwd=tcp:127.0.0.1:18888-10.0.2.15:8888,guestfwd=tcp:10.0.2.100:8888-tcp:127.0.0.1:8888 \
	  -device rtl8139,netdev=n0 \
	  -cdrom aster.iso


proxy:
	python3 proxy.py

clean:
	rm -f *.o aster.bin aster.iso iso/boot/aster.bin

.PHONY: all run run-https proxy clean
