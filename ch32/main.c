/* Own firmware for the original CH32F103C8T6 of the DSO-TC2: scope, pages of the component tester, generator, USB serial port.
 * Two builds from this file:
 *   flash.ld  for a separate CH32F103C8T6 that takes the place of the original one; starts by itself, sets up clock, pins and display.
 *   ram.ld    trial on the original chip over the frozen vendor firmware, see ch32.py; the flash is not used, power off ends it.
 *             Too small for everything at once: PART=1 scope with ranges, autoset, zero calibration; PART=2 menu and tester;
 *             PART=4 scope with trigger modes and roll; PART=8 scope and recording; PART=16 scope and SCPI (PulseView).
 * Pins: PA1 input; PB0-15 display data, PC13/14/15 DCX/WRX/RDX, PA15 CSX, PA8 display reset; PA9 commands to the MM32 (9600 baud);
 * PA6 is never driven: the MM32 holds the line low in the scope and lets it go in the tester. PA4, PA5, PA7 come from the MM32: a key code in the scope, SPI with the pages in the tester.
 * Commands over USB, one per line; most answers start with struct hdr. See pc.py.
 *   i            one text line                                  s [keys]   screen: palette, 320x240 dots of 4 bits
 *   d [keys]     struct info, then the samples (roll: two rows per column instead)     c   samples of the last capture
 *   t <seq>      last tester page if it is newer than <seq>      k <n>      press a key: 1 UP, 2 DOWN, 3 OK, 4 MENU, 5 TEST, +8 = long
 *   g <khz> <duty>   generator        o <0|1|2>  menu, scope, tester        z   zero calibration (input open)
 *   :... *...    SCPI, answers like a Hameg HMO1002: see scpi.h
 *   w <samp> <div> <bits> <blocks>   samples without a gap, TEST or any byte ends it       p <bytes>   test pattern */
#include "ui.h"
#include "tester.h"
#ifndef PART
#define PART 7
#endif
#define HAS_SCOPE  ((PART & 29) != 0)
#define HAS_AUTO   (PART & 1)
#define HAS_TESTER (PART >> 1 & 1)
#define HAS_SLOW   (PART >> 2 & 1)
#define HAS_STREAM (PART == 7 || PART == 8)     /* 7 = everything, 8 = trial in RAM: scope and recording */
#define HAS_SCPI   (PART == 7 || PART == 16)
#define HAS_OWN    (PART != 16)                /* keys of the device and the commands of pc.py: no room for them beside SCPI in RAM */
#if defined FLASH || PART == 2                 /* sets up clock, pins and display by itself and greets the MM32: works after a reset too */
#define COLD
#endif
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef int64_t s64;
#ifndef SIM
#define R(a) (*(volatile u32 *)(a))
#define HW(p) ((u32)(p))                  /* address for a DMA register */
#define BARRIER() __asm volatile("dsb")
#define NOP2() __asm volatile("nop\nnop")
#endif
#define RCC   0x40021000u
#define ADC   0x40012400u
#define DMA   0x40020000u
#define GPIOA 0x40010800u
#define GPIOB 0x40010C00u
#define GPIOC 0x40011000u
#define TIM3  0x40000400u
#define UART1 0x40013800u
#define SPI1  0x40013000u
#define EXTEN 0x40023800u                 /* bit 1 = built-in 1.5 kOhm pull-up on D+ */
#define FLASHR 0x40022000u
#define CYC   R(0xE0001004)
#define MHZ   72u

#ifndef SIM
extern u32 _bss[], _bss_end[]; extern u16 _cap[], _cap_end[];
#endif
volatile struct {                         /* read by ch32.py, same order as NAMES there */
    u32 magic, mhz, frames, key, keys, n, rate, err, frame_us, draw_us, freq, vpp, code, mode, pages, page_err, cmds;
    u32 resets, setups, stalls, sofs, usb_err, suspends, configured, dtr, rx, tx, tx_abort, lost;
} S;
#ifdef SIM
#include "sim.h"
#endif
static void delay_us(u32 us) { u32 t = CYC; while (CYC - t < us * MHZ); }
#ifndef SIM
#ifdef FLASH
#define VECTORS 0x08000000u
#else
#define VECTORS 0x20000000u
#endif
#include "usb.h"
static inline void usb_poll(void) { }     /* the interrupt does it; the simulator needs the calls */
#endif
static void attach(u32 on) { if (on) R(EXTEN) |= 2; else R(EXTEN) &= ~2u; }
static void wait_ms(u32 ms) { while (ms--) { u32 t = CYC; while (CYC - t < 1000 * MHZ) usb_poll(); } }

enum { M_MENU, M_SCOPE, M_TESTER, M_GEN, M_ZERO };
static struct ui u; static struct gen gen; static u16 zero[10]; static int mode, menu_sel, redraw, bat_mv;
static struct sig g; static struct meas m;
#define NCAP ((u32)(_cap_end - _cap))

/* ---------- clock: crystal x9 = 72 MHz, USB = 72 / 1.5, APB1 = 36, ADC = 36 MHz ---------- */
static u32 wait_is(u32 a, u32 mask, u32 v) { u32 w = 100000; while ((R(a) & mask) != v && --w); return w; }
static u32 clock_init(void)
{
#ifdef FLASH
    R(FLASHR) = (R(FLASHR) & ~7u) | 0x12;                             /* two wait states, prefetch */
#endif
#ifdef COLD
    R(RCC) |= 1u << 16; if (!wait_is(RCC, 1u << 17, 1u << 17)) return 0;
#endif
    R(RCC + 4) = (R(RCC + 4) & ~3u) | 1; if (!wait_is(RCC + 4, 0xC, 4)) return 0;      /* run from the crystal meanwhile */
    R(RCC) &= ~(1u << 24); if (!wait_is(RCC, 1u << 25, 0)) return 0;
    R(RCC + 4) = 0x001D0401; R(RCC) |= 1u << 24; if (!wait_is(RCC, 1u << 25, 1u << 25)) return 0;
    R(RCC + 4) = 0x001D0402; return wait_is(RCC + 4, 0xC, 8);
}
static void pin(u32 port, u32 n, u32 cfg) { u32 a = port + (n >> 3) * 4, s = (n & 7) * 4; R(a) = (R(a) & ~(15u << s)) | cfg << s; }
enum { ANALOG = 0, OUT2 = 2, OUT50 = 3, FLOAT = 4, PULL = 8, AF50 = 11 };

/* ---------- display ---------- */
static inline void wr(u32 v)
{
    R(GPIOB + 0x0C) = v; R(GPIOC + 0x10) = 1u << 30;
    NOP2(); R(GPIOC + 0x10) = 1u << 14;          /* the display wants 15 ns low, 15 ns high, 66 ns in all */
}
static void cmd(u32 c) { R(GPIOC + 0x10) = 1u << 29; wr(c); R(GPIOC + 0x10) = 1u << 13; }
void lcd_window(int x1, int y1, int x2, int y2)
{
    cmd(0x2A); wr(x1 >> 8); wr(x1 & 255); wr(x2 >> 8); wr(x2 & 255); cmd(0x2B); wr(0); wr(y1); wr(0); wr(y2); cmd(0x2C);
}
void lcd_dot(unsigned c) { wr(c); }
void lcd_fill(unsigned c, unsigned n) { while (n--) wr(c); }
static void lcd_start(void)
{
    R(GPIOC + 0x10) = 1u << 14 | 1u << 15 | 1u << 13; R(GPIOA + 0x10) = 1u << 31;
#ifdef COLD
    R(GPIOA + 0x10) = 1u << 24; delay_us(20); R(GPIOA + 0x10) = 1u << 8; delay_us(120000);           /* reset pulse on PA8 */
    cmd(0x11); delay_us(120000); cmd(0x20); cmd(0x13);
#endif
    cmd(0x36); wr(0xA0); cmd(0x3A); wr(0x55);
#ifdef COLD
    lcd_window(0, 0, W - 1, HT - 1); lcd_fill(0, W * HT); cmd(0x29);
#endif
}

/* ---------- commands to the MM32: each byte + 0x0F, sum, 0x38, five times; it never answers ---------- */
static u8 sent_range = 255, sent_ac = 255, sent_khz = 255, sent_duty = 255;
static void uart_put(u32 c) { u32 t = CYC; while (!(R(UART1) & 0x80) && CYC - t < 5000 * MHZ) usb_poll(); R(UART1 + 4) = c; }
/* The MM32 looks at one command in every 20 bytes, which one depends on all the bytes since power-on, and fails if more than one of them has the end mark
   0x38 inside: 40 and 41 kHz, 39 and 41 % never arrive the usual way. Such a one goes among four that repeat the range, in each of the five places once */
static int keys_poll(void);
static void mm32(u32 c, u32 v)
{
    int odd = v + 15 == 0x38 || c + v + 15 == 0x38;
    for (int i = 0; i < (odd ? 25 : 5); i++) { int a = odd && i % 5 != i / 5; u32 k = a ? 3 : c, w = a ? sent_range : v; uart_put(k + 15); uart_put(w + 15); uart_put(k + w + 15); uart_put(0x38); keys_poll(); }
    S.cmds++;
}
static void mm32_all(void)                /* as at power-on: ten times like the vendor firmware, the MM32 waits for it and takes the second one */
{
    u32 k = gen.khz, d = gen.duty; if (k == 41 || d == 41 || k + d + u.vd + u.ac == 41) k = 1, d = 50;      /* the end mark inside: these two follow as commands */
    for (int i = 0; i < 10; i++) { uart_put(k + 15); uart_put(d + 15); uart_put(u.vd + 15); uart_put(u.ac + 15); uart_put(k + d + u.vd + u.ac + 15); uart_put(0x38); }
    sent_range = u.vd; sent_ac = u.ac; sent_khz = k; sent_duty = d; S.cmds++;
}
/* sends what has changed; 1 = the input is settling, samples taken before are worth nothing */
static int mm32_update(void)
{
    int changed = 0;
    if (sent_range != u.vd) { mm32(3, sent_range = u.vd); changed = 1; }
    if (sent_ac != u.ac) { mm32(4, sent_ac = u.ac); changed = 2; }
    if (sent_khz != gen.khz) mm32(1, sent_khz = gen.khz);
    if (sent_duty != gen.duty) mm32(2, sent_duty = gen.duty);
    if (changed) wait_ms(changed == 2 ? 60 : 30);
    return changed;
}

/* ---------- settings: last 1 KB of the flash, records of 32 bytes one after the other ---------- */
union saved { struct { u16 magic; u8 tb, vd, layout, flags, mode, khz, duty, menu; u16 zero[10], sum; }; u16 h[16]; u32 w[8]; };
static void save_from(union saved *r)
{
    r->magic = 0x5443; r->tb = u.tb; r->vd = u.vd; r->layout = u.layout; r->flags = u.ac | u.x10 << 1 | u.fall << 2 | ui_lang << 3; r->mode = u.mode; r->khz = gen.khz; r->duty = gen.duty; r->menu = menu_sel;
    for (int i = 0; i < 10; i++) r->zero[i] = zero[i];
    u32 s = 0x55AA; for (u32 i = 0; i < 15; i++) s = (s << 1 ^ s >> 15 ^ r->h[i]) & 0xFFFF;
    r->sum = s;
}
static void load_to(const union saved *r)
{
    union saved t; struct ui d = u; struct gen e = gen;
#ifndef TXT
    int was = ui_lang; ui_lang = r->flags >> 3 & 3;
#endif
    u.tb = r->tb; u.vd = r->vd; u.layout = r->layout; u.ac = r->flags & 1; u.x10 = r->flags >> 1 & 1; u.fall = r->flags >> 2 & 1; u.mode = r->mode; gen.khz = r->khz; gen.duty = r->duty;
    menu_sel = r->menu; for (int i = 0; i < 10; i++) zero[i] = r->zero[i];
    save_from(&t); int ok = t.sum == r->sum && t.magic == r->magic && u.tb <= ui_tb_last() && u.vd < 10 && u.layout < LAYOUTS && u.mode < MODES && gen.khz >= 1 && gen.khz <= 80 && gen.duty <= 100 && menu_sel < MENU_ITEMS;
    for (int i = 0; i < 10; i++) ok &= zero[i] > ZERO - 200 && zero[i] < ZERO + 200;
#ifndef TXT
    ok &= ui_lang < LANGS; if (!ok) ui_lang = was;
#endif
    if (!ok) { u = d; gen = e; menu_sel = 0; for (int i = 0; i < 10; i++) zero[i] = ZERO; }
    if (u.mode == SINGLE) u.mode = AUTO;
}
#ifdef FLASH
#ifndef SIM
#define PAGE 0x0800FC00u
#endif
enum { RECS = 1024 / 32 };
static int last_rec(void) { int k = -1; for (int i = 0; i < RECS; i++) if (R(PAGE + 32 * i) != 0xFFFFFFFF) k = i; return k; }
static void load(void) { int k = last_rec(); if (k >= 0) { union saved r; for (int i = 0; i < 8; i++) r.w[i] = R(PAGE + 32 * k + 4 * i); load_to(&r); } }
static void flash_wait(void) { u32 w = 2000000; while (R(FLASHR + 0x0C) & 1 && --w); }
static void save(void)
{
    union saved r; int k = last_rec(); save_from(&r); u32 same = k >= 0;
    for (int i = 0; i < 8 && same; i++) same = R(PAGE + 32 * k + 4 * i) == r.w[i];
    if (same) return;
    R(FLASHR + 4) = 0x45670123; R(FLASHR + 4) = 0xCDEF89AB;
    if (++k >= RECS) { R(FLASHR + 0x10) = 2; R(FLASHR + 0x14) = PAGE; R(FLASHR + 0x10) = 0x42; flash_wait(); R(FLASHR + 0x10) = 0; k = 0; }       /* about 20 to 40 ms without USB */
    R(FLASHR + 0x10) = 1; for (int i = 0; i < 16; i++) { *(volatile u16 *)(uintptr_t)(PAGE + 32 * k + 2 * i) = r.h[i]; flash_wait(); }
    R(FLASHR + 0x10) = 0x80;
}
#else
static void load(void) { (void)load_to; }
static void save(void) { }
#endif

/* ---------- capture: ADC1 on PA1; conversions back to back at 36 MHz (far over the data sheet, the vendor firmware uses 40), or by TIM3 ---------- */
static const u8 cycles[8] = { 14, 20, 26, 41, 54, 68, 84, 252 };
static u32 adc_rate;
static void adc_stop(void) { R(ADC + 8) = 1; R(DMA + 8) = 0; R(TIM3) = 0; R(RCC + 4) &= ~(3u << 14); }
/* code 0..7: sampling time; ticks: 0 = back to back, else one sample per so many clocks of 72 MHz; div: ADC clock = 36 / (div + 1) MHz */
static void adc_start(u32 n, u32 code, u32 ticks, int circle, u32 div)
{
    R(DMA + 8) = 0; R(ADC + 8) = 0; R(ADC) = 0; R(TIM3) = 0; R(RCC + 4) = (R(RCC + 4) & ~(3u << 14)) | div << 14;
    R(ADC + 4) = 0; R(ADC + 0x10) = code << 3; R(ADC + 0x2C) = 0; R(ADC + 0x34) = 1; R(ADC + 8) = 1; delay_us(2);
    R(DMA + 4) = 0xF; R(DMA + 0x10) = ADC + 0x4C; R(DMA + 0x14) = HW(_cap); R(DMA + 0x0C) = n;
    R(DMA + 8) = 3u << 12 | 1u << 10 | 1u << 8 | 1u << 7 | (circle ? 1u << 5 : 0) | 1;
    S.code = code; S.err = 0;
    if (ticks) {                          /* TIM3 update -> TRGO starts every conversion */
        u32 psc = ticks >> 16; R(TIM3 + 0x28) = psc; R(TIM3 + 0x2C) = ticks / (psc + 1) - 1; R(TIM3 + 4) = 2u << 4; R(TIM3 + 0x14) = 1;
        adc_rate = MHZ * 1000000 / ((psc + 1) * (ticks / (psc + 1)));
        R(ADC + 8) = 1 | 1u << 8 | 4u << 17 | 1u << 20; R(TIM3) = 1;
    } else {
        adc_rate = MHZ * 1000000 / 2 / (div + 1) / cycles[code];
        R(ADC + 8) = 1 | 1u << 1 | 1u << 8 | 7u << 17 | 1u << 20; R(ADC + 8) |= 1u << 22;
    }
}
/* the fastest setting whose NCAP samples hold 1.6 screens */
static u32 pick(u32 *ticks)
{
    u32 us = ui_tb_us(&u) * 16, code = 0; *ticks = 0;
    while (code < 8 && NCAP * cycles[code] / (MHZ / 2) < us) code++;
    if (code < 8) return code;
    *ticks = (u32)((uint64_t)us * MHZ / NCAP); return 6;
}
static void ready(void) { u.held = 0; g.s = _cap; g.n = NCAP; g.rate = adc_rate; g.zero = zero[u.vd]; g.gain = GAIN; }
static __attribute__((unused)) void capture(void)                 /* as it comes; 0 samples if a key or a command broke a long one off */
{
    u32 ticks, code = pick(&ticks), t0 = CYC, limit; adc_start(NCAP, code, ticks, 0, 0);
    limit = NCAP * (MHZ * 1000000 / adc_rate) + 10000 * MHZ; g.n = 0;       /* not from the time/div: the buffer is often longer than the screen */
    while (R(DMA + 0x0C)) {
        if (CYC - t0 > limit) { S.err |= 1; break; }
        usb_poll(); if (CYC - t0 > 30000 * MHZ && (keys_poll() || (line_ready && (line[0] != 'd' || line[1])))) {     /* a plain question for data waits */ adc_stop(); return; }
    }
    if (R(DMA) & 8) S.err |= 2;
    adc_stop(); if (!(S.err & 1)) ready();
}
/* a fast capture before a slow one: a signal with fewer than four samples per period would show a wrong low frequency */
#define HAS_LOOK (PART != 16)
static __attribute__((unused)) void look(struct meas *q)
{
    u32 ticks, code = pick(&ticks), t0 = CYC; *q = (struct meas){ 0 }; if (!ticks && code < 7) return;
    adc_start(NCAP < 1000 ? NCAP : 1000, 4, 0, 0, 0); while (R(DMA + 0x0C) && CYC - t0 < 9000 * MHZ) usb_poll();
    adc_stop(); ready(); if (g.n > 1000) g.n = 1000;
    measure(&u, &g, q);
}
#if HAS_SLOW
static void rotate(u16 *b, u32 n, u32 k)  /* element k becomes the first */
{
    if (!k) return;
    for (int pass = 0; pass < 3; pass++) for (u32 i = pass == 1 ? k : 0, j = pass ? n - 1 : k - 1; i < j; i++, j--) { u16 t = b[i]; b[i] = b[j]; b[j] = t; }
}
/* NORMAL and SINGLE: the converter runs in a circle and its watchdog looks for the level, so nothing is missed between two looks.
   1 = an event is in the middle of the buffer, 0 = none within about 50 ms, a key or a command: ask again */
static u32 event_t, cap_t;                /* when the signal was last there; the last event */
static u32 armed;                         /* 0 stopped, 1 filling, 2 waiting for the far side of the level, 3 for the level */
static u32 arm_t;
static void disarm(void) { if (armed) { adc_stop(); armed = 0; } }
static void watch(int below, int level) { level = level < 0 ? 0 : level > 4095 ? 4095 : level; R(ADC + 0x24) = below ? 4095 : level; R(ADC + 0x28) = below ? level : 0; R(ADC) = ~1u; R(ADC + 4) = 1u << 23; R(ADC) = ~1u; }
static int capture_event(void)
{
    u32 t0 = CYC, ticks, code = pick(&ticks), half, per; int level = (u.level_auto ? m.level : u.level) + zero[u.vd], gap = (m.hi - m.lo) / 8; if (gap < 12) gap = 12;
    if (!armed) { u.held = g.n != 0; adc_start(NCAP, code, ticks, 1, 0); arm_t = CYC; armed = 1; }
    per = MHZ * 1000000 / adc_rate; half = NCAP / 2 * per;
    while (CYC - t0 < 50000 * MHZ) {
        usb_poll(); if (line_ready || keys_poll()) return 0;
        if (armed == 1) { if (CYC - arm_t > half) { watch(!u.fall, u.fall ? level + gap : level - gap); armed = 2; } }
        else if (R(ADC) & 1) {
            if (armed == 2) { watch(u.fall, level); armed = 3; continue; }
            u32 at = CYC; while (CYC - at < half - half / 16) usb_poll();
            adc_stop(); armed = 0; u32 first = NCAP - R(DMA + 0x0C); rotate(_cap, NCAP, first % NCAP); ready(); return 1;
        }
    }
    return 0;
}
/* slow settings: columns with the lowest and highest sample; the converter runs in a circle */
static u32 roll_pos, roll_t, roll_acc, roll_on, roll_new; static int roll_lo, roll_hi;
static struct { int lo, hi, sum, n, cols; } part[2];                  /* numbers of the last half screen and of the running one */
static void roll_stop(void) { if (roll_on) adc_stop(); roll_on = 0; }
static void part_clear(int i) { part[i].lo = 9999; part[i].hi = -9999; part[i].sum = part[i].n = part[i].cols = 0; }
static void roll_col(int lo, int hi)      /* lo > hi: nothing is known about this column */
{
    ui_roll(&u, lo, hi); roll_new = 1; if (lo < part[0].lo) part[0].lo = lo;
    if (hi > part[0].hi) part[0].hi = hi;
    if (++part[0].cols >= 124) { part[1] = part[0]; part_clear(0); }
    roll_lo = 4095; roll_hi = 0;
}
/* the new samples into columns; also between the strips of a picture, the circle is shorter than a picture takes. The samples are the clock */
static void roll_take(void)
{
    if (!roll_on) return;
    u32 now = CYC, end = (NCAP - R(DMA + 0x0C)) % NCAP, full = adc_rate / 1000 * (ui_tb_us(&u) / 32), lap = NCAP * (MHZ * 1000000 / adc_rate); int z = zero[u.vd];
    if (now - roll_t > lap - lap / 8) {                               /* too late, the circle went round: a gap, not a wrong curve */
        uint64_t acc = roll_acc + (uint64_t)((now - roll_t) / MHZ) * (adc_rate / 1000); while (acc >= full) { acc -= full; roll_col(9999, -9999); }
        roll_acc = (u32)acc; roll_pos = end; S.lost++;
    }
    for (; roll_pos != end; roll_pos = roll_pos + 1 == NCAP ? 0 : roll_pos + 1) {
        int v = _cap[roll_pos]; if (v < roll_lo) roll_lo = v;
        if (v > roll_hi) roll_hi = v;
        part[0].sum += v - z; part[0].n++; roll_acc += 1000; if (roll_acc >= full) { roll_acc -= full; roll_col(roll_lo - z, roll_hi - z); }
    }
    roll_t = now;
}
static int roll(void)                     /* 1 = a new column */
{
    if (!roll_on) {                       /* as fast as it goes, so that short spikes are seen; slower if the circle would be over in less than 40 ms */
        u32 slow = NCAP * 7 < 40000 ? 40000 * MHZ / NCAP : 0; adc_start(NCAP, slow ? 6 : 7, slow, 1, 0);
        roll_on = 1; roll_pos = roll_acc = roll_new = 0; roll_t = CYC; roll_lo = 4095; roll_hi = 0; part_clear(0); part_clear(1); ui_roll_clear();
    }
    roll_take(); if (!roll_new) return 0;
    roll_new = 0; int z = zero[u.vd];
    m = (struct meas){ 0 }; m.trig = -1; g.n = 0; g.zero = z; g.gain = GAIN; g.s = _cap;
    const int a = part[1].n > 15, c = part[0].n > 15;
    m.lo = part[0].lo < part[1].lo ? part[0].lo : part[1].lo; m.hi = part[0].hi > part[1].hi ? part[0].hi : part[1].hi;
    m.mean = ((c ? part[0].sum / (part[0].n >> 4) : 0) + (a ? part[1].sum / (part[1].n >> 4) : 0)) / (a + c ? a + c : 1);
    return 1;
}
#else
static void disarm(void) { }
static void roll_stop(void) { }
static void roll_take(void) { }
enum { armed = 0 };
#endif

/* ---------- keys: a code on three lines while a key is down ---------- */
enum { K_NONE, K_UP, K_DOWN, K_OK, K_MENU, K_TEST, K_LONG = 8 };
#if HAS_OWN || HAS_STREAM
static u32 key_code(void) { u32 v = R(GPIOA + 8); return (v >> 5 & 1) << 2 | (v >> 7 & 1) << 1 | (v >> 4 & 1); }
#endif
static u32 key_held, key_new; static int key_ready;
/* a short press counts on release, a long one after 0.7 s; UP and DOWN count at once and repeat. The result waits in key_ready. */
#if HAS_OWN
static u32 key_at, key_rep, key_waits;
static int keys_poll(void)
{
    static const u8 name[8] = { 0, K_UP, K_MENU, K_DOWN, K_TEST, 0, K_OK, 0 };
    u32 k = key_code(), t = CYC;
    if (key_ready || mode == M_TESTER) return key_ready;
    if (k != key_new) { key_new = k; key_waits = t; return 0; }        /* 5 ms steady */
    if (t - key_waits < 5000 * MHZ) return 0;
    if (k != key_held) {
        int was = name[key_held]; if (k) { S.key = k; S.keys++; }
        key_held = k; key_at = t;
        if (name[k] == K_UP || name[k] == K_DOWN) { key_ready = name[k]; key_rep = 500000 * MHZ; }
        else if (!k && was > K_DOWN && key_rep != 1) key_ready = was;
        if (name[k] > K_DOWN) key_rep = 0;
    } else if (k) {
        if (name[k] == K_UP || name[k] == K_DOWN) { if (t - key_at > key_rep) { key_ready = name[k]; key_at = t; key_rep = 90000 * MHZ; } }
        else if (name[k] && key_rep == 0 && t - key_at > 700000 * MHZ) { key_ready = name[k] | K_LONG; key_rep = 1; }
    }
    return key_ready;
}
#else
static int keys_poll(void) { return 0; }
#endif

/* ---------- modes ---------- */
#if HAS_TESTER
static u32 enter_t, page_at, page_len, page_t, page_seq, page_code; static u8 *const page_buf = (u8 *)_cap;
#define PAGE_MAX ((u32)((u8 *)_cap_end - page_buf))
static void spi_arm(void)                 /* SPI1 slave, receive only, mode 0, 8 bits, chip select on PA4; DMA channel 2 into page_buf */
{
    R(DMA + 0x1C) = 0; R(SPI1) = 0; (void)R(SPI1 + 0x0C); (void)R(SPI1 + 8);
    R(DMA + 0x24) = SPI1 + 0x0C; R(DMA + 0x28) = HW(page_buf); R(DMA + 0x20) = PAGE_MAX; R(DMA + 4) = 0xF0; R(DMA + 0x1C) = 1u << 7 | 1;
    R(SPI1 + 4) = 1; R(SPI1) = 0x0400 | 1u << 6; page_len = 0;
}
/* The MM32 sends a page only after "ok": once when the tester opens, then after every page. Without it the MM32 waits for ever and its watchdog resets both chips after 2 s. */
static void say(const char *s) { while (*s) uart_put(*s++); }
static void next_page(void) { spi_arm(); page_at = 0; say("ok\r\n"); }
/* the end of a page: as many bytes as its header says, or the line silent for 20 ms */
static int page_poll(void)
{
    u32 n = PAGE_MAX - R(DMA + 0x20), want;
    if (n != page_at) { page_at = n; page_t = CYC; }
    if (n < 3) { if (n && CYC - page_t > 20000 * MHZ) { S.page_err++; next_page(); } return 0; }
    want = 3 + (page_buf[1] << 8 | page_buf[2]);
    if (n < want && CYC - page_t < 20000 * MHZ) return 0;
    page_len = n < want ? n : want; page_code = page_buf[0]; page_seq++; S.pages++;
    if (n < want || want > PAGE_MAX) S.page_err++;
    return 1;
}
static void tester_loop(void)
{
    S.n = (CYC - enter_t) / (MHZ * 1000);                             /* ms in the tester, for a look from outside */
    if (!page_poll()) return;
    int r = tester_page(page_code, page_buf + 3, page_len - 3), v = tester_battery(page_buf + 3, page_len - 3);
    if (r < 0) S.page_err++;
    if (v) bat_mv = v;
#if PART == 7
    if (tester_unknown()) {                                          /* for a photo: the owner of such a part can report the numbers */
        static const char hex[] = "0123456789ABCDEF"; char t[] = "Unknown page .. .."; int k = tester_unknown();
        for (int i = 0; i < 4; i++) t[13 + i + i / 2] = hex[k >> (12 - 4 * i) & 15];
        for (int i = 0; t[i]; i++) { const unsigned char *g = ui_glyph(t[i]); lcd_window(8 + 8 * i, 44, 15 + 8 * i, 59); for (int j = 0; j < 128; j++) lcd_dot(g[j / 8] & 0x80 >> j % 8 ? 0xFFE0 : 0); }
    }
#endif
    /* the next page overwrites this one; the computer has until then to fetch it */
    u32 keep = page_len; next_page(); page_len = keep;
}
#endif
static int exists(int to) { return to > M_ZERO ? 0 : to == M_TESTER ? HAS_TESTER : to == M_SCOPE ? HAS_SCOPE : to == M_MENU ? HAS_TESTER : PART == 7; }
static void enter(int to)
{
    if (!exists(to) || mode == M_TESTER) return;         /* in the tester the MM32 hears only "test" and "ok": the way out is POWER, as with the vendor firmware */
    disarm(); roll_stop();
#if HAS_TESTER
    if (to == M_TESTER) { mm32(6, 0); say("test\r\n"); tester_reset(); enter_t = CYC; wait_ms(160); next_page(); }      /* the MM32 turns the key lines into SPI meanwhile */
#endif
    if (to == M_SCOPE && mode == M_MENU) mm32(6, 1);
    if (to != M_SCOPE && to != M_GEN) save();
    mode = to; S.mode = to; redraw = 1; g.n = 0; m = (struct meas){ 0 }; m.trig = -1; ui_roll_clear(); u.bat_mv = bat_mv;
}
#if HAS_SCOPE
static int auto_step = -1;
#if PART == 7
static int zero_step;
#endif
#if HAS_AUTO
static int average(void) { u32 s = 0; adc_start(NCAP, 7, 0, 0, 0); while (R(DMA + 0x0C)) usb_poll(); adc_stop(); for (u32 i = 0; i < NCAP; i++) s += _cap[i]; return (s + NCAP / 2) / NCAP; }
/* every range with the input open and AC coupling; values far from the middle are refused */
static int zero_run(void)
{
    u16 z[10]; int vd = u.vd, ac = u.ac, ok = 1; u.ac = 1;
    for (u.vd = 0; u.vd < 10; u.vd++) { mm32_update(); wait_ms(150); z[u.vd] = average(); if (z[u.vd] < ZERO - 200 || z[u.vd] > ZERO + 200) ok = 0; }
    u.vd = vd; u.ac = ac; mm32_update(); if (ok) for (int i = 0; i < 10; i++) zero[i] = z[i];
    save(); return ok;
}
#endif
#endif
#if HAS_SCOPE
static int scale(void) { return u.tb << 20 | u.vd << 16 | u.ac << 12; }          /* what makes the old trace wrong */
#endif
#if HAS_OWN
static void press(int k)
{
    if (!HAS_TESTER && k == (K_MENU | K_LONG)) return;                /* no menu in the scope trial */
    if (mode == M_MENU) {
        if (k == K_UP || k == K_DOWN) { menu_sel = (menu_sel + MENU_ITEMS + (k == K_UP ? -1 : 1)) % MENU_ITEMS; if (menu_sel < 2) mm32(7, menu_sel == MENU_SCOPE); }
#ifndef TXT
        else if (k == K_OK && menu_sel == MENU_LANG) { ui_lang = (ui_lang + 1) % LANGS; save(); }
#endif
        else if (k == K_OK) { enter(menu_sel == MENU_SCOPE ? M_SCOPE : menu_sel == MENU_TESTER ? M_TESTER : menu_sel == MENU_GEN ? M_GEN : M_ZERO); }
    }
#if PART == 7
    else if (mode == M_GEN) { if (k == K_UP || k == K_DOWN) gen_key(&gen, k == K_UP ? 1 : -1); else if (k == K_OK) gen.sel ^= 1; else enter(M_MENU); }
    else if (mode == M_ZERO) {
        if (k == K_OK && zero_step != 1) zero_step = 1; else { zero_step = 0; enter(M_MENU); }
    }
#endif
#if HAS_SCOPE
    else if (mode == M_SCOPE) {
        auto_step = -1;
        if (k == K_UP || k == K_DOWN) { int old = scale(); ui_adjust(&u, k == K_UP ? 1 : -1); if (u.run && old != scale()) g.n = 0; }
        else if (k == K_OK || k == (K_OK | K_LONG)) ui_ok(&u, k != K_OK);
        else if (k == K_TEST) { u.run = !u.run; u.waiting = 0; }
        else if (k == (K_TEST | K_LONG)) { if (!ui_back(&u)) ui_layout(&u); }
        else if (k == K_MENU) { auto_step = 0; m = (struct meas){ 0 }; }
        else if (k == (K_MENU | K_LONG)) enter(M_MENU);
        disarm();
    }
#endif
    redraw = 1;
}
#else
static void press(int k) { (void)k; }
#endif

/* ---------- commands from the computer ---------- */
struct hdr { char magic[4]; u32 n, cycles, err, samp, ch, core_khz; s32 ppm; };        /* "N32" is the name of the protocol, not of the chip */
struct info {                             /* answer to d, little endian */
    u32 mode, tb_us, mv_div, rate, freq_hz, duty, n; s32 zero, gain, level, pos, lo, hi, mean, rms, trig;
    u8 run, tb, vd, sel, ac, x10, fall, tmode, waiting, level_auto, roll, mid; u16 bat_mv, head; u8 khz, duty_out, held, fast; u32 seq, page;      /* mid: row of the middle line; head: column that comes next; held: the numbers belong to the last event, its samples are gone (n = 0) */
};
static char out[PART == 7 ? 240 : PART == 16 ? 80 : 56]; static u32 outn, cap_seq;
static void putn(const char *name, u32 v)
{
    char t[12]; u32 k = 0;
    while (*name && outn < sizeof out - 2) out[outn++] = *name++;
    do t[k++] = '0' + v % 10; while (v /= 10);
    while (k && outn < sizeof out - 2) out[outn++] = t[--k];
}
#if HAS_OWN
static u32 numarg(const char **p) { u32 v = 0; while (**p == ' ') ++*p; while (**p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0'; return v; }
#endif
static void header(char kind, u32 n, u32 cyc, u32 err, u32 samp, u32 ch)
{
    struct hdr h = { { 'N', '3', '2', kind }, n, cyc, err, samp, ch, MHZ * 1000, 0 }; send_part(&h, sizeof h, 0);
}
#if HAS_STREAM
static void stream(const char *p)
{
    const u32 N = NCAP & ~63u;                                        /* samples in the ring, a multiple of a block */
    u32 samp = numarg(&p) & 7, div = numarg(&p) & 3, bits = numarg(&p), total = numarg(&p), per = bits == 8 ? 64 : 32, cyc = cycles[samp] * 2 * (div + 1);
    struct hdr h = { { 'N', '3', '2', 'w' }, total, cyc, 0, samp, bits == 8 ? 8 : 16, MHZ * 1000, zero[u.vd] | (s32)u.vd << 16 | u.x10 << 24 };      /* cycles: core clocks per sample */
    disarm(); roll_stop(); g.n = 0; if (!send(&h, sizeof h)) return;
    while (ep1_busy && S.configured) usb_poll();
    adc_start(N, samp, 0, 1, div);
    u32 rd = 0, have = 0, pos = 0, sent = 0, err = 0, last = CYC, ep = bus_epoch, rx = S.rx, lap = N * cyc;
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
        if (!usb_go(64, ep)) { err = 4; break; }
        S.tx += 64;
        rd = (rd + per) % N; have -= per; sent++;
    }
    adc_stop(); h.magic[3] = 'e'; h.n = sent; h.err = err; if (err != 4) send(&h, sizeof h);
}
#endif
#if HAS_SCPI
static void scope_loop(void);
#include "scpi.h"
#else
static u32 asked_t, sent_seq;             /* last answer with samples: time, number of the capture */
#endif
#if HAS_OWN
static void data(void)
{
    const u8 *lo = 0, *hi = 0; int w = 0, mid = 0, head = HAS_SCOPE ? ui_roll_rows(&lo, &hi, &w, &mid) : 0, rolls = HAS_SCOPE && ui_rolls(&u);
    struct info f = { mode, ui_tb_us(&u), ui_mv_div(&u), g.rate, m.freq_hz, m.duty, rolls ? (u32)w : u.held ? 0 : g.n, zero[u.vd], GAIN, m.level, u.pos, m.lo, m.hi, m.mean, m.rms, m.trig,
        u.run, u.tb, u.vd, u.sel, u.ac, u.x10, u.fall, u.mode, u.waiting, u.level_auto, rolls, mid, bat_mv, head, gen.khz, gen.duty, u.held && g.n && !rolls, m.fast, cap_seq, 0 };
    asked_t = CYC; sent_seq = cap_seq;
    header('d', sizeof f / 2 + f.n, S.frame_us, S.err, S.code, 2); send_part(&f, sizeof f, 0);
    if (rolls) { send_part(lo, w, 0); send(hi, w); } else send(_cap, f.n * 2);
}
#endif
static u32 command(const char *p)         /* 1 = the next picture goes to the computer too, 2 = look for the next command at once */
{
    char c = *p++;
#if HAS_SCPI
    if (c == ':' || c == '*') return scpi(p - 1);
#endif
#if HAS_OWN
    if (c == 's' || c == 'd') {
#if HAS_SCOPE
        int old = scale(), any = 0;
        for (; *p && mode == M_SCOPE; p++) {
            if (*p == 'a') { auto_step = 0; m = (struct meas){ 0 }; any = 1; }
            else if (*p != ' ' && ui_key(&u, *p == '_' ? ' ' : *p)) { any = 1; auto_step = -1; }
        }
        if (any) { redraw = 1; disarm(); if (old != scale() && u.run) g.n = 0; }
#endif
        if (c == 'd') { data(); return 0; }
        if (mode == M_TESTER) { header('s', 0, 0, 0, mode, 0); send(0, 0); return 0; }              /* the tester has no picture in memory: t sends the page */
        return 1;
    }
#endif
    if (c == 'i') {
        outn = 0;
#if PART == 7
        putn("DSO-TC2 " NAME " mhz=", S.mhz); putn(" mode=", mode); putn(" resets=", S.resets); putn(" usberr=", S.usb_err); putn(" sofs=", S.sofs); putn(" frames=", S.frames);
        putn(" keys=", S.keys); putn(" nmax=", NCAP); putn(" pages=", S.pages); putn(" pageerr=", S.page_err); putn(" bat=", bat_mv); putn(" err=", S.err);
#else                                     /* the trials have no room for more */
        putn("DSO-TC2 " NAME " nmax=", NCAP);
#endif
        out[outn++] = '\r'; out[outn++] = '\n'; send(out, outn);
    }
#if HAS_OWN
    else if (c == 'k') { u32 k = numarg(&p); if (mode != M_TESTER && (k & 7) && (k & 7) <= K_TEST && k < 16) press(k); header('k', 0, 0, 0, mode, 0); send(0, 0); }
    else if (c == 'o') { u32 k = numarg(&p); enter(k); header('o', 0, 0, 0, mode, 0); send(0, 0); }
    else if (c == 'g') { u32 k = numarg(&p), d = numarg(&p); if (k >= 1 && k <= 80 && d <= 100) { gen.khz = k; gen.duty = d; mm32_update(); redraw = 1; } header('g', 0, 0, 0, gen.khz, gen.duty); send(0, 0); }
#if HAS_AUTO
    else if (c == 'z') { int ok = 0; if (mode == M_SCOPE) { disarm(); roll_stop(); ok = zero_run(); g.n = 0; } header('z', 10, 0, !ok, mode, 0); send(zero, sizeof zero); }
#endif
#if HAS_STREAM
    else if (c == 'w') { if (mode == M_SCOPE) stream(p); else { header('w', 0, 1, 4, 0, 0); send(0, 0); } }
#endif
#if HAS_SCOPE
    else if (c == 'c') { u32 n = u.held ? 0 : g.n; header('c', n, g.rate, S.err, S.code, 2); send(_cap, n * 2); }
#endif
#if HAS_TESTER
    else if (c == 't') {                                              /* cycles = number of the page, ch = its length in bytes */
        u32 seen = numarg(&p), n = mode == M_TESTER && seen != page_seq && page_at == 0 ? page_len : 0;
        header('t', (n + 1) / 2, page_seq, 0, mode, n); if (n & 1) page_buf[n] = 0;
        send(page_buf, n + (n & 1));
    }
#endif
#if PART != 4
    else if (c == 'p') {
        u32 n = numarg(&p) / 2, i = 0; u16 __attribute__((may_alias)) *b = (void *)fb;             /* the strip buffer is free between two pictures */
        header('p', n, 0, 0, 0, 0); if (!n) send(0, 0);
        while (n) {
            u32 k = n < sizeof fb / 2 ? n : sizeof fb / 2; for (u32 j = 0; j < k; j++) b[j] = i++ * 40503u >> 3;
            n -= k; if (!(n ? send_part(b, k * 2, 0) : send(b, k * 2))) return 0;
        }
    }
#endif
#endif
    return 0;
}

/* ---------- main loop ---------- */
static void paint(void)
{
#if HAS_TESTER
    if (mode == M_MENU) { ui_menu(menu_sel, &u, &gen, bat_mv, 0); return; }
#endif
#if PART == 7
    if (mode == M_GEN) { ui_gen(&gen); return; }
    if (mode == M_ZERO) { ui_note(TEXT("Calibrate zero", "Nullabgleich", "Калибровка нуля"), LIST(4, zero_step, "Take the probe off, press OK\0Calibrating...\0Done\0Failed: take the signal off", "Tastkopf abnehmen, dann OK\0Abgleich...\0Fertig\0Fehler: Signal abnehmen", "Отсоедините щуп, нажмите OK\0Идёт калибровка...\0Готово\0Не вышло: снимите сигнал"), zero_step == 1 ? "" : TEXT("MENU - exit", "MENU - Ende", "MENU - выход")); return; }
#endif
#if HAS_SCOPE
    ui_draw(&u, &g, &m);
#endif
}
static void picture(u32 remote)
{
    u32 t = CYC, d = 0;
    if (remote) { header('s', (32 + W * HT / 2) / 2, S.draw_us * MHZ, S.err, mode, 0); remote = send_part(palette, 32, 0); }
    lcd_window(0, 0, W - 1, HT - 1); redraw = 0;
    for (ui_top = 0; ui_top < HT; ui_top += STRIP) {
        u32 a = CYC; paint(); d += CYC - a;
        const u16 *pal = palette;
        for (const u8 *p = fb, *e = fb + sizeof fb; p < e; p++) { u32 b = *p; wr(pal[b >> 4]); wr(pal[b & 15]); }
        keys_poll(); usb_poll(); roll_take();
        if (remote) remote = ui_top + STRIP < HT ? send_part(fb, sizeof fb, 0) : send(fb, sizeof fb);
    }
    S.frames++; S.draw_us = d / MHZ; S.frame_us = (CYC - t) / MHZ;
}
#if HAS_SCOPE
static void scope_loop(void)
{
    if (mm32_update()) { g.n = 0; roll_stop(); disarm(); }
#if HAS_SLOW
    if (ui_rolls(&u)) {
        disarm(); u.waiting = 0; if (u.mode == SINGLE) u.mode = AUTO;
        if (u.run && roll()) { static u32 t; if (CYC - t > 60000 * MHZ) { t = CYC; redraw = 1; cap_seq++; } }
        if (!u.run) roll_stop();
        return;
    }
    roll_stop();
#endif
    if (!u.level_auto) m.level = u.level; else if (u.waiting) m.level = (m.hi + m.lo) / 2;      /* back to auto while waiting: the old level may be out of reach */
    if (!u.run) return;
    if (!HAS_SLOW || u.mode == AUTO || auto_step >= 0) {
#if HAS_LOOK
        struct meas q = { 0 }; if (auto_step < 0) look(&q);
#endif
        capture(); if (!g.n) return;
        measure(&u, &g, &m);
#if HAS_LOOK
        if (q.freq_hz > g.rate / 4) { m.freq_hz = q.freq_hz; m.duty = q.duty; m.fast = 1; }
#endif
        cap_seq++; redraw = 1; u.waiting = 0;
#if HAS_SLOW
        event_t = CYC;
#endif
        if (HAS_AUTO && auto_step >= 0) { if (ui_autoset(&u, &m, auto_step)) auto_step++; else auto_step = -1; }
    }
#if HAS_SLOW
    else if (!armed && !u.held && g.n && sent_seq != cap_seq && CYC - asked_t < 300000 * MHZ && CYC - cap_t < 300000 * MHZ) event_t = CYC;      /* a window on the computer is open: it gets this event before the next one is looked for */
    else if (capture_event()) {
        measure(&u, &g, &m); cap_seq++; redraw = 1; u.waiting = 0; event_t = cap_t = CYC; if (u.mode == SINGLE) u.run = 0;
    } else if (!u.waiting && !key_ready && CYC - event_t > 50000 * MHZ && (CYC - arm_t > 50000 * MHZ || CYC - event_t > 500000 * MHZ)) {      /* by the clock, a window on the computer asks more often than every 50 ms; the picture alone takes longer than that */
        u.waiting = 1; redraw = 1; disarm(); }       /* shown once, then only the signal counts */
#endif
    S.n = g.n; S.rate = g.rate; S.freq = m.freq_hz; S.vpp = m.hi - m.lo;
}
#endif
#ifdef SIM
static int sim_running(void);
#else
#define sim_running() 1
#endif
static void run(void)
{
    R(0xE000EDFC) |= 1u << 24; CYC = 0; R(0xE0001000) |= 1;
#ifdef COLD
    R(RCC + 0x14) |= 1;
#endif
    attach(0);
    if (clock_init()) S.mhz = MHZ;                                    /* stays 0 if the clock did not take: no USB then */
    S.magic = 0x43483330 + PART;
    R(RCC + 0x14) |= 1; R(RCC + 0x18) |= 1u << 14 | 1u << 12 | 1u << 9 | 7u << 2 | 1; R(RCC + 0x1C) |= 1u << 23 | 1u << 1;
#ifdef COLD                              /* SWD stays, JTAG goes: PA15 is the chip select of the display, PB3 and PB4 are data lines */
    R(0x40010004) = (R(0x40010004) & ~(7u << 24)) | 2u << 24;
    R(GPIOC + 0x10) = 7u << 13; for (u32 i = 13; i < 16; i++) pin(GPIOC, i, OUT50);
    R(GPIOB) = 0x33333333; R(GPIOB + 4) = 0x33333333;
    R(GPIOA + 0x10) = 1u << 15 | 1u << 8; pin(GPIOA, 15, OUT50); pin(GPIOA, 8, OUT2); pin(GPIOA, 1, ANALOG); pin(GPIOA, 2, FLOAT); pin(GPIOA, 3, FLOAT);
#endif
    pin(GPIOA, 6, FLOAT); R(GPIOA + 0x10) = 11u << 20; for (u32 i = 4; i < 8; i++) if (i != 6) pin(GPIOA, i, PULL);      /* pulled down: no key */
    R(UART1 + 0x0C) = 0; R(UART1 + 8) = MHZ * 1000000 / 9600; R(UART1 + 0x0C) = 1u << 13 | 1u << 3; pin(GPIOA, 9, AF50);
    usb_start(); delay_us(100000);
    if (S.mhz) attach(1);
    ui_defaults(&u); gen.khz = 1; gen.duty = 50; for (int i = 0; i < 10; i++) zero[i] = ZERO;
    g.zero = ZERO; g.gain = GAIN; m.trig = -1; load(); lcd_start();
#ifdef COLD
    wait_ms(200);                                                     /* the MM32 starts more slowly; the vendor firmware waits 0.4 s in all */
#endif
#ifdef COLD
    mm32_all();
#else
    (void)mm32_all;                                                   /* the MM32 is long awake: single commands, from mm32_update() */
#endif
    mode = HAS_TESTER ? M_MENU : M_SCOPE; S.mode = mode; redraw = 1; key_held = key_new = 7;      /* a key held since the start does not count */
    u32 idle = CYC, dirty = 0;
    while (sim_running()) {
        u32 remote = 0;
        usb_poll();
        if (line_ready) { char a[sizeof line]; for (u32 i = 0; i < sizeof line; i++) a[i] = line[i]; line_done(); remote = command(a);
            if (HAS_SCPI && remote == 2) { remote = 0; u32 t = CYC; while (!line_ready && CYC - t < 5000 * MHZ && !keys_poll()) usb_poll(); if (line_ready && !key_ready) continue; }       /* SCPI programs ask one little thing after another */
        }
        if (keys_poll()) { int k = key_ready; key_ready = 0; press(k); idle = CYC; dirty = 1; }
        if (dirty && CYC - idle > 2000000 * MHZ && mode != M_TESTER && !armed) { dirty = 0; save(); }              /* two seconds after the last key */
#if HAS_TESTER
        if (mode == M_TESTER) { tester_loop(); continue; }
#endif
#if HAS_SCOPE
        if (mode == M_SCOPE) scope_loop();
#endif
#if PART == 7
        if (mode == M_GEN) mm32_update();
        if (mode == M_ZERO && zero_step == 1) { picture(0); zero_step = zero_run() ? 2 : 3; redraw = 1; }
#endif
        if (redraw || remote) { if (remote && armed) disarm(); u.bat_mv = bat_mv; picture(remote); }
    }
}
#ifndef SIM
/* the compiler calls these for structures */
__attribute__((used, optimize("no-tree-loop-distribute-patterns"))) void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) *p++ = c; return d; }
__attribute__((used, optimize("no-tree-loop-distribute-patterns"))) void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
#ifndef FLASH                            /* the 64-bit division of libgcc is quick and takes 750 bytes; RAM is short */
__attribute__((used, externally_visible)) unsigned long long __udivmoddi4(unsigned long long n, unsigned long long d, unsigned long long *rest)
{
    unsigned long long q = 0; int k = 0;
    while (d < n && !(d >> 63) && k < 63) { d <<= 1; k++; }
    for (; k >= 0; k--, d >>= 1) { q <<= 1; if (n >= d) { n -= d; q |= 1; } }
    if (rest) *rest = n;
    return q;
}
#endif
#ifdef FLASH
extern u32 _data[], _data_end[], _data_load[], _stack[];
static void start(void) { u32 *s = _data_load; for (u32 *d = _data; d < _data_end;) *d++ = *s++; for (u32 *d = _bss; d < _bss_end;) *d++ = 0; run(); }
static void halt(void) { for (;;); }
__attribute__((section(".vectors"), used)) static void (*const vectors[37])(void) = { (void (*)(void))_stack, start, halt, halt, halt, halt, halt, 0, 0, 0, 0, halt, halt, 0, halt, halt, [36] = usb_irq };
#else
static void start(void) { for (u32 *d = _bss; d < _bss_end;) *d++ = 0; run(); }
__attribute__((section(".vec36"), used)) static void (*const vec36)(void) = usb_irq;      /* interrupt 20; the others stay off, so their places hold other things */
__attribute__((section(".entry"), naked, used)) void entry(void) { __asm volatile("cpsid i\nldr r0,=_stack\nmov sp,r0\nldr r0,=%c0\nbx r0\n.ltorg" :: "i"(start)); }
#endif
#endif
