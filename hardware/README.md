# DSO-TC2 hardware map

Reverse engineered board of the FNIRSI DSO-TC2 (oscilloscope and component tester): MM32F103RET6 for the
tester, buttons and power, CH32F103C8T6 for the scope and the display. Made from photos of both sides and
multimeter probing of **one unit** in December 2026. Unofficial, not affiliated with FNIRSI. Other board
revisions may differ.

**[Open the interactive map in the browser](https://damirusnik.github.io/dso-tc2-firmware/hardware/)**

<img src="3d-front.png" width="45%" alt="3D view, front"> <img src="3d-back.png" width="45%" alt="3D view, back">

## Finding: the trimmer `CT1` is not connected, one jumper fixes it

On our unit the ÷50 input divider, used from 0.5 V/div up, runs without its frequency compensation. The parts are on
the board (`C5`, trimmer `CT1`, `C9`), but the middle of that chain is not connected to the divider. So turning `CT1`
does nothing, and the scope loses bandwidth on these ranges.

    C201.2 ──┬── about 980 kΩ ──┬── 20 kΩ ── GND
             │                  K1.8 (tap, to the TL084 through the relay)
             │                  ┊  ← open on our unit
             └── C5 ─── CT1 ────┴── C9 ───── GND

**Fix:** a short insulated wire from the lower lead of `C9` to pin 8 of the relay `K1`, then adjust `CT1`.
Peak-to-peak reading of a 5 V square wave at 2 V/div, probe X1, AC, `C202` removed:

| | 50 kHz | 100 kHz | 200 kHz | 400 kHz | 800 kHz | 2 MHz |
|---|---|---|---|---|---|---|
| Before | 4.98 V | 5.00 V | 4.98 V | 3.98 V | 2.02–2.10 V | 0.76 V |
| **With the jumper** | 4.94 V | 4.90 V | 4.96 V | **4.38 V** | **2.88 V** | **1.18 V** |

That is about 350 kHz instead of 250 kHz, the same as on the ranges without the divider.

<img src="ct1-jumper.jpg" width="45%" alt="Jumper from the lower lead of C9 to relay pin 8">

**Check your unit first.** Power off, battery, USB and probe disconnected, measure between the lower lead of `C9` and `K1` pin 8:

- **Open:** same as ours, the jumper applies.
- **0 Ω:** already connected, you only need to adjust `CT1`.

After soldering, `K1` pin 8 must still read about 20 kΩ to GND and must not be shorted to pin 7. To adjust, feed a 10 kHz
square wave at 2 V/div and turn `CT1` until the tops are flat: spikes mean too much capacitance, rounded corners too little.

Tested on **one unit**, on the 2 V/div range only. We do not know whether it is a broken trace on our board or a layout
mistake in all of them. If you measure yours, please open an issue with the result. At your own risk.
Details: tests 27 to 31 in the map. "Before" was taken at 5 ms/div, "with the jumper" at 20 ms/div.

## What is here

| File | What it is |
|---|---|
| `index.html` | Interactive map: photos, parts, pins, traces, all measurements. To use it offline, open it in a browser; it needs `front.jpg` and `back.jpg` next to it |
| `schematic.pdf` | The schematic as PDF |
| `dso-tc2.kicad_pro` | KiCad 9 project: schematic (7 sheets), board, 3D view |
| `dso-tc2.pretty/`, `models/`, `dso-tc2.kicad_sym` | Own footprints, 3D models and symbols |
| `board.py` | The data behind everything: parts, pins, nets, traces, measurements |
| `build.py`, `schematic.py`, `models3d.py`, `template.html` | Generators |

Links into the map: `index.html#p=CH32.11` (pin), `#n=USB_SEL` (net), `#t=4.3` (measurement).

## How far to trust it

- Every net has a status in the map: checked on our unit, seen on a photo, taken from another map or a
  datasheet, guess, unknown.
- **An open pin means "not traced yet", not "not connected".** Most small parts are still untraced, they are
  on a schematic sheet of their own.
- 47 connections are known, but their copper is not fully visible on the photos. On the board they are left
  as ratsnest lines instead of invented traces.
- Names from 201 up (`R201`, `C202`, `Q201`) and names such as `SW1` or `J_SCOPE` are ours. KiCad adds a `1`
  to names without a number (`J_SCOPE` is `J_SCOPE1` there).
- Diode polarity and transistor pinouts were not checked. The shape of the ground pour is a guess. Part
  heights in 3D are by eye.
- **Not for manufacturing.** The design rule check reports about 270 items, including two overlaps, because
  positions come from photos.

## Scope input in short

Connector → `C201` with the AC/DC switch across it → about 510 kΩ → follower (TL084 amp 2) → range ladder and
CD4051 → gain 6.8 (TL084 amp 3) → `R7` 100 Ω with `C202` → PA0 and PA1 of the CH32.

The −4.8 V supply lets the ADC node go below ground: −0.64 V was measured with an overloaded input. A
replacement MCU without 5 V tolerant ADC pins needs a clamp there.

### Bandwidth

Measured 2026-12-30 and 2026-12-31 on one device with a square wave from an Arduino Nano. The numbers are the peak-to-peak
reading of the stock firmware, relative to 50 kHz.

| Signal path | 200 kHz | 400 kHz | 800 kHz | 2 MHz |
|---|---|---|---|---|
| Straight into TL084 pin 5, 200 mV/div | 100 % | 90 % | 59 % | 21 % |
| Through the probe (X1), 200 mV/div | 99 % | 86 % | 57 % | 20 % |
| Through the probe (X1), 2 V/div, stock | 100 % | 80 % | 42 % | 15 % |
| Through the probe (X1), 2 V/div, with the `CT1` jumper | 100 % | 89 % | 58 % | 24 % |

- **The TL084 is the main limit**, about 350 kHz (single-pole fit).
- **The ÷50 divider**, used from 0.5 V/div up, takes some more on the stock board: about 250 kHz in total.
  Its compensation is not connected, see the finding above. With the jumper the loss is gone.
- The probe and the direct input lose almost nothing.
- Not the limit: `C202` (removed, no change at 400 and 800 kHz).
  All rows were taken with `C202` removed.

Not known yet: capacitance of `C202`, the job of TL084 amp 4, the pins of the display connector, what sits on
the UART lines between the two MCUs.

## Rebuild

Needs KiCad 9 with its Python module, Pillow, and FreeCAD for the 3D models (`FREECAD_USR` = its `usr` folder).

    python3 build.py                    # map, schematic, board, models
    python3 build.py --single map.html  # one self-contained HTML file, handy on a phone

The build stops if the netlist of the schematic differs from `board.py`.

## Credits

Marked "from the nor24o map": [nor24o/DSO-TC2-Custom-ROM](https://github.com/nor24o/DSO-TC2-Custom-ROM).
Standard footprints come from the KiCad libraries.

## License

Map, photos, KiCad files and 3D models: [CC BY-SA 4.0](LICENSE). The generators (`*.py`, `template.html`): [MIT](../LICENSE).
