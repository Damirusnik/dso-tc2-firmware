CC = arm-none-eabi-gcc
CFLAGS = -mcpu=cortex-m4 -mthumb -O2 -g -ffreestanding -Wall -Wextra -fexec-charset=CP1251 -Ibuild
all: build/flash.bin build/ram.bin test
build/font.h: font.py
	mkdir -p build && python3 font.py > $@
build/%.elf: main.c ui.c ui.h %.ld build/font.h
	$(CC) $(CFLAGS) -nostdlib -Wl,-T,$*.ld main.c ui.c -lgcc -o $@
	arm-none-eabi-size $@
build/%.bin: build/%.elf
	arm-none-eabi-objcopy -O binary $< $@
build/host: host.c ui.c ui.h build/font.h
	gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fexec-charset=CP1251 -Ibuild host.c ui.c -lm -o $@
test: build/host
	./build/host --selftest
.SECONDARY:
