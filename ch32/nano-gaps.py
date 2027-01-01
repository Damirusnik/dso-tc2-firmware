#!/usr/bin/env python3
"""Look for lost samples in `pc.py stream`: an Arduino Nano on /dev/ttyUSB0 (sketch as for nano-sweep.py) makes 1 kHz on D9,
the distance between all rising edges must stay the same. About 45 s. Needs pyserial and numpy."""
import time
import serial, numpy as np, pc
def edges(v, r):
    lo, hi = np.percentile(v, 5), np.percentile(v, 95); mid = (lo + hi) / 2; out, armed = [], False
    below, above = v < mid - (hi - lo) * .25, v > mid + (hi - lo) * .25; state = np.where(above, 1, np.where(below, -1, 0)); idx = np.flatnonzero(state); s = state[idx]
    up = np.flatnonzero((s[1:] == 1) & (s[:-1] == -1)); e = []
    for k in up:
        a, b = idx[k], idx[k + 1]; w = v[a:b + 1].astype(float); j = np.flatnonzero((w[1:] >= mid) & (w[:-1] < mid))[0]; e.append(a + j + (mid - w[j]) / (w[j + 1] - w[j]))
    return np.array(e), hi - lo
n = serial.Serial("/dev/ttyUSB0", 9600, timeout=1); time.sleep(2.5); n.reset_input_buffer(); n.write(b"7999\n"); print("Nano 1 kHz:", n.read(1)); time.sleep(.3)
s = pc.connect(5)
for sec, ksps, bits in ((10, 143, 16), (10, 220, 16), (10, 347, 8), (2, 265, 16), (2, 429, 8), (2, 530, 8)):
    t = time.time(); r, err, d = pc.stream(s, sec, ksps, bits)[:3]; dt = time.time() - t; v = np.frombuffer(d, "<u2" if bits == 16 else "u1")
    if len(v) < r / 20: print(f"{r/1000:6.1f} kS/s {bits:2} bit: stopped after {len(v)} samples, err {err}"); continue
    e, sw = edges(v, r); p = np.diff(e); med = np.median(p)
    print(f"{r/1000:6.1f} kS/s {bits:2} bit: {len(v)} samples in {dt:.2f} s, err {err}, {len(d)/dt/1000:.0f} KB/s; {len(p)} periods, median {med:.3f} = {r/med:.2f} Hz, off by more than 1 sample: {(abs(p-med)>1).sum()}, largest deviation {abs(p-med).max():.2f}, swing {sw}", flush=True)
n.write(b"159\n"); n.read(1)
