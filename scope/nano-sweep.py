#!/usr/bin/env python3
"""Check the frequency reading: an Arduino Nano on /dev/ttyUSB0 makes square waves on D9, the scope firmware captures them.
  python3 nano-sweep.py OUT.png [NANO_PORT]
The Nano takes "<ocr>\\n" at 9600 baud and answers K; f = 16 MHz / (2 * (ocr + 1)). The numbers come from ui.c on the computer
(build/host, run make first), the pictures from the chip. Needs pyserial and Pillow. Close `pc.py live` first."""
import re, statistics as st, subprocess, sys, tempfile, time
from pathlib import Path
import serial
from PIL import Image
import pc

if len(sys.argv) not in (2, 3): sys.exit(__doc__)
HOST = Path(__file__).parent / "build/host"
n = serial.Serial(sys.argv[2] if len(sys.argv) > 2 else "/dev/ttyUSB0", 9600, timeout=1); time.sleep(2.5); n.reset_input_buffer()   # opening resets the Nano
s = pc.connect(5); sheet = Image.new("RGB", (1500, 760))
with tempfile.TemporaryDirectory() as d:
    for i, (k, ocr, keys) in enumerate(((50, 159, ""), (100, 79, ""), (200, 39, "<"), (400, 19, ""), (800, 9, ""), (2000, 3, ""))):
        n.write(b"%d\n" % ocr)
        if n.read(1) != b"K": sys.exit("the Nano does not answer")
        time.sleep(.3); fr, vp, err = [], [], 0
        for _ in range(12):
            f, b = pc.block(s, "c 4096 1 2", b"c"); err += f[3]; Path(d, "c.u16").write_bytes(b)
            o = subprocess.run([HOST, d + "/c.565", "", d + "/c.u16", str(int(f[1] * f[6] * 1000 / f[2])), "3300"], capture_output=True, text=True).stdout
            m = re.match(r"(\d+) Hz, (\d+) mV", o); fr.append(int(m[1]) / 1000); vp.append(int(m[2]))
        print(f"{k:5} kHz: median {st.median(fr):.2f}, {min(fr):.2f} to {max(fr):.2f}, within 1 %: {sum(abs(x / k - 1) < .01 for x in fr)}/12, "
              f"swing at the ADC {st.median(vp):.0f} mV, capture errors {err}", flush=True)
        sheet.paste(pc.frame(s, keys)[1].resize((490, 368)), (i % 3 * 500, i // 3 * 380))
pc.frame(s, ">"); n.write(b"159\n"); n.read(1); sheet.save(sys.argv[1])
