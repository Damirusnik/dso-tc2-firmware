/* The DSO-TC2 around main.c, on the computer: registers of the CH32, display, analog input, the MM32 (ranges, keys, tester pages).
 *   sim --test [PICTURES_DIR]     scripted run with checks          sim --pty   serial port for pc.py (TC2_PORT=... pc.py live)
 * A model is no proof: it repeats what was measured on the device, timing of the drawing code is not in it. */
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
static volatile u32 *reg(u32 a);
#define R(a) (*reg(a))
#define HW(p) ((u32)(uintptr_t)(p))       /* linked without PIE: the addresses fit into 32 bits */
#define NOP2() (void)0
#ifndef SIMCAP
#define SIMCAP 7420
#endif
u32 _bss[1], _bss_end[1]; static u16 capmem[SIMCAP + 1]; 
#define _cap capmem
#define _cap_end (capmem + SIMCAP)
static u8 flashmem[1024] __attribute__((aligned(1024)));
#define PAGE ((u32)(uintptr_t)flashmem)

static u32 regs[0x1000], *last; static u32 last_a, last_v; static uint64_t now, cyc0; static int sim_bad, sim_done;
static u32 slot(u32 a) { static u32 key[0x1000]; u32 h = (a * 2654435761u) >> 20; while (key[h] && key[h] != a) h = (h + 1) & 0xFFF; key[h] = a; return h; }
#define REG(a) regs[slot(a)]
#define MS (72000ull)
#define SIM_CHECK(c, ...) do { if (!(c)) { sim_bad++; printf("FAIL line %d at %.0f ms: ", __LINE__, now / 72e3); printf(__VA_ARGS__); puts(""); } } while (0)

/* ---------- signal: what comes into the socket, millivolts ---------- */
static struct { int kind; double hz, pp, off, duty; } sg = { 1, 1000, 3300, 0, .5 };       /* 0 open input, 1 square, 2 sine, 3 generator, 4 one pulse a second */
static int f_range, f_ac, f_khz, f_duty, f_mode = 1, f_menu = -1; static const int zero_err[10] = { 9, 7, 5, 3, 2, 1, 0, -1, -2, -3 };
static double volts(double t)
{
    double p = t * sg.hz, f = p - floor(p), v = 0;
    if (sg.kind == 1) v = f < sg.duty ? sg.pp / 2 : -sg.pp / 2;
    if (sg.kind == 2) v = sg.pp / 2 * sin(2 * M_PI * p);
    if (sg.kind == 3) { p = t * 1000 * (f_khz ? f_khz : 1); f = p - floor(p); v = f * 100 < f_duty ? 2500 : -2500; if (!f_ac) v += 2500; return v; }
    if (sg.kind == 4) v = t - floor(t) < .0005 ? sg.pp : 0;
    return v + (f_ac ? 0 : sg.off);
}
static u16 sample(uint64_t t)
{
    static const int div[10] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 }; static u32 r = 1; r = r * 1103515245 + 12345;
    double c = ZERO + zero_err[f_range] + volts(t / 72e6) * GAIN / div[f_range] + (r >> 16 & 7) / 2. - 2;
    return c < 0 ? 0 : c > 4095 ? 4095 : (u16)c;
}

/* ---------- display ---------- */
static u16 lcd[HT][W]; static int lx1, lx2, ly1, ly2, lx, ly, lc, lk, lcd_on; static u32 wrx, dcx = 1, lcd_px, lcd_bad;
static void lcd_write(u32 v)
{
    static int a[4]; v &= 0xFFFF;
    if (!dcx) { lc = v; lk = 0; if (v == 0x2C) { lx = lx1; ly = ly1; } if (v == 0x29) lcd_on = 1; return; }
    if (lc == 0x2A || lc == 0x2B) { if (lk < 4) a[lk++] = v; if (lk == 4) { if (lc == 0x2A) lx1 = a[0] << 8 | a[1], lx2 = a[2] << 8 | a[3]; else ly1 = a[0] << 8 | a[1], ly2 = a[2] << 8 | a[3]; if (lx2 >= W || ly2 >= HT) lcd_bad++; } }
    else if (lc == 0x2C) { lcd_px++; if (lx < W && ly < HT) lcd[ly][lx] = v; if (++lx > lx2) { lx = lx1; if (++ly > ly2) ly = ly1; } }
    else if (lc == 0x36 && v != 0xA0) lcd_bad++; else if (lc == 0x3A && v != 0x55) lcd_bad++;
}
static void shot(const char *dir, const char *name)
{
    if (!dir) return;
    char p[300]; snprintf(p, sizeof p, "%s/%s.565", dir, name); FILE *f = fopen(p, "wb"); if (f) { fwrite(lcd, 2, W * HT, f); fclose(f); }
}

/* ---------- MM32: takes the commands, gives the key codes, sends the tester pages ---------- */
#ifdef COLD
static int awake;                         /* after a reset the MM32 does nothing, not even keys, until it has the settings twice in a row (seen on the device) */
#else
static int awake = 2;
#endif
static int ok_line, test_line;                                /* text from the CH32: the MM32 waits for "ok" before every page */
static u8 ulog[4096]; static u32 ulogn; static uint64_t uart_free; static int key_down; static uint64_t key_until;
static void mm32_take(u8 b)
{
    static u8 w[6]; static int n; if (ulogn < sizeof ulog) ulog[ulogn++] = b;
    if (n < 6) w[n++] = b; else { memmove(w, w + 1, 5); w[5] = b; }
    static char text[8]; memmove(text, text + 1, 7); text[7] = b;
    if (!memcmp(text + 4, "ok\r\n", 4)) ok_line = 1;
    if (!memcmp(text + 2, "test\r\n", 6)) test_line = 1;
    /* commands: one look in every 20 bytes, at the last one in them; not if more than one has the end mark inside (found on the device 01.01.2027) */
    static u8 ring[20]; static int count; memmove(ring, ring + 1, 19); ring[19] = b;
    if (awake >= 2 && ++count >= 20) {
        int ends = 0, e = 19; count = 0; for (int i = 0; i < 20; i++) ends += ring[i] == 0x38;
        while (e > 3 && ring[e] != 0x38) e--;
        u8 *q = ring + e - 3; int c = q[0] - 15, v = q[1] - 15;
        if (ends <= 6 && e > 3) {
            if ((u8)(q[0] + q[1] - 15) != q[2]) SIM_CHECK(0, "bad command %02x %02x %02x", q[0], q[1], q[2]);
            else if (c == 1) f_khz = v; else if (c == 2) f_duty = v; else if (c == 3) { if (v < 10) f_range = v; } else if (c == 4) f_ac = v; else if (c == 6) f_mode = v; else if (c == 7) f_menu = v; else SIM_CHECK(0, "command %d", c);
        }
    }
    if (b != 0x38) return;
    if (n == 6 && (u8)(w[0] + w[1] + w[2] + w[3] - 45) == w[4] && w[2] - 15 < 10 && w[3] - 15 < 2) { if (awake < 2 && ++awake < 2) { n = 0; return; } f_khz = w[0] - 15; f_duty = w[1] - 15; f_range = w[2] - 15; f_ac = w[3] - 15; count = 0; }
    else if (awake < 2) awake = 0;
    n = 0;
}
static u8 spi[20000]; static u32 spin, spik; static uint64_t spi_t0, tester_t; static int tester_step, spi_lost; static const char *result = "parts/002.bin";
static const char *const DATA = "/projects/fnirsi-tc2-la-2026-12-29/";      /* pages of the MM32 recorded on the device; not in the repository, without them the tester stays empty and its tests are left out */
static int have_pages(void) { char p[300]; snprintf(p, sizeof p, "%s%sparts/001.bin", getenv("HOME"), DATA); return !access(p, R_OK); }
static void page_send(const char *name) { char p[300]; snprintf(p, sizeof p, "%s%s%s", getenv("HOME"), DATA, name); FILE *f = fopen(p, "rb"); if (!f) return; spin = fread(spi, 1, sizeof spi, f); fclose(f); spik = 0; spi_t0 = now; }
static int tester_line(void) { return f_mode == 0; }
static void mm32_tester(void)
{
    static int was; int on = tester_line();
    static uint64_t wait_t;
    if (on && !was) { tester_t = now + 200 * MS; tester_step = 1; ok_line = test_line = 0; wait_t = now; }
    if (on && tester_step == 1) SIM_CHECK(now < wait_t + 1900 * MS, "the MM32 hangs: no ok");
    if (!on) tester_step = 0;
    was = on;
    if (tester_step == 1 && now > tester_t && ok_line && test_line) { ok_line = 0; page_send("parts/001.bin"); tester_step = 2; tester_t = now + 1500 * MS; }
    if (tester_step == 2 && now > tester_t && ok_line) { ok_line = 0; page_send(result); tester_step = 3; }
}

/* ---------- time passes: samples and SPI bytes arrive ---------- */
static u32 a_on, a_per, a_n, a_k, a_circ; static uint64_t a_t; static u16 *a_buf; static u32 s_on, s_n, s_k; static u8 *s_buf;
static void advance(void)
{
    while (a_on && now >= a_t + a_per) {
        a_t += a_per; u16 v = sample(a_t); u32 *sr = &REG(0x40012400);
        if (v > REG(0x40012424) || v < REG(0x40012428)) *sr |= 1;
        a_buf[a_k++] = v; if (a_k == a_n) { a_k = 0; if (!a_circ) { a_on = 0; REG(0x4002000C) = 0; return; } }
        REG(0x4002000C) = a_n - a_k;
    }
    while (spik < spin && now >= spi_t0 + 72 * (uint64_t)(spik + 1) * 50 / 3) { if (s_on && s_k < s_n && REG(0x40013000) & 0x40) { s_buf[s_k++] = spi[spik]; REG(0x40020020) = s_n - s_k; } else spi_lost++; spik++; }
}
static void written(u32 a, u32 v, u32 old)
{
    if (a == 0x40011010) {                /* PC13..15 */
        if (v >> 13 & 1) dcx = 1;
        if (v >> 29 & 1) dcx = 0;
        if (v >> 30 & 1) wrx = 0;
        if (v >> 14 & 1) { if (!wrx) lcd_write(REG(0x40010C0C)); wrx = 1; }
    } else if (a == 0x40010810) { REG(0x4001080C) = (REG(0x4001080C) | (v & 0xFFFF)) & ~(v >> 16); }
    else if (a == 0x40013804 && v != 0xFFFFFFFF) { uart_free = (uart_free > now ? uart_free : now) + 75000; mm32_take(v); SIM_CHECK(REG(0x40013808) == 7500, "baud rate"); }
    else if (a == 0xE0001004 && v != old) cyc0 = now - v;
    else if (a == 0x40012400) REG(a) = old & v;
    else if (a == 0x40020008) { a_on = 0; if (v & 1 && !(old & 1)) { a_n = REG(0x4002000C); a_k = 0; a_circ = v >> 5 & 1; a_buf = (u16 *)(uintptr_t)REG(0x40020014); } }
    else if (a == 0x40012408 || a == 0x40000400) {
        u32 cr = REG(0x40012408), smp = REG(0x40012410) >> 3 & 7, sel = cr >> 17 & 7, go = REG(0x40020008) & 1 && cr & 1 && cr & 0x100 && cr >> 20 & 1;
        static const u8 cy[8] = { 14, 20, 26, 41, 54, 68, 84, 252 };
        if (go && sel == 7 && cr >> 22 & 1) { a_per = cy[smp] * 2 * ((REG(0x40021004) >> 14 & 3) + 1); a_on = 1; a_t = now; REG(a) &= ~(1u << 22); }
        else if (go && sel == 4 && REG(0x40000400) & 1) { a_per = (REG(0x40000428) + 1) * (REG(0x4000042C) + 1); if (!a_on) a_t = now; a_on = 1; }
        else a_on = 0;
    } else if (a == 0x4002001C) { s_on = v & 1; if (v & 1 && !(old & 1)) { s_n = REG(0x40020020); s_k = 0; s_buf = (u8 *)(uintptr_t)REG(0x40020028); } }
    else if (a == 0x40022010 && v == 0x42) { SIM_CHECK(REG(0x40022014) == PAGE, "erase address"); memset(flashmem, 0xFF, 1024); }
}
static struct timespec wall0;
static volatile u32 *reg(u32 a)
{
    if (last && (*last != last_v || last_a == 0x40012408 || last_a == 0x40013804)) { u32 v = *last, *l = last; last = 0; written(last_a, v, last_v); if (last_a == 0x40011010 || last_a == 0x40010810) *l = 0; }
    now += a == 0xE0001004 ? 12 : 6; advance();
    if (a >= PAGE && a < PAGE + 1024) return last = 0, (volatile u32 *)(uintptr_t)a;
    u32 *p = &REG(a);
    switch (a) {
    case 0xE0001004: *p = (u32)(now - cyc0); break;
    case 0x40021000: *p = (*p & ~(1u << 25 | 1u << 17)) | (*p >> 24 & 1) << 25 | (*p >> 16 & 1) << 17; break;
    case 0x40021004: *p = (*p & ~12u) | (*p & 3) << 2; break;
    case 0x40010808: { u32 c = awake < 2 ? 7 : now < key_until ? key_down : 0; *p = (c >> 2 & 1) << 5 | (c >> 1 & 1) << 7 | (c & 1) << 4; if (tester_line()) *p = 0x10; break; }
    case 0x40013800: *p = uart_free > now + 75000 ? 0 : 0xC0; break;
    case 0x40013804: *p = 0xFFFFFFFF; break;
    case 0x40022000 + 0x0C: *p = 0; break;
    }
    last = p; last_a = a; last_v = *p; return p;
}

/* ---------- USB: a pseudo terminal, or the test itself ---------- */
enum { E1T = 0xC0, TX_VALID = 0x30 };
static u32 pmem[0x200]; 
#define PM(o) pmem[(o) & 0x1FF]
static volatile u32 ep1_busy, bus_epoch; static char line[48]; static u32 linen, line_ready;
static int pty = -1; static u8 *got; static u32 gotn, gotcap;
static void usb_out(const u8 *p, u32 n)
{
    if (pty >= 0) { while (n) { ssize_t k = write(pty, p, n); if (k <= 0) { usleep(200); continue; } p += k; n -= k; } return; }
    if (gotn + n > gotcap) got = realloc(got, gotcap = (gotn + n) * 2);
    if (n) memcpy(got + gotn, p, n);
    gotn += n;
}
static int send_part(const void *v, u32 n, u32 zlp) { (void)zlp; usb_out(v, n); S.tx += n; now += n * 200ull; return 1; }
static int send(const void *v, u32 n) { return send_part(v, n, 0); }
static void ep_tx(u32 n, u32 st) { u8 b[64]; (void)n; (void)st; for (int i = 0; i < 64; i++) b[i] = pmem[(E1T + (i & ~1)) & 0x1FF] >> (i & 1) * 8; usb_out(b, 64); now += 4000; ep1_busy = 0; }
static int usb_go(u32 n, u32 ep) { if (!S.configured || ep != bus_epoch) return 0; PM(10) = n; ep1_busy = 1; ep_tx(1, TX_VALID); return 1; }
static void usb_start(void) { }
static void line_done(void) { linen = 0; line_ready = 0; }
static void usb_poll(void)
{
    static u32 k; S.configured = 1; mm32_tester(); if (pty < 0 || ++k % 64) return;
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); double w = t.tv_sec - wall0.tv_sec + (t.tv_nsec - wall0.tv_nsec) * 1e-9, s = now / 72e6;
    if (s > w + .002) usleep((s - w) * 1e6); else if (s < w - .3) now += (uint64_t)((w - s - .1) * 72e6);
    char c; while (!line_ready && read(pty, &c, 1) == 1) { S.rx++; if (c == '\n' || c == '\r') { if (linen) { line[linen] = 0; line_ready = 1; }
        if (linen && *line == '~') { double f, pp, off; int k; if (sscanf(line + 1, "%d %lf %lf %lf", &k, &f, &pp, &off) == 4) sg.kind = k, sg.hz = f, sg.pp = pp, sg.off = off;
#ifndef TXT
            if (sscanf(line + 1, " lang %d", &k) == 1) ui_lang = k % LANGS;
#endif
            linen = line_ready = 0; } }      /* mock.py changes the signal and the language */
        else if (linen < sizeof line - 1) line[linen++] = c; }
}
