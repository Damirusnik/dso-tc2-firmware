/* DSO-TC2 scope firmware for the N32G452CCL7, version 0.1: bench version for the Huawei case board, no display yet.
 * USB serial port (CDC ACM), ADC1 capture on PA1, the scope screen drawn into memory and sent over USB.
 * Own code; register layout from the datasheet memory map and the Nations SDK headers (names and bit positions only).
 * Two builds from the same source: flash.ld (boots by itself) and ram.ld (loaded over SWD, flash untouched), see n32.py.
 *
 * Clock: crystal 8 MHz x9 = 72 MHz if it starts, else HSI/2 x18 = 72 MHz trimmed against the USB start-of-frame packets.
 * USB = PLL/1.5 = 48 MHz, ADC = 72 MHz, APB1 36 MHz. No interrupts: everything is polled.
 *
 * Commands, one ASCII line each:
 *   i                      -> one text line with version, clock, reset flags and errors
 *   s [keys]               -> struct hdr, palette (16 x RGB565), 320x240 screen, 4 bits per dot; keys: < > time, - + volts, _ run/stop
 *   c <n> <samp> <ch>      -> struct hdr, then n 16-bit samples (samp = sampling code 0..7; ch 2 = PA1)
 *   q <n> <samp> <ch>      -> nothing; waits 30 ms (the host closes the port, polling stops), captures, keeps the data
 *   g                      -> struct hdr and samples of the last capture
 *   t                      -> tries all 32 trim values, keeps the best, one text line with the errors in ppm
 *   p <bytes>              -> struct hdr (n = bytes / 2), then a counting pattern, for checking the link
 *   z                      -> PC14 speed: only if the pin turns out to be free; one text line
 *   r                      -> clears the reset flags, then a software reset; "i" afterwards shows whether NRST was pulled too
 */
#include "ui.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
#define R(a) (*(volatile u32 *)(a))
#define RCC   0x40021000u
#define ADC   0x40020800u
#define DMA   0x40020000u
#define GPIOA 0x40010800u
#define USB   0x40005C00u
#define PMA   0x40006000u                 /* 512 bytes, each 16-bit word sits at a 4-byte step */
#define PULL  0x40001820u                 /* bit 28 = built-in 1.5 kOhm pull-up on D+ */
#define EP(n)  R(USB + 4 * (n))
#define CTRL   R(USB + 0x40)
#define STS    R(USB + 0x44)
#define FN     R(USB + 0x48)
#define ADDR   R(USB + 0x4C)
#define BTAB   R(USB + 0x50)
#define PM(o)  R(PMA + (o) * 2)
#define CYC    R(0xE0001004)
#define MHZ    72u
extern u16 _cap[], _cap_end[];           /* all RAM that is left, from the linker script */
#define BUF    ((u32)_cap)
#define NMAX   ((u32)(_cap_end - _cap) > 65535u ? 65535u : (u32)(_cap_end - _cap))      /* one DMA run at most */
#define TMO    4000000u

struct status {                           /* read by n32.py over SWD, address from the .elf file */
    u32 magic, phase, pll_ok, resets, setups, stalls, sofs, usb_err, suspends, configured, trim, tuned;
    s32 ppm; u32 fn, rx, tx, captures, cap_err, spare, reattach, dtr, tx_abort, hse, boot_flags;
    s32 hist[16]; u32 nhist;              /* clock error at each trim tried: trim << 24 is kept in histt */
    u8 histt[16];
};
volatile struct status S;
struct hdr { char magic[4]; u32 n, cycles, err, samp, ch, core_khz; s32 ppm; };

static u32 wait_set(u32 a, u32 m)   { u32 w = TMO; while (!(R(a) & m) && --w); return w; }
static u32 wait_clear(u32 a, u32 m) { u32 w = TMO; while ((R(a) & m) && --w); return w; }
static void delay_us(u32 us)        { u32 t = CYC; while (CYC - t < us * MHZ); }

/* ---------- clock ---------- */
static void clock_init(void)
{
    /* PWR register at +0xC, bit 0: until it is set, the bits this chip has beyond the STM32F103 do not take writes: PLL above x16, the ADC
     * clock enable. It survives a system reset but not a power cycle, so without this the firmware only works after another one that sets it.
     * Seen 31.12.2026: core at 12 instead of 72 MHz after power-on. The original firmware of the case does the same before its PLL setup. */
    R(RCC + 0x1C) |= 1u << 28; (void)R(RCC + 0x1C); R(0x4000700C) |= 1; (void)R(0x4000700C);
    R(0x40022000) = (R(0x40022000) & ~7u) | 2;                       /* flash wait states, for safety */
    R(RCC) |= 1u << 16;                                              /* crystal: up to 50 ms, still on 8 MHz here */
    for (u32 t = CYC; !(R(RCC) & 1u << 17) && CYC - t < 400000;);
    S.hse = R(RCC) >> 17 & 1;
    if (!S.hse) R(RCC) &= ~(1u << 16); else S.tuned = 3;
    R(RCC + 4) = (4u << 8) | (S.hse ? 0x001D0000u : 0x08040000u);    /* APB1 /2, HSE x9 or HSI/2 x18, USB = PLL/1.5 (bits 23:22 = 0) */
    R(RCC) |= 1u << 24;
    u32 w = wait_set(RCC, 1u << 25);
    if (w) { R(RCC + 4) |= 2; w = TMO; while ((R(RCC + 4) & 0xC) != 8 && --w); }
    S.pll_ok = w && (R(RCC + 4) & 0x08FD0000u) == (S.hse ? 0x001D0000u : 0x08040000u);          /* the setting really took */
    S.trim = R(RCC) >> 3 & 31;
}
/* 16..31: each step up is about 0.35 % slower; going below 16 jumps by +3 % (measured 31.12.2026) */
static void set_trim(u32 t) { R(RCC) = (R(RCC) & ~(31u << 3)) | t << 3; S.trim = t; }

/* one window of about 200 ms: cycles against frame numbers */
static u32 win_on, win_c, win_f, win_len = 200, measured; static s32 prev_ppm; static u32 prev_trim, prev_ok;
static s32 absi(s32 x) { return x < 0 ? -x : x; }
static void sof(void)
{
    u32 c = CYC, f = FN & 0x7FF; S.sofs++; S.fn = f;
    if (!win_on) { win_on = 1; return; }                             /* this one may have been waiting for us: late */
    if (win_on == 1) { win_on = 2; win_c = c; win_f = f; return; }
    u32 n = (f - win_f) & 0x7FF;
    if (n < win_len) return;
    win_on = 0;
    if (n > win_len * 3 / 2) return;                                             /* we were busy elsewhere, drop the window */
    s32 p = (s32)(c - win_c - n * MHZ * 1000) * 1000 / (s32)(n * MHZ);
    S.ppm = p; measured++;
    if (S.tuned) return;
    if (S.nhist < 16) { S.histt[S.nhist] = S.trim; S.hist[S.nhist++] = p; }
    if (prev_ok && ((prev_ppm > 0) != (p > 0) || absi(p) >= absi(prev_ppm))) {
        if (absi(prev_ppm) < absi(p)) { set_trim(prev_trim); S.ppm = prev_ppm; }
        S.tuned = 1;
    } else if (S.trim == 0 || S.trim == 31 || S.nhist > 14) S.tuned = 2;
    else { prev_ok = 1; prev_ppm = p; prev_trim = S.trim; set_trim(S.trim + (p > 0 ? 1 : -1)); }
}

/* ---------- USB ---------- */
#define KEEP 0x070Fu                      /* type, kind, address: the plain read/write bits */
enum { TX_STALL = 0x10, TX_NAK = 0x20, TX_VALID = 0x30, RX_STALL = 0x1000, RX_NAK = 0x2000, RX_VALID = 0x3000 };
enum { E0T = 0x40, E0R = 0x80, E1T = 0xC0, E1R = 0x100, E2T = 0x140 };

static void ep_tx(u32 n, u32 st) { u32 r = EP(n); EP(n) = (r & KEEP) | 0x8080 | ((r ^ st) & 0x0030); }
static void ep_rx(u32 n, u32 st) { u32 r = EP(n); EP(n) = (r & KEEP) | 0x8080 | ((r ^ st) & 0x3000); }
/* set type, address, both states, and both data toggles to 0 */
static void ep_open(u32 n, u32 type, u32 tx, u32 rx)
{
    u32 r = EP(n);
    EP(n) = type | n | 0x8080 | (r & 0x4040) | ((r ^ (tx | rx)) & 0x3030);
}
static void bt(u32 n, u32 ta, u32 ra)     /* buffer table entry, 64-byte receive buffer */
{
    PM(n * 8) = ta; PM(n * 8 + 2) = 0; PM(n * 8 + 4) = ra; PM(n * 8 + 6) = 0x8400;
}
static void pm_write(u32 off, const u8 *p, u32 n) { for (u32 i = 0; i < n; i += 2) PM(off + i) = p[i] | (i + 1 < n ? p[i + 1] << 8 : 0); }
static void pm_read(u32 off, u8 *p, u32 n) { for (u32 i = 0; i < n; i++) { u32 w = PM(off + (i & ~1u)); p[i] = i & 1 ? w >> 8 : w; } }

static const u8 dev_desc[18] = { 18, 1, 0x00, 0x02, 2, 0, 0, 64, 0x09, 0x12, 0x01, 0x00, 0x01, 0x00, 1, 2, 3, 1 };
#define CFGLEN 67                         /* 1209:0001 above is the pid.codes id reserved for private tests */
static const u8 cfg_desc[CFGLEN] = {
    9, 2, CFGLEN, 0, 2, 1, 0, 0x80, 50,
    9, 4, 0, 0, 1, 2, 2, 0, 0,            /* control interface, protocol 0: not a modem */
    5, 0x24, 0, 0x10, 0x01,  5, 0x24, 1, 0, 1,  4, 0x24, 2, 2,  5, 0x24, 6, 0, 1,
    7, 5, 0x82, 3, 8, 0, 255,
    9, 4, 1, 0, 2, 10, 0, 0, 0,
    7, 5, 0x81, 2, 64, 0, 0,  7, 5, 0x01, 2, 64, 0, 0 };
static const char *const strs[] = { "", "DSO-TC2 project", "DSO-TC2 scope 0.1", "DSO-0001" };

static u8 pkt[64], coding[7] = { 0x00, 0xC2, 0x01, 0, 0, 0, 8 }, sbuf[64];
static const u8 *txp; static u32 txn, tx_zlp, newaddr, want_coding;
static volatile u32 ep1_busy, bus_epoch;
static char line[48]; static u32 linen, line_ready;

static void ep0_next(void)                /* next piece of the answer on endpoint 0 */
{
    u32 n = txn > 64 ? 64 : txn;
    pm_write(E0T, txp, n); PM(2) = n; txp += n; txn -= n;
    if (n < 64) tx_zlp = 0;
    ep_tx(0, TX_VALID);
}
static void ep0_send(const u8 *p, u32 n, u32 want)
{
    tx_zlp = n < want && n && n % 64 == 0;
    if (n > want) n = want;
    txp = p; txn = n; ep0_next();
}
static void configure(void)
{
    bt(1, E1T, E1R); bt(2, E2T, 0x180);
    ep_open(1, 0x0000, TX_NAK, RX_VALID);
    ep_open(2, 0x0600, TX_NAK, 0);
    ep1_busy = 0; linen = 0;
}
static void setup(void)
{
    u8 s[8]; pm_read(E0R, s, 8); S.setups++;
    u32 type = s[0], req = s[1], val = s[2] | s[3] << 8, idx = s[4] | s[5] << 8, len = s[6] | s[7] << 8;
    static const u8 zero[2]; static u8 one;
    want_coding = 0; txn = 0; tx_zlp = 0;
    if ((type & 0x60) == 0) switch (req) {
        case 6:                           /* GET_DESCRIPTOR */
            if (val >> 8 == 1) { ep0_send(dev_desc, 18, len); return; }
            if (val >> 8 == 2) { ep0_send(cfg_desc, CFGLEN, len); return; }
            if (val >> 8 == 3 && (val & 255) < 4) {
                u32 k = 2;
                if ((val & 255) == 0) { sbuf[2] = 0x09; sbuf[3] = 0x04; k = 4; }
                else for (const char *q = strs[val & 255]; *q; q++) { sbuf[k++] = *q; sbuf[k++] = 0; }
                sbuf[0] = k; sbuf[1] = 3; ep0_send(sbuf, k, len); return;
            }
            break;
        case 5: newaddr = val | 0x80; ep0_send(zero, 0, 0); return;
        case 9: S.configured = val & 255; if (val & 255) configure(); ep0_send(zero, 0, 0); return;
        case 8: one = S.configured; ep0_send(&one, 1, len); return;
        case 0: ep0_send(zero, 2, len); return;
        case 10: ep0_send(zero, 1, len); return;
        case 1:                           /* CLEAR_FEATURE: endpoint halt also resets its data toggle */
            if (type == 2 && (idx & 15) == 1) {
                if (idx & 0x80) { ep1_busy = 0; EP(1) = (EP(1) & (KEEP | 0x40)) | 0x8080; ep_tx(1, TX_NAK); }
                else { EP(1) = (EP(1) & (KEEP | 0x4000)) | 0x8080; ep_rx(1, RX_VALID); }
            }                             /* fall through */
        case 3: case 11: ep0_send(zero, 0, 0); return;
    }
    else if ((type & 0x60) == 0x20) switch (req) {
        case 0x20: want_coding = 1; return;               /* seven bytes follow */
        case 0x21: ep0_send(coding, 7, len); return;
        case 0x22: S.dtr = val; ep0_send(zero, 0, 0); return;
        case 0x23: ep0_send(zero, 0, 0); return;
    }
    S.stalls++; ep_tx(0, TX_STALL);
}
static void usb_poll(void)
{
    u32 st = STS;
    if (st & 0x0400) {                    /* bus reset */
        STS = (u16)~0x0400; S.resets++; bus_epoch++;
        S.configured = 0; newaddr = 0; ep1_busy = 0; win_on = 0; S.dtr = 0;
        BTAB = 0; bt(0, E0T, E0R); ep_open(0, 0x0200, TX_NAK, RX_VALID); ADDR = 0x80;
        return;
    }
    if (st & 0x0200) { STS = (u16)~0x0200; sof(); }
    if (st & 0x2000) { STS = (u16)~0x2000; S.usb_err++; }
    if (st & 0x0800) { STS = (u16)~0x0800; S.suspends++; win_on = 0; }
    if (st & 0x5100) STS = (u16)~0x5100;
    for (u32 guard = 0; ((st = STS) & 0x8000) && guard < 8; guard++) {
        u32 n = st & 15, r = EP(n);
        if (r & 0x8000) {                 /* received */
            u32 cnt = PM(n * 8 + 6) & 0x3FF;
            if (n == 0) {
                if (r & 0x0800) { EP(0) = (r & KEEP) | 0x0080; ep_tx(0, TX_NAK); setup(); }
                else {
                    EP(0) = (r & KEEP) | 0x0080;
                    if (want_coding && cnt >= 7) { pm_read(E0R, coding, 7); want_coding = 0; txp = coding; txn = 0; ep0_next(); }
                }
                ep_rx(0, RX_VALID);
            } else {
                EP(n) = (r & KEEP) | 0x0080;
                if (cnt > 64) cnt = 64;
                pm_read(E1R, pkt, cnt); S.rx += cnt;
                for (u32 i = 0; i < cnt; i++) {
                    char c = pkt[i];
                    if (c == '\n' || c == '\r') { if (linen && !line_ready) { line[linen] = 0; line_ready = 1; } linen = line_ready ? linen : 0; }
                    else if (!line_ready) { if (linen < sizeof line - 1) line[linen++] = c; }
                }
                ep_rx(n, RX_VALID);
            }
        }
        r = EP(n);
        if (r & 0x0080) {                 /* sent */
            EP(n) = (r & KEEP) | 0x8000;
            if (n == 0) {
                if (newaddr) { ADDR = newaddr; newaddr = 0; }
                else if (txn || tx_zlp) ep0_next();
            } else if (n == 1) ep1_busy = 0;
        }
    }
}
static void attach(u32 on) { if (on) R(PULL) |= 1u << 28; else R(PULL) &= ~(1u << 28); }

/* bulk send; gives up when the host stops reading for 2 s or the bus is reset */
static int send(const void *v, u32 n)
{
    const u8 *p = v; u32 zlp = n % 64 == 0, ep = bus_epoch;
    while (n || zlp) {
        u32 k = n > 64 ? 64 : n, t = CYC;
        while (ep1_busy) { usb_poll(); if (CYC - t > 2000000u * MHZ || ep != bus_epoch) { S.tx_abort++; return 0; } }
        if (!S.configured || ep != bus_epoch) return 0;
        for (u32 i = 0; i < k; i += 2) PM(E1T + i) = i + 1 < k ? (u32)(p[i] | p[i + 1] << 8) : p[i];
        PM(1 * 8 + 2) = k; ep1_busy = 1; ep_tx(1, TX_VALID);
        p += k; n -= k; S.tx += k;
        if (k < 64) zlp = 0;
    }
    return 1;
}

/* ---------- ADC: same register sequence as ../n32-adc-capture, ADC clock now 72 MHz ---------- */
static void adc_init(void)
{
    R(RCC + 0x14) |= (1u << 12) | 1; R(RCC + 0x18) |= 1u << 2;
    R(RCC + 0x2C) &= ~0xFu;               /* ADC clock = HCLK/1; the 1 MHz clock stays at its reset value HSI/8 */
    R(GPIOA) &= ~(0xFu << 4);             /* PA1 analog */
    R(ADC + 0x08) = 0; R(ADC + 0x58) = (R(ADC + 0x58) & ~3u) | 3; R(ADC + 0x5C) = 0;
    R(ADC + 0x08) = 1;
    if (!wait_set(ADC + 0x58, 1u << 5)) S.cap_err |= 1;
    R(ADC + 0x08) |= 1u << 2;
    if (!wait_clear(ADC + 0x08, 1u << 2)) S.cap_err |= 2;
    delay_us(100);
}
static void capture(struct hdr *h)
{
    u32 ch = h->ch, pin = ch == 1 ? 0 : ch == 2 ? 1 : ch == 3 ? 6 : ch == 4 ? 3 : ch == 11 ? 2 : 8, err = S.cap_err & 3;
    if (pin < 8) R(GPIOA) &= ~(0xFu << (pin * 4));
    if (ch < 10) R(ADC + 0x10) = h->samp << (ch * 3); else R(ADC + 0x0C) = h->samp << ((ch - 10) * 3);
    R(ADC + 0x2C) = 0; R(ADC + 0x34) = ch;
    u32 cyc;
    R(ADC + 0x08) = 1 | (7u << 17) | (1u << 20); R(ADC) = 0;     /* one conversion to be thrown away: settles the input */
    R(ADC + 0x08) |= 1u << 22;
    if (!wait_set(ADC, 1u << 1)) err |= 4;
    (void)R(ADC + 0x4C);
    R(DMA + 0x08) = 0; R(DMA + 0x04) = 0xF; R(DMA + 0x10) = ADC + 0x4C; R(DMA + 0x14) = BUF; R(DMA + 0x0C) = h->n;
    R(DMA + 0x08) = (3u << 12) | (1u << 10) | (1u << 8) | (1u << 7) | 1;
    R(ADC + 0x08) = 1 | (1u << 1) | (1u << 8) | (7u << 17) | (1u << 20);
    u32 t0 = CYC; R(ADC + 0x08) |= 1u << 22;
    while (R(DMA + 0x0C) && CYC - t0 < 400000u * MHZ);
    cyc = CYC - t0;
    R(ADC + 0x08) &= ~((1u << 1) | (1u << 8)); R(DMA + 0x08) = 0;
    if (R(DMA + 0x0C)) err |= 8;
    if (R(DMA) & 8) err |= 16;
    h->cycles = cyc; h->err = err; S.captures++; win_on = 0;
}

/* ---------- commands ---------- */
static u32 num(const char **p, u32 def)
{
    while (**p == ' ') ++*p;
    if (**p < '0' || **p > '9') return def;
    u32 v = 0; while (**p >= '0' && **p <= '9') v = v * 10 + *(*p)++ - '0';
    return v;
}
static char out[320]; static u32 outn;
static void puts_(const char *s) { while (*s && outn < sizeof out) out[outn++] = *s++; }
static void putn(const char *name, s32 v)
{
    char t[12]; u32 k = 0, u = v < 0 ? -v : v; puts_(name);
    do t[k++] = '0' + u % 10; while (u /= 10);
    if (v < 0) puts_("-");
    while (k && outn < sizeof out) out[outn++] = t[--k];
}
static struct hdr last = { { 'N', '3', '2', 'c' }, 0, 0, 0, 0, 0, MHZ * 1000, 0 };
static void scan_trim(void)
{
    s32 e[32]; u32 best = S.trim; S.tuned = 1; win_len = 40;
    for (u32 k = 0; k < 32; k++) {
        set_trim(k); delay_us(2000); win_on = 0; e[k] = 999999;
        u32 m = measured, t = CYC;
        while (m == measured && CYC - t < 150000u * MHZ) usb_poll();
        if (m != measured) e[k] = S.ppm;
    }
    for (u32 k = 0; k < 32; k++) if (absi(e[k]) < absi(e[best])) best = k;
    set_trim(best); win_len = 200; win_on = 0; S.ppm = e[best];
    outn = 0; putn("best ", best); puts_(" |");
    for (u32 k = 0; k < 32; k++) putn(" ", e[k]);
    puts_("\r\n"); send(out, outn);
}

/* ---------- screen ---------- */
static struct ui ui;
static void screen(const char *keys)
{
    for (; *keys; keys++) if (*keys != ' ') ui_key(&ui, *keys == '_' ? ' ' : *keys);
    if (ui.run || !last.cycles) {
        /* about two screens, so that there is a full one around a trigger near the middle: 3.6 MS/s, from 5 ms per screen 1.76 MS/s */
        u32 us = ui_span_us(&ui), slow = us >= 5000;
        struct hdr h = { { 'N', '3', '2', 'c' }, us * (slow ? 4 : 8) + 2048, 0, 0, slow ? 3 : 1, 2, MHZ * 1000, S.ppm };
        if (h.n > NMAX) h.n = NMAX;
        capture(&h); last = h;
    }
    struct sig g = { _cap, last.n, last.cycles ? (u32)((uint64_t)last.n * MHZ * 1000000 / last.cycles) : 0, 3300 };
    struct meas m; struct hdr h = { { 'N', '3', '2', 's' }, (32 + sizeof fb) / 2, 0, last.err, 0, 0, MHZ * 1000, S.ppm };
    u32 t = CYC; measure(&g, &m); ui_draw(&ui, &g, &m); h.cycles = CYC - t;
    if (send(&h, sizeof h) && send(palette, 32)) send(fb, sizeof fb);
    win_on = 0;
}

/* ---------- bench checks ---------- */
#define GPIOC 0x40011000u
static void pc14(u32 nib) { R(GPIOC + 4) = (R(GPIOC + 4) & ~(15u << 24)) | nib << 24; }
/* write the pin, then read it back 12 times in a row: how many reads still show the old level */
static u32 slow_reads(u32 set, u32 *cycles)
{
    u32 v[12], *o = v, a = GPIOC, w = set ? 1u << 14 : 1u << 30, t = CYC, n = 0;
    __asm volatile("str %2,[%1,#16]\n ldr r4,[%1,#8]\n ldr r5,[%1,#8]\n ldr r6,[%1,#8]\n ldr r8,[%1,#8]\n stm %0!,{r4,r5,r6,r8}\n"
                   "ldr r4,[%1,#8]\n ldr r5,[%1,#8]\n ldr r6,[%1,#8]\n ldr r8,[%1,#8]\n stm %0!,{r4,r5,r6,r8}\n"
                   "ldr r4,[%1,#8]\n ldr r5,[%1,#8]\n ldr r6,[%1,#8]\n ldr r8,[%1,#8]\n stm %0!,{r4,r5,r6,r8}\n"
                   : "+r"(o) : "r"(a), "r"(w) : "r4", "r5", "r6", "r8", "memory");
    *cycles = CYC - t;
    while (n < 12 && (v[n] >> 14 & 1) != set) n++;
    return n;
}
static void pc14_test(void)
{
    R(RCC + 0x18) |= 1u << 4; outn = 0;
    pc14(8); R(GPIOC + 0x10) = 1u << 14; delay_us(200); u32 up = R(GPIOC + 8) >> 14 & 1;
    R(GPIOC + 0x10) = 1u << 30; delay_us(200); u32 dn = R(GPIOC + 8) >> 14 & 1;
    if (!up || dn) { pc14(4); puts_("PC14 is not free:"); putn(" up=", up); putn(" down=", dn); puts_("\r\n"); send(out, outn); return; }
    puts_("PC14 free;");
    for (u32 mode = 2; mode < 4; mode++) {            /* 2 = up to 2 MHz, 3 = up to 50 MHz */
        u32 c, rise = 0, fall = 0; pc14(mode);
        for (u32 k = 0; k < 16; k++) {
            delay_us(20); u32 a = slow_reads(1, &c); if (a > rise) rise = a;
            delay_us(20); a = slow_reads(0, &c); if (a > fall) fall = a;
        }
        putn(mode == 2 ? " slow mode: rise " : " fast mode: rise ", rise); putn(" fall ", fall); putn(" of 12 reads in ", c); puts_(" cycles;");
    }
    pc14(4); puts_("\r\n"); send(out, outn);
}
static void soft_reset(void)
{
    u32 t = CYC; while (CYC - t < 20000u * MHZ) usb_poll();
    attach(0); delay_us(100000);
    R(RCC + 0x24) |= 1u << 24; delay_us(10); R(0xE000ED0C) = 0x05FA0004;
    for (;;);
}
static void command(void)
{
    const char *p = line + 1;
    if (line[0] == 'i') {
        outn = 0; puts_("DSO-TC2 scope 0.1"); puts_((u32)command >> 24 == 8 ? " flash" : " ram"); puts_(S.hse ? " crystal" : " internal"); putn(" ppm=", S.ppm); putn(" trim=", S.trim); putn(" tuned=", S.tuned);
        putn(" resets=", S.resets); putn(" usberr=", S.usb_err); putn(" sofs=", S.sofs); putn(" reattach=", S.reattach);
        putn(" pll=", S.pll_ok); putn(" caperr=", S.cap_err); putn(" nmax=", NMAX); putn(" flags=", S.boot_flags >> 24); puts_("\r\n"); send(out, outn);
    } else if (line[0] == 't') scan_trim();
    else if (line[0] == 's') screen(p);
    else if (line[0] == 'z') pc14_test();
    else if (line[0] == 'r') soft_reset();
    else if (line[0] == 'g') { if (send(&last, sizeof last)) send((void *)BUF, last.n * 2); win_on = 0; }
    else if (line[0] == 'c' || line[0] == 'q' || line[0] == 'p') {
        struct hdr h = { { 'N', '3', '2', line[0] == 'p' ? 'p' : 'c' }, num(&p, 4096), 0, 0, 0, 0, MHZ * 1000, S.ppm };
        if (line[0] != 'p') {
            h.samp = num(&p, 1) & 7; h.ch = num(&p, 2);
            if (h.ch > 18 || !h.ch) h.ch = 2;
            if (!h.n || h.n > NMAX) h.n = NMAX;
            for (u32 a = BUF; a < BUF + h.n * 2; a += 4) R(a) = 0xDEADDEAD;
            if (line[0] == 'q') { u32 t = CYC; while (CYC - t < 30000u * MHZ) usb_poll(); }
            capture(&h); last = h;
            if (line[0] == 'q') return;
        } else {
            h.n = h.n / 2 > NMAX ? NMAX : h.n / 2;
            last.n = 0;
            for (u32 i = 0; i < h.n; i++) ((volatile u16 *)BUF)[i] = i * 40503u >> 3;
        }
        if (send(&h, sizeof h)) send((void *)BUF, h.n * 2);
        win_on = 0;
    }
}

extern u32 _data[], _data_end[], _data_load[], _bss[], _bss_end[], _stack[];
__attribute__((noreturn)) static void fault(void) { for (;;); }
__attribute__((noreturn)) void entry(void)
{
    __asm volatile("cpsid i");
    /* VTOR is left alone: it is right after a boot from flash, and writing it from SRAM reset this chip (seen 31.12.2026) */
    for (u32 *d = _data, *q = _data_load; d < _data_end;) *d++ = *q++;
    for (u32 *d = _bss; d < _bss_end;) *d++ = 0;
    R(0xE000EDFC) |= 1u << 24; CYC = 0; R(0xE0001000) |= 1;
    S.magic = 0x54433201; S.phase = 1; S.boot_flags = R(RCC + 0x24);
    ui_defaults(&ui);
    clock_init(); adc_init();
    /* the DMA error flag comes up once, in the first capture after a start (seen 31.12.2026, the data are complete, cause unknown):
       take that one here and drop it; its code stays in S.spare */
    struct hdr h = { { 0 }, 64, 0, 0, 1, 2, 0, 0 }; capture(&h); S.spare = h.err; S.captures = 0;
    S.phase = 2;
    attach(0);
    R(RCC + 0x1C) |= 1u << 23;            /* USB clock */
    CTRL = 3; delay_us(10); CTRL = 1; delay_us(10); CTRL = 0; STS = 0; BTAB = 0;
    delay_us(20000);
    attach(1); S.phase = 3;
    u32 t = CYC, seen = 0;
    for (;;) {
        usb_poll();
        if (line_ready) { command(); line_ready = 0; linen = 0; }
        /* the host may have given up while the clock was still off: once trimmed, plug in again */
        if (S.sofs != seen && S.configured) { seen = S.sofs; t = CYC; }
        else if (S.resets && !S.configured && S.tuned && S.reattach < 5 && CYC - t > 3000000u * MHZ) {
            S.reattach++; attach(0); delay_us(300000); attach(1); t = CYC;
        }
    }
}
__attribute__((section(".vectors"), used)) void *const vectors[16 + 82] = { _stack, entry, [2 ... 97] = fault };
