/* Trial of the scope on the original CH32F103C8T6 of the DSO-TC2: runs from SRAM over the frozen vendor firmware, see ch32.py.
 * The pins and the display are left as the vendor firmware set them; the clock goes from 80 to 72 MHz, USB needs that. The flash is not
 * used. PA1 = scope input, PB0-15 = display data, PC13/14/15 = DCX/WRX/RDX, PA15 = CSX. The MM32 holds a key code on PA5, PA7, PA4.
 * Commands over USB, one per line, as on the N32 (pc.py): i = info, s [keys] = screen, c = last capture, p <bytes> = test pattern.
 * New: w <samp> <div> <bits> <blocks> = samples without a gap, blocks of 64 bytes, 16 or 8 bits each; TEST or any byte from the computer
 * ends it. struct hdr 'w' comes first, struct hdr 'e' last: n = blocks sent, err 1 = the computer was too slow, 2 = stopped.
 * Switching the device off brings the vendor firmware back. */
#include "ui.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
#define R(a) (*(volatile u32 *)(a))
#define RCC   0x40021000u
#define ADC   0x40012400u
#define DMA   0x40020000u
#define GPIOA 0x40010800u
#define GPIOB 0x40010C00u
#define GPIOC 0x40011000u
#define EXTEN 0x40023800u                 /* bit 1 = built-in 1.5 kOhm pull-up on D+ */
#define CYC   R(0xE0001004)
#define MHZ   72u

extern u32 _bss[], _bss_end[]; extern u16 _cap[], _cap_end[];
volatile struct {                         /* read by ch32.py, same order as NAMES there */
    u32 magic, mhz, frames, key, keys, n, rate, err, frame_us, draw_us, freq, vpp, code;
    u32 resets, setups, stalls, sofs, usb_err, suspends, configured, dtr, rx, tx, tx_abort;
} S;
static u32 win_on;
static void sof(void) { S.sofs++; }
#include "usb.h"
static void attach(u32 on) { if (on) R(EXTEN) |= 2; else R(EXTEN) &= ~2u; }
static void delay_us(u32 us) { u32 t = CYC; while (CYC - t < us * MHZ); }

/* ---------- clock: crystal x9 = 72 MHz, USB = 72 / 1.5, APB1 = 36, ADC = 36 MHz ---------- */
static u32 wait_is(u32 a, u32 m, u32 v) { u32 w = 100000; while ((R(a) & m) != v && --w); return w; }
static u32 clock_init(void)
{
    R(RCC + 4) = (R(RCC + 4) & ~3u) | 1; if (!wait_is(RCC + 4, 0xC, 4)) return 0;      /* run from the crystal meanwhile */
    R(RCC) &= ~(1u << 24); if (!wait_is(RCC, 1u << 25, 0)) return 0;
    R(RCC + 4) = 0x001D0401; R(RCC) |= 1u << 24; if (!wait_is(RCC, 1u << 25, 1u << 25)) return 0;
    R(RCC + 4) = 0x001D0402; return wait_is(RCC + 4, 0xC, 8);
}

/* ---------- display ---------- */
static inline void wr(u32 v)
{
    R(GPIOB + 0x0C) = v; R(GPIOC + 0x10) = 1u << 30;
    __asm volatile("nop\nnop"); R(GPIOC + 0x10) = 1u << 14;          /* the display wants 15 ns low, 15 ns high, 66 ns in all */
}
static void cmd(u32 c) { R(GPIOC + 0x10) = 1u << 29; wr(c); R(GPIOC + 0x10) = 1u << 13; }
static void lcd_start(void)
{
    R(GPIOC + 0x10) = 1u << 14 | 1u << 15 | 1u << 13; R(GPIOA + 0x10) = 1u << 31;
    cmd(0x36); wr(0xA0); cmd(0x3A); wr(0x55);
    cmd(0x2A); wr(0); wr(0); wr(1); wr(0x3F); cmd(0x2B); wr(0); wr(0); wr(0); wr(0xEF); cmd(0x2C);
}

/* ---------- capture: ADC1 on PA1, conversions back to back; 36 MHz is far over the data sheet, the vendor firmware uses 40 ---------- */
static const u8 cycles[8] = { 14, 20, 26, 41, 54, 68, 84, 252 };
static void capture(u32 us, struct sig *g)
{
    u32 n = _cap_end - _cap, code = 0, t0, clk = MHZ / 2;             /* the fastest setting that holds 1.6 screens */
    while (code < 7 && n * cycles[code] / clk < us + us * 3 / 5) code++;
    u32 slow = n * cycles[code] / clk > 2000;
    S.code = code; S.err = 0;
    R(DMA + 8) = 0; R(ADC + 8) = 0; R(ADC) = 0; R(ADC + 4) = 0;
    R(ADC + 0x10) = code << 3; R(ADC + 0x2C) = 0; R(ADC + 0x34) = 1;
    R(ADC + 8) = 1; delay_us(2);
    R(DMA + 4) = 0xF; R(DMA + 0x10) = ADC + 0x4C; R(DMA + 0x14) = (u32)_cap; R(DMA + 0x0C) = n;
    R(DMA + 8) = 3u << 12 | 1u << 10 | 1u << 8 | 1u << 7 | 1;
    R(ADC + 8) = 1 | 1u << 1 | 1u << 8 | 7u << 17 | 1u << 20;        /* on, continuous, DMA, software start */
    t0 = CYC; R(ADC + 8) |= 1u << 22;
    while (R(DMA + 0x0C) && CYC - t0 < 100000u * MHZ) if (slow) usb_poll();
    R(ADC + 8) = 1;
    if (R(DMA + 0x0C)) S.err |= 1;
    if (R(DMA) & 8) S.err |= 2;
    R(DMA + 8) = 0;
    g->s = _cap; g->n = n; g->rate = clk * 1000000 / cycles[code]; g->vref_mv = 3300;
}

/* ---------- keys ---------- */
static u32 key_code(void) { u32 v = R(GPIOA + 8); return (v >> 5 & 1) << 2 | (v >> 7 & 1) << 1 | (v >> 4 & 1); }
static void keys(struct ui *u)
{
    static u32 held; u32 k = key_code(), t = CYC;
    if (k == held) return;
    while (CYC - t < 5000 * MHZ) if (key_code() != k) return;      /* 5 ms steady */
    held = k; S.key = k;
    if (!k) return;
    S.keys++;
    if (k == 1) ui_key(u, u->sel ? '-' : '>');                       /* UP: larger value of the chosen item */
    if (k == 3) ui_key(u, u->sel ? '+' : '<');                       /* DOWN */
    if (k == 6) { ui_key(u, 'm'); if (u->sel == 2) ui_key(u, 'm'); } /* OK: time or volts; the trigger level is not adjustable yet */
    if (k == 4) ui_key(u, ' ');                                      /* TEST: run and stop */
    if (k == 2) ui_key(u, 'l');                                      /* MENU: layout */
}

/* ---------- commands ---------- */
struct hdr { char magic[4]; u32 n, cycles, err, samp, ch, core_khz; s32 ppm; };        /* "N32" is the name of the protocol, not of the chip */
static char out[200]; static u32 outn;
static void putn(const char *name, u32 v)
{
    char t[12]; u32 k = 0;
    while (*name && outn < sizeof out) out[outn++] = *name++;
    do t[k++] = '0' + v % 10; while (v /= 10);
    while (k && outn < sizeof out) out[outn++] = t[--k];
}
static u32 numarg(const char **p) { u32 v = 0; while (**p == ' ') ++*p; while (**p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0'; return v; }
static void stream(const char *p)
{
    const u32 N = (_cap_end - _cap) & ~63u;                           /* samples in the ring, a multiple of a block */
    u32 samp = numarg(&p) & 7, div = numarg(&p) & 3, bits = numarg(&p), total = numarg(&p), per = bits == 8 ? 64 : 32;
    struct hdr h = { { 'N', '3', '2', 'w' }, total, cycles[samp] * 2 * (div + 1), 0, samp, bits == 8 ? 8 : 16, MHZ * 1000, 0 };      /* cycles: core clocks per sample */
    if (!send(&h, sizeof h)) return;
    while (ep1_busy && S.configured) usb_poll();
    R(DMA + 8) = 0; R(ADC + 8) = 0; R(ADC) = 0; R(RCC + 4) = (R(RCC + 4) & ~(3u << 14)) | div << 14;
    R(ADC + 0x10) = samp << 3; R(ADC + 0x2C) = 0; R(ADC + 0x34) = 1; R(ADC + 8) = 1; delay_us(5);
    R(DMA + 4) = 0xF; R(DMA + 0x10) = ADC + 0x4C; R(DMA + 0x14) = (u32)_cap; R(DMA + 0x0C) = N;
    R(DMA + 8) = 3u << 12 | 1u << 10 | 1u << 8 | 1u << 7 | 1u << 5 | 1;                     /* in a circle */
    R(ADC + 8) = 1 | 1u << 1 | 1u << 8 | 7u << 17 | 1u << 20; R(ADC + 8) |= 1u << 22;
    u32 rd = 0, have = 0, pos = 0, sent = 0, err = 0, last = CYC, ep = bus_epoch, rx = S.rx, lap = N * h.cycles;
    while (sent < total) {
        u32 now = CYC, q = (N - R(DMA + 0x0C)) % N; have += (q + N - pos) % N; pos = q;
        if (now - last > lap - lap / 8 || have > N - 8) { err = 1; break; }                  /* the ring has run over the unread part */
        last = now;
        usb_poll();
        if (!S.configured || ep != bus_epoch) { err = 4; break; }
        if (S.rx != rx || key_code() == 4) { err = 2; break; }
        if (ep1_busy || have < per) continue;
        const u16 *s = _cap + rd;
        if (per == 32) for (u32 i = 0; i < 64; i += 2) PM(E1T + i) = *s++;
        else for (u32 i = 0; i < 64; i += 2, s += 2) PM(E1T + i) = s[0] >> 4 | (s[1] >> 4) << 8;
        PM(1 * 8 + 2) = 64; ep1_busy = 1; ep_tx(1, TX_VALID); S.tx += 64;
        rd = (rd + per) % N; have -= per; sent++;
    }
    R(ADC + 8) = 1; R(DMA + 8) = 0; R(RCC + 4) &= ~(3u << 14);
    linen = 0; line_ready = 0; h.magic[3] = 'e'; h.n = sent; h.err = err; if (err != 4) send(&h, sizeof h);
}
static u32 command(struct ui *u, const struct sig *g)                 /* 1 = the next picture goes to the computer too */
{
    struct hdr h = { { 'N', '3', '2', 'c' }, g->n, g->n * cycles[S.code] * 2, S.err, S.code, 2, MHZ * 1000, 0 };
    const char *p = line + 1;
    if (line[0] == 's') { for (; *p; p++) if (*p != ' ') ui_key(u, *p == '_' ? ' ' : *p); return 1; }
    if (line[0] == 'i') {
        outn = 0; putn("DSO-TC2 scope 0.1 ch32 ram crystal mhz=", S.mhz); putn(" resets=", S.resets); putn(" usberr=", S.usb_err); putn(" sofs=", S.sofs);
        putn(" frames=", S.frames); putn(" keys=", S.keys); putn(" nmax=", _cap_end - _cap); putn(" err=", S.err); out[outn++] = '\r'; out[outn++] = '\n'; send(out, outn);
    } else if (line[0] == 'w') { char a[sizeof line]; for (u32 i = 0; i < sizeof line; i++) a[i] = line[i]; line_ready = 0; linen = 0; stream(a + 1); }
    else if (line[0] == 'c') { if (send(&h, sizeof h)) send(_cap, h.n * 2); }
    else if (line[0] == 'p') {
        u32 n = 0, i = 0; u16 __attribute__((may_alias)) *b = (void *)fb;                          /* the strip buffer is free between two pictures */
        for (; *p; p++) if (*p >= '0' && *p <= '9') n = n * 10 + *p - '0';
        h.magic[3] = 'p'; h.n = n /= 2; if (!send(&h, sizeof h)) return 0;
        while (n) {
            u32 k = n < sizeof fb / 2 ? n : sizeof fb / 2; for (u32 j = 0; j < k; j++) b[j] = i++ * 40503u >> 3;
            n -= k; if (!(n ? send_part(b, k * 2, 0) : send(b, k * 2))) return 0;
        }
    }
    return 0;
}

static void run(void)
{
    struct ui u; struct sig g = { _cap, 0, 1, 3300 }; struct meas m;
    for (u32 *d = _bss; d < _bss_end;) *d++ = 0;
    R(0xE000EDFC) |= 1u << 24; CYC = 0; R(0xE0001000) |= 1;
    attach(0);
    if (clock_init()) S.mhz = MHZ;                                    /* stays 0 if the clock did not take: no USB then */
    S.magic = 0x43483332;
    R(RCC + 0x14) |= 1; R(RCC + 0x18) |= 1u << 9 | 7u << 2; R(RCC + 0x1C) |= 1u << 23;
    CTRL = 3; delay_us(10); CTRL = 1; delay_us(10); CTRL = 0; STS = 0; BTAB = 0; delay_us(100000);
    if (S.mhz) attach(1);
    ui_defaults(&u); lcd_start();
    for (;;) {
        u32 t = CYC, d = 0, remote = 0;
        usb_poll();
        if (line_ready) { u32 w = line[0] == 'w'; remote = command(&u, &g); line_ready = 0; linen = 0; if (w) g.n = 0; }
        if (u.run || !g.n) { capture(ui_span_us(&u), &g); measure(&g, &m); S.n = g.n; S.rate = g.rate; S.freq = m.freq_hz; S.vpp = m.vpp_mv; }
        if (remote) {
            struct hdr h = { { 'N', '3', '2', 's' }, (32 + W * HT / 2) / 2, S.draw_us * MHZ, S.err, 0, 0, MHZ * 1000, 0 };
            remote = send(&h, sizeof h) && send_part(palette, 32, 0);
        }
        lcd_start();
        for (ui_top = 0; ui_top < HT; ui_top += STRIP) {
            u32 a = CYC; ui_draw(&u, &g, &m); d += CYC - a;
            const u16 *pal = palette;
            for (const u8 *p = fb, *e = fb + sizeof fb; p < e; p++) { u32 b = *p; wr(pal[b >> 4]); wr(pal[b & 15]); }
            keys(&u); usb_poll();
            if (remote) remote = ui_top + STRIP < HT ? send_part(fb, sizeof fb, 0) : send(fb, sizeof fb);
        }
        S.frames++; S.draw_us = d / MHZ; S.frame_us = (CYC - t) / MHZ;
    }
}
__attribute__((section(".entry"), naked, used)) void entry(void) { __asm volatile("cpsid i\nldr r0,=_stack\nmov sp,r0\nldr r0,=%c0\nbx r0\n.ltorg" :: "i"(run)); }
