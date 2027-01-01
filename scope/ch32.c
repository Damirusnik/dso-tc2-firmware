/* Trial of the scope screen on the original CH32F103C8T6 of the DSO-TC2: runs from SRAM over the frozen vendor firmware, see ch32.py.
 * The clock (crystal 8 MHz x10), the pins and the display are left as the vendor firmware set them; the flash is not used.
 * PA1 = scope input, PB0-15 = display data, PC13/14/15 = DCX/WRX/RDX, PA15 = CSX. The MM32 holds a key code on PA5, PA7, PA4.
 * No USB yet. Switching the device off brings the vendor firmware back. */
#include "ui.h"
typedef uint16_t u16; typedef uint32_t u32;
#define R(a) (*(volatile u32 *)(a))
#define RCC   0x40021000u
#define ADC   0x40012400u
#define DMA   0x40020000u
#define GPIOA 0x40010800u
#define GPIOB 0x40010C00u
#define GPIOC 0x40011000u
#define CYC   R(0xE0001004)

extern u32 _bss[], _bss_end[]; extern u16 _cap[], _cap_end[];
volatile struct { u32 magic, mhz, frames, key, keys, n, rate, err, frame_us, draw_us, freq, vpp, code; } S;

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

/* ---------- capture: ADC1 on PA1, conversions back to back, as fast as the vendor firmware drives it ---------- */
static const unsigned char cycles[8] = { 14, 20, 26, 41, 54, 68, 84, 252 };
static u32 capture(u32 us, struct sig *g)
{
    u32 n = _cap_end - _cap, code = 0, t0, t, clk = S.mhz / 2;       /* ADC clock; the fastest setting that holds 1.6 screens */
    while (code < 7 && n * cycles[code] / clk < us + us * 3 / 5) code++;
    S.code = code; S.err = 0;
    R(DMA + 8) = 0; R(ADC + 8) = 0; R(ADC) = 0; R(ADC + 4) = 0;
    R(ADC + 0x10) = code << 3; R(ADC + 0x2C) = 0; R(ADC + 0x34) = 1;
    R(ADC + 8) = 1; t0 = CYC; while (CYC - t0 < 2 * S.mhz);
    R(DMA + 4) = 0xF; R(DMA + 0x10) = ADC + 0x4C; R(DMA + 0x14) = (u32)_cap; R(DMA + 0x0C) = n;
    R(DMA + 8) = 3u << 12 | 1u << 10 | 1u << 8 | 1u << 7 | 1;
    R(ADC + 8) = 1 | 1u << 1 | 1u << 8 | 7u << 17 | 1u << 20;        /* on, continuous, DMA, software start */
    t0 = CYC; R(ADC + 8) |= 1u << 22;
    while (R(DMA + 0x0C) && CYC - t0 < 100000u * S.mhz);
    t = CYC - t0; R(ADC + 8) = 1;
    if (R(DMA + 0x0C)) S.err |= 1;
    if (R(DMA) & 8) S.err |= 2;
    R(DMA + 8) = 0;
    g->s = _cap; g->n = n; g->rate = (u32)((uint64_t)n * S.mhz * 1000000 / t); g->vref_mv = 3300;
    return t;
}

/* ---------- keys ---------- */
static u32 key_code(void) { u32 v = R(GPIOA + 8); return (v >> 5 & 1) << 2 | (v >> 7 & 1) << 1 | (v >> 4 & 1); }
static void keys(struct ui *u)
{
    static u32 held; u32 k = key_code(), t = CYC;
    if (k == held) return;
    while (CYC - t < 5000 * S.mhz) if (key_code() != k) return;      /* 5 ms steady */
    held = k; S.key = k;
    if (!k) return;
    S.keys++;
    if (k == 1) ui_key(u, u->sel ? '-' : '>');                       /* UP: larger value of the chosen item */
    if (k == 3) ui_key(u, u->sel ? '+' : '<');                       /* DOWN */
    if (k == 6) { ui_key(u, 'm'); if (u->sel == 2) ui_key(u, 'm'); } /* OK: time or volts; the trigger level is not adjustable yet */
    if (k == 4) ui_key(u, ' ');                                      /* TEST: run and stop */
    if (k == 2) ui_key(u, 'l');                                      /* MENU: layout */
}

static void run(void)
{
    struct ui u; struct sig g = { _cap, 0, 1, 3300 }; struct meas m;
    for (u32 *d = _bss; d < _bss_end;) *d++ = 0;
    R(0xE000EDFC) |= 1u << 24; CYC = 0; R(0xE0001000) |= 1;
    S.mhz = 8 * ((R(RCC + 4) >> 18 & 15) + 2); S.magic = 0x43483332;
    ui_defaults(&u); lcd_start();
    for (;;) {
        u32 t = CYC, d = 0;
        if (u.run || !g.n) { capture(ui_span_us(&u), &g); measure(&g, &m); S.n = g.n; S.rate = g.rate; S.freq = m.freq_hz; S.vpp = m.vpp_mv; }
        lcd_start();
        for (ui_top = 0; ui_top < HT; ui_top += STRIP) {
            u32 a = CYC; ui_draw(&u, &g, &m); d += CYC - a;
            const u16 *pal = palette;
            for (const unsigned char *p = fb, *e = fb + sizeof fb; p < e; p++) { u32 b = *p; wr(pal[b >> 4]); wr(pal[b & 15]); }
            keys(&u);
        }
        S.frames++; S.draw_us = d / S.mhz; S.frame_us = (CYC - t) / S.mhz;
    }
}
__attribute__((section(".entry"), naked, used)) void entry(void) { __asm volatile("cpsid i\nldr r0,=_stack\nmov sp,r0\nldr r0,=%c0\nbx r0\n.ltorg" :: "i"(run)); }
