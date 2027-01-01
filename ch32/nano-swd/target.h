/* model of the chip's SWD port on the level of the two lines, with 20 KB RAM; commands come from stdin */
#include <stdio.h>
#include <stdlib.h>
static int ck = 1, hd = 1, td = 1;                                  /* clock, line released by the probe, line released by the chip */
static u32 per, mem[5120], dbg[4], tar, csw, sel, rdbuf, ctrl; static int n1, st, pos, req, sticky, wait_n, ready; static u32 sh, regs[32];
static u32 *cell(u32 a) { static u32 aircr, nvic[64]; if (a == 0xE000ED0C) return &aircr; if (a >= 0xE000E180 && a < 0xE000E280 + 8) return &nvic[(a - 0xE000E180) / 4 % 64]; if (a >= 0x20000000 && a < 0x20005000) return &mem[(a - 0x20000000) / 4]; if (a >= 0x40000000 && a < 0x40030000) return &per; if (a >= 0xE000EDF0 && a < 0xE000EE00) return &dbg[(a - 0xE000EDF0) / 4]; return 0; }
static u32 apread(void) {
    u32 *c = cell(tar), v = c ? *c : 0;
    if (tar == 0xE000ED00) { v = 0x411FC231; c = &v; } if (tar == 0xE0042000) { v = 0x20036410; c = &v; } if (!c) sticky = 1; if (tar == 0xE000EDF0) v = (v & 0xFFFF) | 1u << 16 | (dbg[0] & 2) << 16;
    if (csw & 0x10) tar = (tar & ~1023u) | ((tar + (1 << (csw & 3))) & 1023);
    return v;
}
static void apwrite(u32 v) { u32 *c = cell(tar); if (!c) sticky = 1; else if ((csw & 3) == 0) { u32 m = 255u << 8 * (tar & 3); *c = (*c & ~m) | (v & m); } else *c = v;
    if (tar == 0xE000EDF4) { if (v >> 16) regs[v & 31 ? v & 31 : 0] = dbg[2]; else dbg[2] = regs[v & 31]; }
    if (csw & 0x10) tar = (tar & ~1023u) | ((tar + (1 << (csw & 3))) & 1023); }
static u32 doread(int q) { int a = q & 12; if (!(q & 1)) return a == 0 ? 0x1BA01477 : a == 4 ? ctrl | (ctrl & 0x50000000) << 1 | sticky << 5 : a == 12 ? rdbuf : 0;
    u32 o = rdbuf; rdbuf = a == 12 ? apread() : a == 4 ? tar : a == 0 ? csw : 0; return o; }
static void dowrite(int q, u32 v) { int a = q & 12; if (!(q & 1)) { if (a == 0 && v & 4) sticky = 0; if (a == 4) ctrl = v; if (a == 8) sel = v; } else if (a == 0) csw = v; else if (a == 4) tar = v; else if (a == 12) apwrite(v); }
static u32 hist;
static void rise(void) {                                            /* the chip looks at the line and changes its own output here */
    int b = hd & td; n1 = b && hd ? n1 + 1 : 0; hist = hist >> 1 | (u32)b << 31;
    if (n1 >= 50) { st = 1; pos = 0; td = 1; ready |= hist == 0xFFFFFFFF; if (n1 > 50) return; }
    if (!ready) return;
    switch (st) {
    case 1: if (!b) st = 2; break;                                  /* after the reset: wait for a zero */
    case 2: if (b) { st = 3; pos = 1; req = 1; } break;
    case 3: req |= b << pos; if (++pos == 8) { int q = req >> 1 & 15; if ((req >> 5 & 1) != __builtin_parity(q) || req >> 6 != 2) { st = 0; break; }
            req = q; st = 4; pos = 0; sh = sticky && !(q == 2 || q == 6 || q == 0) ? 4 : q & 1 && ++wait_n % 7 == 0 ? 2 : 1; } break;
    case 4: if (pos < 3) td = sh >> pos & 1; if (pos++ == 3) { td = 1; if (sh != 1) { st = 7; break; } if (req & 2) { sh = doread(req); st = 5; pos = 1; td = sh & 1; } else { st = 6; pos = -1; sh = 0; } } break;
    case 5: if (pos < 32) td = sh >> pos & 1; else if (pos == 32) td = __builtin_parity(sh); else { td = 1; st = 7; } pos++; break;
    case 7: st = 2; break;                                          /* turnaround: the line is not looked at */
    case 6: if (pos >= 0 && pos < 32) sh |= (u32)b << pos; if (pos == 32) { if (b != __builtin_parity(sh)) { fprintf(stderr, "parity\n"); exit(1); } dowrite(req, sh); st = 2; } pos++; break;
    }
}
#define CK_LOW() (ck = 0)
#define CK_HIGH() do { if (!ck) { ck = 1; rise(); } } while (0)
#define D_LOW() (hd = 0)
#define D_HIGH() (hd = 1)
#define D_IN() (hd & td)
#define HALF()
static void start(void) { setvbuf(stdout, 0, _IONBF, 0); setvbuf(stdin, 0, _IONBF, 0); }
static u8 get(void) { int c = getchar(); if (c == EOF) exit(0); return c; }
static void put(u8 c) { putchar(c); }
