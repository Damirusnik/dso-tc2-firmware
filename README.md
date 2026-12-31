# DSO-TC2: own firmware and hardware map

Work in progress on the FNIRSI DSO-TC2, a pocket oscilloscope and component tester. Unofficial, not
affiliated with FNIRSI.

**[Open the interactive board map](https://damirusnik.github.io/dso-tc2-firmware/hardware/)**

- [`hardware/`](hardware/) — interactive board map, KiCad schematic, board and 3D model, all measurements
- **[Finding: the trimmer `CT1` is not connected on our unit, one jumper fixes it](hardware/README.md#finding-the-trimmer-ct1-is-not-connected-one-jumper-fixes-it)**
  and raises the scope bandwidth at 2 V/div from about 250 to 350 kHz
- `tester/` — own program for the tester MCU, an MM32F103RET6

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

Code (`tester/`, `scope/` and the Python and HTML sources in `hardware/`): [MIT](LICENSE). Board map, photos and KiCad files in
`hardware/`: [CC BY-SA 4.0](hardware/LICENSE).
