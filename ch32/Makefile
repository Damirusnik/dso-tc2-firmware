CC = arm-none-eabi-gcc
CFLAGS = -mcpu=cortex-m3 -mthumb -Os -g -ffreestanding -ffunction-sections -fdata-sections -Wall -Wextra -Wno-misleading-indentation -fexec-charset=CP1251 -Ibuild -DSTRIP=16
SRC = main.c ui.c tester.c
DEP = $(SRC) usb.h ui.h tester.h build/font.h Makefile
HOSTCC = gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -fsanitize=address,undefined -fexec-charset=CP1251 -Ibuild
all: build/flash.bin build/ram1.bin build/ram2.bin build/ram4.bin test
build/font.h: font.py ui.c main.c
	mkdir -p build && python3 font.py ui.c main.c > $@
# the trial for RAM: only the letters it shows
build/f%/font.h: font.py ui.c main.c
	mkdir -p build/f$* && for f in ui main; do sed 's/^#include.*//' $$f.c | gcc -E -P -DPART=$* -DNAME='""' - > build/f$*/$$f.i; done && python3 font.py build/f$*/ui.i build/f$*/main.i > $@
build/flash.elf: $(DEP) flash.ld
	$(CC) $(CFLAGS) -DFLASH -DNAME='"0.2 ch32 flash"' -nostdlib -Wl,--gc-sections,-T,flash.ld $(SRC) -lgcc -o $@
	arm-none-eabi-size $@
build/ram%.elf: $(DEP) build/f%/font.h ram.ld
	$(CC) $(subst -Ibuild,-Ibuild/f$*,$(CFLAGS)) -flto -fwhole-program -USTRIP -DSTRIP=8 -DHSHIFT=3 -DPART=$* -DNAME='"0.2 ch32 ram$*"' -nostdlib -Wl,--gc-sections,-T,ram.ld $(SRC) -lgcc -o $@
	arm-none-eabi-size $@
build/%.bin: build/%.elf
	arm-none-eabi-objcopy -O binary $< $@
build/host: host.c ui.c ui.h build/font.h
	$(HOSTCC) host.c ui.c -lm -o $@
build/sim: sim.c sim.h $(DEP)
	gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -Wno-implicit-fallthrough -Wno-int-to-pointer-cast -no-pie -fno-pie -fsanitize=undefined -fexec-charset=CP1251 -Ibuild -DSTRIP=16 sim.c ui.c tester.c -lm -o $@
test: build/host build/sim build/ram1.bin build/ram2.bin build/ram4.bin
	./build/host --selftest
	./build/sim --test
	python3 pc.py --selftest
	python3 ch32.py --selftest
.SECONDARY:
