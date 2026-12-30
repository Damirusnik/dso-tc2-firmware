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

## License

Code (`tester/` and the Python and HTML sources in `hardware/`): [MIT](LICENSE). Board map, photos and KiCad files in
`hardware/`: [CC BY-SA 4.0](hardware/LICENSE).
