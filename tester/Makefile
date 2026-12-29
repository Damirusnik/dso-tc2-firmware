CC = arm-none-eabi-gcc
CFLAGS = -mcpu=cortex-m3 -mthumb -Os -g -ffreestanding -Wall -Wextra -fexec-charset=CP1251 -Ibuild
all: build/tester.bin
build/font.h: font.py
	mkdir -p build && python3 font.py > $@
build/tester.elf: main.c measure.c hw.h ram.ld build/font.h
	$(CC) $(CFLAGS) -nostdlib -Wl,-T,ram.ld main.c measure.c -lgcc -o $@
	arm-none-eabi-size $@
build/tester.bin: build/tester.elf
	arm-none-eabi-objcopy -O binary $< $@
