# DSO-TC2: own firmware and hardware map

Work in progress on the FNIRSI DSO-TC2, a pocket oscilloscope and component tester. Unofficial, not
affiliated with FNIRSI.

**[Open the interactive board map](https://damirusnik.github.io/dso-tc2-firmware/hardware/)**

- [`hardware/`](hardware/) — interactive board map, KiCad schematic, board and 3D model, all measurements
- **[Finding: the trimmer `CT1` is not connected on our unit, one jumper fixes it](hardware/README.md#finding-the-trimmer-ct1-is-not-connected-one-jumper-fixes-it)**
  and raises the scope bandwidth at 2 V/div from about 250 to 350 kHz
- `ch32/` — own firmware for the **stock** oscilloscope MCU, a CH32F103C8T6, and the program for the computer. Nothing to solder
- `android/` — app for a phone or tablet over USB
- `scope/` — the same for the N32G452CCL7, a faster replacement chip
- `tester/` — own program for the tester MCU, an MM32F103RET6

## ch32/

Oscilloscope and screens for the chip that is in every DSO-TC2. **Not a release:** on the device it runs only as trials in RAM, which are gone
after power-off, each with a part of the functions because 20 KB are too little for all. Checked that way on one unit: volts, zero calibration, autoset,
trigger modes, slow sweep, generator, menu, pages of the component tester, USB with the window on the computer, PulseView, recording without gaps
(265 kS/s with 16 bits or 529 kS/s with 8 bits). The phone app works with it too. **Not checked yet:** the flash build on a chip of its own.

**Flashing replaces the stock firmware for good.** The chip is read protected, lifting the protection erases it, and we know of no
copy. The flash build is meant for a separate CH32F103C8T6.

    make -C ch32                        # builds, and runs the tests and the simulator of the device
    python ch32/ch32.py check           # trial in RAM over ST-Link: 1 scope, 2 menu and tester, 4 trigger modes and slow sweep, 8 recording, 16 PulseView
    python ch32/ch32.py run 1           # with an Arduino Nano instead of the ST-Link: --nano /dev/ttyUSB0 run 1, see ch32/nano-swd/
    python ch32/app.py                  # window on the computer: signal, spectrum, tester, recording
    python ch32/pc.py --help            # the same from the command line
    ch32/build/sim --pty                # the simulator as a serial port, for the programs above: TC2_PORT=/dev/pts/N
    python ch32/mock.py                 # the screen alone with its keys, four arrangements of the bars (the firmware uses 4, BARS in ui.h)

Needs `arm-none-eabi-gcc`, gcc, Python with numpy, Pillow, pyserial and tkinter, and pyOCD for the trial. USB-A to C works everywhere we
tried; a USB-C to C cable works with our phone but not with our laptop, the reason is open.

**Languages: English, German, Russian.** The flash build has all three, the last item of the menu changes them and the choice is kept. The trials in RAM
have room for one: `make -C ch32 L=de`, `L=ru`, without it English. The windows on the computer follow the language of the system or `--lang en`, `de`, `ru`.
The three texts stand side by side in the code (`TEXT` in `ch32/ui.c`, `T` in `ch32/app.py`, `tr` in the app), so another language is one more column.
The pages of the component tester come from the MM32 and stay as they are. The translations are checked on the computer, **not yet on the device**.

Found on the way: the MM32 ignores 40 and 41 kHz, 39 and 41 % for the generator when they are sent the way the vendor firmware sends its commands,
because the end mark 0x38 turns up inside them. `mm32()` in `ch32/main.c` gets around it.

**PulseView, sigrok-cli.** The firmware also answers SCPI the way a Hameg HMO1002 does (`ch32/scpi.h`), so sigrok reads it without any program
of ours. In RAM this needs trial 16; the flash build has it beside everything else. In PulseView: Connect to Device, driver "Hameg HMO",
serial port. Time/div, volts/div, coupling and trigger edge can be set there. One click on Run is one picture (1200 points): the driver of sigrok
stops after each one. From the command line, ten pictures:

    sigrok-cli -d hameg-hmo:conn=/dev/ttyACM0 --config limit_samples=1000000 --frames 10 -C CH1 -O csv

## android/

Kotlin, Android 10 or newer, no permissions except access to the USB device. Shows signal, spectrum and tester pages, records without
gaps to WAV. English, German or Russian, as the phone is set; from Android 13 on also for this app alone. Checked on a Galaxy S21 (Android 15) with the trials 1, 2, 4 and 8: signal, spectrum, generator, all keys, autoset, zero calibration, trigger modes, slow sweep,
a page of the component tester, recordings at 132 and 529 kS/s. Build: put the path of the Android SDK into `android/local.properties`
(`sdk.dir=...`), then `./gradlew testDebugUnitTest assembleDebug` in `android/`. The phone has to be the USB host: a USB-C to C cable or an OTG adapter.

## tester/

Runs **only from RAM**: flash is never written, switching the device off brings the stock firmware back.
So far it starts, draws on the screen, reads the buttons and measures resistors on the test sockets.
Tested on one unit. The texts on the device screen are in Russian.

Needs `arm-none-eabi-gcc`, Python with Pillow and [pyOCD](https://pyocd.io), and a debug probe such as an
ST-Link on the SWD pads of the MM32 (see the map).

    make -C tester
    python tester/run_ram.py            # check and start
    python tester/run_ram.py --check    # only read the state
    python tester/run_ram.py --test 5   # five measurements from the computer, printed

The device has to be in tester mode with a finished result on the screen.

**Careful.** Do not erase the flash or change its read protection: the stock firmware would be lost, and we
know of no copy of it. PC4 of the MM32 switches on 28 V for the Zener test.

## scope/

Scope firmware for the N32G452CCL7, a pin-compatible replacement for the CH32F103C8T6. Version 0.1 is a bench version for a bare
N32 board: capture on PA1, trigger, measurements, USB serial port, the 320x240 screen drawn in memory. It is **not** for the DSO-TC2
itself yet: no display output, no buttons. It runs from flash on a bare N32 board (2026-12-31): 1 MB over USB without errors at 710 KB/s,
capture at 3.6 MS/s, one screen measured and drawn in 16 to 21 ms. The texts on the screen are in Russian.

After power-on the N32 ignores its own additions to the STM32F103 (PLL above x16, the ADC clock enable) until bit 0 of the PWR register
0x4000700C is set. It survives a reset but not a power cycle, so a program can seem fine under the debugger and fail on its own.

A software reset of the N32 also sets the pin reset flag, so it probably pulls NRST low. In the DSO-TC2 that line is shared with the
MM32 and switches the device off.

    make -C scope                       # builds for flash and for RAM, runs the tests on the computer
    python scope/n32.py --help          # loading over ST-Link; asks for a copy of the original flash first
    python scope/pc.py --help           # screen, captures and checks over USB

`sample-50khz.u16` is a real recording: a 50 kHz square wave through the analog input of the DSO-TC2.

## License

Code (`ch32/`, `android/`, `scope/`, `tester/` and the Python and HTML sources in `hardware/`): [MIT](LICENSE). Board map, photos and KiCad files in
`hardware/`: [CC BY-SA 4.0](hardware/LICENSE).
