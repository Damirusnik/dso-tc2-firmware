CC = arm-none-eabi-gcc
CFLAGS = -mcpu=cortex-m4 -mthumb -O2 -g -ffreestanding -Wall -Wextra -fexec-charset=CP1251 -Ibuild
CH32 = $(subst -mcpu=cortex-m4,-mcpu=cortex-m3,$(CFLAGS)) -Os -DSTRIP=16 -DHSHIFT=2
all: build/flash.bin build/ram.bin build/ch32ram.bin test
build/font.h: font.py
	mkdir -p build && python3 font.py > $@
build/%.elf: main.c usb.h ui.c ui.h %.ld build/font.h
	$(CC) $(CFLAGS) -nostdlib -Wl,-T,$*.ld main.c ui.c -lgcc -o $@
	arm-none-eabi-size $@
build/ch32ram.elf: ch32.c usb.h ui.c ui.h ch32ram.ld build/font.h
	$(CC) $(CH32) -nostdlib -Wl,-T,ch32ram.ld ch32.c ui.c -lgcc -o $@
	arm-none-eabi-size $@
build/%.bin: build/%.elf
	arm-none-eabi-objcopy -O binary $< $@
build/host: host.c ui.c ui.h build/font.h
	gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fexec-charset=CP1251 -Ibuild host.c ui.c -lm -o $@
build/host16: host.c ui.c ui.h build/font.h
	gcc -O1 -g -Wall -Wextra -fsanitize=address,undefined -fexec-charset=CP1251 -Ibuild -DSTRIP=16 -DHSHIFT=2 host.c ui.c -lm -o $@
build/hostS: host.c ui.c ui.h build/font.h
	gcc -O1 -g -fexec-charset=CP1251 -Ibuild -DSTRIP=16 host.c ui.c -lm -o $@
# the strips must give exactly the picture that the whole screen gives
test: build/host build/host16 build/hostS
	./build/host --selftest
	./build/host16 --selftest
	for k in "" l ll "mb" "lm>>" "llmm+-<"; do for h in host hostS; do ./build/$$h build/$$h.565 "$$k" sample-50khz.u16 3600000 3300 > /dev/null || exit 1; done; cmp build/host.565 build/hostS.565 || exit 1; done
.SECONDARY:
