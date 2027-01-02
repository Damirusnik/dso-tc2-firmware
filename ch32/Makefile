CC = arm-none-eabi-gcc
CFLAGS = -mcpu=cortex-m3 -mthumb -Os -g -ffreestanding -ffunction-sections -fdata-sections -Wall -Wextra -Wno-misleading-indentation -fexec-charset=CP1251 -Ibuild -DSTRIP=16 $(if $(BARS),-DBARS=$(BARS))
SRC = main.c ui.c tester.c
# language of the trials in RAM, which have room for one only: make L=de, make L=ru. The flash build has all three
L = en
TXT = -DTXT=$(or $(if $(filter en,$(L)),0),$(if $(filter de,$(L)),1),$(if $(filter ru,$(L)),2),$(error L is en, de or ru))
DEP = $(SRC) usb.h scpi.h ui.h tester.h build/font.h Makefile
HOSTCC = gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -fsanitize=address,undefined -fexec-charset=CP1251 -Ibuild
all: build/flash.bin build/ram1.bin build/ram2.bin build/ram4.bin build/ram8.bin build/ram16.bin test
build/font.h: font.py ui.c main.c
	mkdir -p build && python3 font.py ui.c main.c > $@
# changes only when the language does
build/lang: FORCE
	@mkdir -p build; echo $(TXT) | cmp -s - $@ || echo $(TXT) > $@
FORCE:
# the trial for RAM: only the letters it shows
build/f%/font.h: font.py ui.c ui.h main.c build/lang
	mkdir -p build/f$* && for f in ui main; do sed '/ui.h/!s/^#include.*//' $$f.c | gcc -E -P -I. $(TXT) -DPART=$* -DNAME='""' - > build/f$*/$$f.i; done && python3 font.py build/f$*/ui.i build/f$*/main.i > $@
build/flash.elf: $(DEP) flash.ld
	$(CC) $(CFLAGS) -DFLASH -DNAME='"0.2 ch32 flash"' -nostdlib -Wl,--gc-sections,-T,flash.ld $(SRC) -lgcc -o $@
	arm-none-eabi-size $@
comma := ,
build/ram%.elf: $(DEP) build/f%/font.h ram.ld
	$(CC) $(subst -Ibuild,-Ibuild/f$*,$(CFLAGS)) -flto -fwhole-program -USTRIP -DSTRIP=8 -DHSHIFT=3 $(if $(filter 2,$*),-fno-tree-loop-im -DLEAN=1) $(TXT) -DPART=$* -DNAME='"0.2 ch32 ram$*"' -nostdlib -Wl,--gc-sections$(if $(filter 2 4,$*),$(comma)--defsym=_reserve=832),-T,ram.ld $(SRC) -lgcc -o $@
	arm-none-eabi-size $@
build/%.bin: build/%.elf
	arm-none-eabi-objcopy -O binary $< $@
build/host: host.c ui.c ui.h build/font.h
	$(HOSTCC) host.c ui.c -lm -o $@
build/sim: sim.c sim.h $(DEP)
	gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -Wno-implicit-fallthrough -Wno-int-to-pointer-cast -no-pie -fno-pie -fsanitize=undefined -fno-sanitize-recover=undefined -fexec-charset=CP1251 -Ibuild -DSTRIP=16 sim.c ui.c tester.c -lm -o $@
# the trials for RAM in the same model, with the buffer that the real program has left
build/sim%: build/ram%.elf sim.c sim.h $(DEP)
	gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -Wno-implicit-fallthrough -Wno-int-to-pointer-cast -Wno-unused -no-pie -fno-pie -fsanitize=undefined -fno-sanitize-recover=undefined -fexec-charset=CP1251 -Ibuild -DSTRIP=8 -DHSHIFT=3 $(TXT) -DPART=$* -DNAME='"0.2 ch32 ram$* sim"' -DSIMCAP=`python3 ch32.py --samples $*` sim.c ui.c tester.c -lm -o $@
# the same with each arrangement of the two bars, for mock.py
build/host%: host.c ui.c ui.h build/font.h
	$(HOSTCC) -UBARS -DBARS=$* host.c ui.c -lm -o $@
build/mock%: sim.c sim.h $(DEP)
	gcc -O1 -g -Wall -Wextra -Wno-misleading-indentation -Wno-implicit-fallthrough -Wno-int-to-pointer-cast -no-pie -fno-pie -fexec-charset=CP1251 -Ibuild -DSTRIP=16 -DBARS=$* sim.c ui.c tester.c -lm -o $@
build/page: page.c tester.c tester.h
	$(HOSTCC) page.c tester.c -o $@
test: t-host t-sim t-sim1 t-sim2 t-sim4 t-sim8 t-sim16 t-pc t-app t-ch32
t-host: build/host build/page
	./build/host --selftest
t-sim1 t-sim2 t-sim4 t-sim8 t-sim16: t-sim%: build/sim%
	./build/sim$* --test
t-sim: build/sim
	./build/sim --test
t-pc:
	python3 pc.py --selftest
t-app:
	for l in en de ru; do python3 app.py --lang $$l --selftest || exit 1; done
t-ch32: build/ram1.bin build/ram2.bin build/ram4.bin build/ram8.bin build/ram16.bin nano-swd/build/sim
	python3 -B nano-swd/nano.py --sim nano-swd/build/sim
	python3 ch32.py --selftest
# Arduino Nano as a probe; avr-gcc is needed only for this
nano: nano-swd/build/nano.hex
nano-swd/build/nano.hex: nano-swd/nano_swd.c
	mkdir -p nano-swd/build && avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -Wall -o nano-swd/build/nano.elf $< && avr-objcopy -O ihex nano-swd/build/nano.elf $@ && avr-size nano-swd/build/nano.elf
nano-swd/build/sim: nano-swd/nano_swd.c nano-swd/target.h
	mkdir -p nano-swd/build && gcc -DSIM -O1 -g -Wall -Wno-misleading-indentation -fsanitize=address,undefined -o $@ $<
.PHONY: nano all test t-host t-sim t-sim1 t-sim2 t-sim4 t-sim8 t-sim16 t-pc t-app t-ch32
.SECONDARY:
