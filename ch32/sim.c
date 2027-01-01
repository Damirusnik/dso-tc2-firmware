/* main.c inside a model of the device, see sim.h */
#define _GNU_SOURCE
#define SIM
#ifndef PART
#define FLASH
#endif
#ifndef NAME
#define NAME "0.2 ch32 sim"
#endif
#include "main.c"
#include <ucontext.h>
static const char *dir; static uint64_t wake; static ucontext_t fw, sc; static char stack_[1 << 20];
/* the script runs beside the firmware: WAIT lets the firmware run for so long */
#define WAIT(ms) do { wake = now + (ms) * MS; swapcontext(&sc, &fw); } while (0)
#define KEY(code, ms) do { key_down = code; key_until = now + (ms) * MS; WAIT((ms) + 30); } while (0)
enum { UP = 1, DOWN = 3, TEST = 4, OK_ = 6, MENU_ = 2 };
static void ask(const char *s) { gotn = 0; strcpy(line, s); linen = strlen(s); line_ready = 1; }
static const struct hdr *answer(char kind) { const struct hdr *h = (void *)got; SIM_CHECK(gotn >= sizeof *h && !memcmp(h->magic, "N32", 3) && h->magic[3] == kind && gotn == sizeof *h + h->n * 2, "answer %c: %u bytes", kind, gotn); return h; }
static int logged(const char *hex) { int n = 0; u8 w[32]; for (const char *p = hex; *p; p += p[2] ? 3 : 2) w[n++] = strtol(p, 0, 16); for (u32 i = 0; i + n <= ulogn; i++) if (!memcmp(ulog + i, w, n)) return 1; return 0; }
static int mv(int v16) { return (int)(ui_uv(&u, &g, v16) / 1000); }
static int near2(double a, double b, double rel) { return fabs(a - b) <= fabs(b) * rel; }
static void script(void)
{
    static int i; static u32 n, f; static const struct hdr *h; static const struct info *q;
    WAIT(300);
    SIM_CHECK(!(REG(0x40010800) >> 24 & 3), "PA6 is an output: the MM32 drives this line");
    SIM_CHECK(S.mhz == 72 && (lcd_on || !(PART & 2)) && !lcd_bad && mode == (HAS_TESTER ? M_MENU : M_SCOPE), "start: %u MHz, display %d %u, mode %d", S.mhz, lcd_on, lcd_bad, mode);
#ifdef COLD
    SIM_CHECK(ulogn == 60 && awake == 2 && !memcmp(ulog, "\x10\x41\x15\x10\x49\x38", 6) && f_range == 6 && f_ac == 1 && f_khz == 1 && f_duty == 50, "packet at power-on: %u bytes", ulogn);
#endif
#if HAS_TESTER
    shot(dir, "menu");
    ulogn = 0; KEY(DOWN, 120); WAIT(150); SIM_CHECK(menu_sel == 1 && f_menu == 0 && logged("16 0F 16 38 16 0F 16 38"), "menu %d %d", menu_sel, f_menu);
    KEY(UP, 120); WAIT(150); SIM_CHECK(menu_sel == 0 && f_menu == 1 && logged("16 10 17 38"), "menu %d %d", menu_sel, f_menu);
#endif
#if PART == 7
    ulogn = 0; KEY(OK_, 120); WAIT(300); SIM_CHECK(mode == M_SCOPE && f_mode == 1 && !tester_line() && logged("15 10 16 38 15 10 16 38 15 10 16 38 15 10 16 38 15 10 16 38"), "scope %d %d", mode, f_mode);
#endif
#if HAS_SCOPE
    /* 1 kHz, 3.3 V: numbers in volts */
    SIM_CHECK(near2(m.freq_hz, 1000, .005) && near2(mv((m.hi - m.lo) * 16), 3300, .03) && abs(mv(m.mean)) < 60, "%u Hz, %d mV, mean %d", m.freq_hz, mv((m.hi - m.lo) * 16), mv(m.mean)); shot(dir, "scope");
    /* every range: command as recorded on the device, then right volts again */
    for (i = 0; i < 10; i++) {
        static const char *const rec[10] = { "12 0F 12 38", "12 10 13 38", "12 11 14 38", "12 12 15 38", "12 13 16 38", "12 14 17 38", "12 15 18 38", "12 16 19 38", "12 17 1A 38", "12 18 1B 38" };
        u.vd = i == 6 ? 5 : 6; WAIT(200); u.vd = i; ulogn = 0; sg.pp = ui_mv_div(&u) * 4; sg.off = 0; g.n = 0; WAIT(250); char t[80]; snprintf(t, sizeof t, "%s %s %s %s %s", rec[i], rec[i], rec[i], rec[i], rec[i]);
        SIM_CHECK(f_range == i && logged(t) && near2(mv((m.hi - m.lo) * 16), sg.pp, .04) && abs(mv(m.mean)) < sg.pp * .04, "range %d: %d, %d mV, mean %d", i, f_range, mv((m.hi - m.lo) * 16), mv(m.mean));
    }
    /* every time/div up to the roll: pictures keep coming, they fill the screen, the frequency is right */
    sg.pp = 3300; u.vd = 6; for (i = 0; i < 12; i++) {
        u.tb = i; sg.hz = 3e5 / ui_tb_us(&u); g.n = 0; WAIT(ui_tb_us(&u) * 64 / 1000 + 150); f = cap_seq; WAIT(ui_tb_us(&u) * 64 / 1000 + 150);
        SIM_CHECK(cap_seq > f && !S.err && g.n * 1e6 / g.rate > ui_tb_us(&u) * 11. && near2(m.freq_hz, sg.hz, .02) && near2(mv((m.hi - m.lo) * 16), 3300, .04) && abs(mv(m.mean)) < 100, "%u us/div: %u pictures, %u samples at %u/s, %u Hz, mean %d", ui_tb_us(&u), cap_seq - f, g.n, g.rate, m.freq_hz, mv(m.mean));
    }
    sg.hz = 1000;
    /* keys: UP on time, OK to volts, DOWN, hold */
    sg.pp = 3300; u.vd = 6; u.tb = 5; u.sel = 0; g.n = 0; WAIT(100);
    KEY(UP, 150); WAIT(100); SIM_CHECK(u.tb == 6, "UP: %d", u.tb);
    KEY(DOWN, 1200); WAIT(100); SIM_CHECK(u.tb == 0, "DOWN held: %d", u.tb);
    KEY(OK_, 150); WAIT(50); KEY(DOWN, 150); WAIT(150); SIM_CHECK(u.sel == T_POS && u.pos == 25, "OK, DOWN: %d %d", u.sel, u.pos); u.pos = 0; KEY(OK_, 150); WAIT(50); KEY(DOWN, 150); WAIT(150); SIM_CHECK(u.sel == T_VOLT && u.vd == 5 && f_range == 5, "OK, OK, DOWN: %d %d", u.sel, u.vd); u.sel = T_VOLT;
    KEY(TEST, 150); WAIT(100); SIM_CHECK(!u.run, "TEST"); f = cap_seq; WAIT(300); SIM_CHECK(f == cap_seq, "captures while stopped"); KEY(TEST, 150); WAIT(200); SIM_CHECK(u.run && cap_seq > f, "TEST again");
#if PART == 7
    KEY(TEST, 1000); WAIT(100); SIM_CHECK(u.layout == BIG && u.run, "TEST long: %d", u.layout); u.layout = PANEL;
#endif
#if HAS_AUTO
    /* AUTO key */
    for (i = 0; i < 8; i++) {
        static const struct { double hz, pp; int kind; } a[8] = { { 1000, 3300, 1 }, { 50000, 120, 2 }, { 100, 22000, 1 }, { 200000, 1000, 1 }, { 47, 60, 2 }, { 9000, 45000, 2 }, { 450000, 1000, 2 }, { 250, 3300, 1 } };
        sg.hz = a[i].hz; sg.pp = a[i].pp; sg.kind = a[i].kind; u.sel = 0; KEY(MENU_, 150); WAIT(2500); double d = sg.pp / ui_mv_div(&u), p = sg.hz * ui_tb_us(&u) * 1e-5;
        SIM_CHECK(auto_step < 0 && d > 1.9 && d < 6.5 && p > 1.5 && (p < 10.1 || !u.tb) && near2(m.freq_hz, sg.hz, .02) && near2(mv((m.hi - m.lo) * 16), sg.pp, .06), "AUTO %.0f Hz %.0f mV: %d mV/div, %u us/div, %u Hz, %d mV, step %d", sg.hz, sg.pp, ui_mv_div(&u), ui_tb_us(&u), m.freq_hz, mv((m.hi - m.lo) * 16), auto_step);
    }
#if HAS_AUTO
    /* an exact multiple of the rate that AUTO starts with: every sample hits the same place, it looks like a direct voltage */
    u.tb = 8; u.pos = 0; WAIT(400); sg.kind = 2; sg.pp = 1000; sg.off = 0; sg.hz = floor(300000. / g.rate) * g.rate; u.sel = 0; KEY(MENU_, 150); WAIT(3000); SIM_CHECK(auto_step < 0 && near2(m.freq_hz, sg.hz, .02) && near2(mv((m.hi - m.lo) * 16), 1000, .06), "AUTO at %.0f Hz, multiple of the slow rate: %u Hz, %d mV", sg.hz, m.freq_hz, mv((m.hi - m.lo) * 16));
    sg.kind = 1; sg.pp = 0; sg.off = 5000; u.ac = 0; u.sel = 0; KEY(MENU_, 150); WAIT(3000); SIM_CHECK(auto_step < 0 && u.tb == 7 && near2(mv(m.mean), 5000, .03), "AUTO on a direct voltage: %d mV, time %d, step %d", mv(m.mean), u.tb, auto_step); u.ac = 1;
#endif
    /* direct voltage, DC and AC */
    sg.kind = 1; sg.pp = 0; sg.off = 5000; u.vd = 7; u.ac = 0; u.tb = 7; u.pos = 0; WAIT(300); SIM_CHECK(f_ac == 0 && near2(mv(m.mean), 5000, .02), "DC: %d mV", mv(m.mean)); u.ac = 1; WAIT(300); SIM_CHECK(f_ac == 1 && abs(mv(m.mean)) < 50, "AC: %d mV", mv(m.mean));
    /* zero calibration takes the offsets of the ranges away */
    sg.pp = sg.off = 0; ask("z"); WAIT(2500); answer('z'); for (i = 0; i < 10; i++) SIM_CHECK(abs(zero[i] - ZERO - zero_err[i]) <= 1, "zero %d: %d", i, zero[i] - ZERO); SIM_CHECK(f_range == 7, "range after the calibration");
    sg.pp = 40000; sg.hz = .2; sg.off = 30000; ask("z"); WAIT(2500); h = answer('z'); SIM_CHECK(h->err == 1 && abs(zero[0] - ZERO - zero_err[0]) <= 1, "calibration with a signal must be refused");
    /* generator into the input */
    sg.kind = 3; u.vd = 7; u.tb = 4; ask("g 8 30"); WAIT(400); answer('g'); SIM_CHECK(f_khz == 8 && f_duty == 30 && near2(m.freq_hz, 8000, .01) && abs((int)m.duty - 30) < 2 && near2(mv((m.hi - m.lo) * 16), 5000, .03) && logged("10 17 18 38") && logged("11 2D 2F 38"), "generator: %d kHz %d %%, %u Hz", f_khz, f_duty, m.freq_hz);
#endif
#if HAS_SLOW
    /* NORMAL: one pulse a second is caught, in the middle; SINGLE stops after it */
    sg.kind = 4; sg.pp = 3000; sg.off = 0; u.vd = 6; u.tb = 5; u.mode = NORMAL; u.level_auto = 0; u.level = 150; g.n = 0; f = cap_seq; WAIT(4300); n = cap_seq - f;
    SIM_CHECK(n >= 4 && n <= 5 && m.trig > (int)g.n / 3 && m.trig < (int)g.n * 2 / 3 && abs(g.s[m.trig] - g.zero - 150) < 160, "NORMAL: %u events in 4.3 s, trigger at %d of %u", n, m.trig, g.n); WAIT(300); { int hit = 0; for (int y = 20; y < 100; y++) for (int x = 60; x < 200; x++) hit += lcd[y][x] == palette[6]; SIM_CHECK(u.waiting && hit > 30, "the last event is gone from the screen: %d dots", hit); } shot(dir, "normal");
    u.mode = SINGLE; WAIT(1500); SIM_CHECK(!u.run && m.trig > 0, "SINGLE: run %d", u.run); WAIT(1300 - now / MS % 1000); /* between two pulses */ KEY(TEST, 100); WAIT(200); SIM_CHECK(u.run && u.waiting, "SINGLE waits: %d %d", u.run, u.waiting); shot(dir, "waiting");
    u.fall = 1; u.run = 1; WAIT(1500); SIM_CHECK(!u.run && m.trig > 2 && g.s[m.trig - 2] > g.s[m.trig + 2], "falling edge");
    /* the signal goes while the computer asks for data all the time: it waits all the same, and the picture comes back with the signal */
    sg.kind = 1; sg.hz = 1000; u.fall = 0; u.mode = NORMAL; u.run = 1; u.level_auto = 1; for (i = 0; i < 15; i++) { ask("d"); WAIT(20); answer('d'); } SIM_CHECK(!u.waiting, "signal there, but waiting");
    sg.pp = 0; for (i = 0; i < 15; i++) { ask("d"); WAIT(20); answer('d'); } SIM_CHECK(u.waiting, "signal gone, window open: not waiting"); sg.pp = 3000; for (i = 0; i < 15; i++) { ask("d"); WAIT(20); answer('d'); } SIM_CHECK(!u.waiting, "signal back, still waiting");
    /* back to the automatic level from one that is out of reach */
    sg.kind = 1; sg.hz = 1000; u.fall = 0; u.mode = AUTO; u.run = 1; u.level_auto = 1; WAIT(300); u.mode = NORMAL; ask("d HHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHHH"); WAIT(400); f = cap_seq; WAIT(300); SIM_CHECK(u.waiting && cap_seq == f && m.level > m.hi, "level out of reach: %d %u", u.waiting, cap_seq - f);
    ask("d h"); WAIT(400); SIM_CHECK(!u.waiting && cap_seq > f + 2 && abs(m.level - (m.hi + m.lo) / 2) < 12, "automatic level again: waiting %d, %u events, level %d", u.waiting, cap_seq - f, m.level);
    /* roll */
    u.mode = AUTO; u.run = 1; u.fall = 0; u.level_auto = 1; sg.kind = 2; sg.hz = 3; sg.pp = 4000; u.tb = 13; redraw = 1; WAIT(5000); SIM_CHECK(ui_rolls(&u) && near2(mv((m.hi - m.lo) * 16), 4000, .05), "roll: %d mV", mv((m.hi - m.lo) * 16)); shot(dir, "roll");
    ask("d"); WAIT(200); h = answer('d'); q = (void *)(h + 1); SIM_CHECK(q->roll == 1 && q->n == 248 && gotn == sizeof *h + sizeof *q + 2 * 248, "roll data: %u columns, %u bytes", q->n, gotn);
    {   /* 3 Hz, 4 V: 118 mV in a column of 3 ms at most, 4 rows; no steps and no jumps between neighbours */
        const u8 *a = (void *)(q + 1), *b = a + 248; int steps = 0, jumps = 0, holes = 0, rows = 32 * 2 * M_PI * 3 * 2 * ui_tb_us(&u) / 32e6 + 3;
        for (u32 k = 0; k < 247; k++) { u32 x = (q->head + 1 + k) % 248, y = (x + 1) % 248; if (a[x] > b[x]) { holes++; continue; } steps += b[x] - a[x] > rows; if (k < 246 && a[y] <= b[y]) jumps += a[y] > b[x] + 2 || a[x] > b[y] + 2; }
        SIM_CHECK(!steps && !jumps && holes <= 6 && !S.lost, "roll: %d steps, %d jumps, %d holes, %u times late", steps, jumps, holes, S.lost);
    }
    KEY(DOWN, 100); u.tb = 5; u.sel = 0; sg.hz = 1000; WAIT(300); SIM_CHECK(near2(m.freq_hz, 1000, .01), "back from roll: %u Hz", m.freq_hz);
#endif
    /* the computer: data, screen, keys, stream, pattern, text */
    sg.kind = 2; sg.hz = 1000; sg.pp = 2000; u.tb = 5; u.vd = 6; u.ac = 1; u.run = 1; u.mode = AUTO; WAIT(200);
    ask("d >+"); WAIT(300); h = answer('d'); q = (void *)(h + 1); SIM_CHECK(u.tb == 6 && u.vd == 5, "keys from the computer: %d %d", u.tb, u.vd); ask("d"); WAIT(100); h = answer('d'); q = (void *)(h + 1); SIM_CHECK(q->n == g.n && q->mv_div == 500 && q->tb_us == 500 && q->mode == M_SCOPE && near2(q->freq_hz, 1000, .01), "data: %u samples, %u Hz", q->n, q->freq_hz);
    ask("s"); WAIT(300); h = answer('s'); SIM_CHECK(h->n == 19216, "screen");
    { const u8 *p = (u8 *)(h + 1) + 32; const u16 *pal = (u16 *)(h + 1); int d = 0; if (gotn > 38400) for (int y = 0; y < HT; y++) for (int x = 0; x < W; x++) d += pal[x & 1 ? p[(y * W + x) / 2] & 15 : p[(y * W + x) / 2] >> 4] == lcd[y][x]; SIM_CHECK(d > W * HT * .8, "screen on USB and on the display differ: %d", d); }
#if HAS_STREAM
    ask("w 6 2 16 200"); WAIT(1500); h = (void *)got; SIM_CHECK(gotn == 2 * sizeof *h + 200 * 64 && h->magic[3] == 'w' && h->cycles == 84 * 6, "stream: %u bytes", gotn);
    h = (void *)(got + gotn - sizeof *h); SIM_CHECK(h->magic[3] == 'e' && h->n == 200 && !h->err, "end of the stream: %u blocks, error %u", h->n, h->err);
#endif
#if PART != 4
    ask("p 9000"); WAIT(200); h = answer('p'); { const u16 *b = (u16 *)(h + 1); int d = 0; for (u32 k = 0; k < h->n; k++) d += b[k] != (u16)(k * 40503u >> 3); SIM_CHECK(!d && h->n == 4500, "pattern: %d wrong", d); }
#endif
    ask("i"); WAIT(100); SIM_CHECK(gotn > (PART == 7 ? 80 : 20) && !memcmp(got, "DSO-TC2 0.2", 11) && got[gotn - 1] == '\n', "text");
#endif
#if PART == 7
    /* settings survive a restart */
    u.tb = 8; u.vd = 4; u.x10 = 1; gen.khz = 33; KEY(OK_, 100); WAIT(2600); SIM_CHECK(last_rec() >= 0, "nothing saved"); u.tb = 2; u.vd = 2; u.x10 = 0; gen.khz = 5; load(); SIM_CHECK(u.tb == 8 && u.vd == 4 && u.x10 && gen.khz == 33 && abs(zero[3] - ZERO - zero_err[3]) <= 1, "loaded: %d %d %d %d", u.tb, u.vd, u.x10, gen.khz);
    for (i = 0; i < 40; i++) { u.tb = i % 9; save(); u.tb = 3; load(); SIM_CHECK(u.tb == i % 9, "save %d: %d", i, u.tb); }
    flashmem[32 * last_rec() + 3] ^= 4; u.tb = 7; gen.khz = 9; load(); SIM_CHECK(u.tb == 7 && gen.khz == 9, "damaged record taken"); u.x10 = 0;
    /* menu: generator page, zero page, tester */
    KEY(MENU_, 1000); WAIT(200); SIM_CHECK(mode == M_MENU, "MENU long: %d", mode);
    menu_sel = 2; KEY(OK_, 100); WAIT(100); i = gen.khz; KEY(UP, 100); WAIT(200); SIM_CHECK(mode == M_GEN && gen.khz == i + 1 && f_khz == i + 1, "generator page %d %d %d", mode, gen.khz, f_khz); shot(dir, "generator"); KEY(MENU_, 100); WAIT(100);
    sg.pp = 0; sg.kind = 0; menu_sel = 3; KEY(OK_, 100); WAIT(100); SIM_CHECK(mode == M_ZERO, "zero page"); KEY(OK_, 100); WAIT(3000); SIM_CHECK(zero_step == 2, "calibration from the menu: %d", zero_step); shot(dir, "zero"); KEY(MENU_, 100); WAIT(100);
#endif
#if HAS_TESTER
    menu_sel = 1; ulogn = 0; f = S.pages; KEY(OK_, 100); WAIT(150); SIM_CHECK(mode == M_TESTER && tester_line() && f_mode == 0 && logged("15 0F 15 38"), "tester: %d %d", mode, f_mode);
    WAIT(400); SIM_CHECK(S.pages == f + 1 && bat_mv == 3790, "first page: %u, battery %d", S.pages - f, bat_mv); shot(dir, "testing"); WAIT(1700); SIM_CHECK(S.pages == f + 2 && !S.page_err && !spi_lost, "result: %u pages, %u errors, %d bytes lost", S.pages - f, S.page_err, spi_lost); shot(dir, "resistor");
    ask("t 0"); WAIT(50); h = answer('t'); SIM_CHECK(h->ch == 1259 && !memcmp(h + 1, spi, 1259), "page to the computer: %u bytes", h->ch); { static char t[20]; snprintf(t, sizeof t, "t %u", h->cycles); ask(t); } WAIT(50); h = answer('t'); SIM_CHECK(h->n == 0, "same page sent twice");
    { static const char *const more[] = { "parts/006.bin", "parts/008.bin", "parts/010.bin", "parts/014.bin", "parts/018.bin", "parts/004.bin", "buttons/001.bin", "buttons/002.bin", "buttons/003.bin" };
      for (i = 0; i < 9; i++) { f = S.pages; page_send(more[i]); WAIT(200); char t[20]; SIM_CHECK(S.pages == f + 1 && !S.page_err, "%s: %u pages, %u errors", more[i], S.pages - f, S.page_err); snprintf(t, sizeof t, "page%d", i); shot(dir, t); } }
    spin = 700; spik = 0; spi_t0 = now; f = S.pages; WAIT(300); SIM_CHECK(S.pages == f + 1 && S.page_err >= 1, "broken-off page"); page_send("parts/002.bin"); WAIT(200); SIM_CHECK(S.pages == f + 2 && spi_lost == 0, "page after a broken one");
    ask("d"); WAIT(50); { const struct info *z = (void *)(answer('d') + 1); SIM_CHECK(z->mode == M_TESTER && z->n == 0, "data in the tester"); }
#if PART == 7
    ulogn = 0; ask("o 1"); WAIT(300); answer('o'); SIM_CHECK(mode == M_TESTER && !ulogn, "the tester is left only with POWER: %d, %u bytes", mode, ulogn);
#endif
#endif
    SIM_CHECK(!lcd_bad, "display: %u bad settings", lcd_bad);
    SIM_CHECK(!(REG(0x40010800) >> 24 & 3), "PA6 is an output: the MM32 drives this line");
    printf("%s, %d failures, %.0f s of device time\n", sim_bad ? "FAILED" : "sim ok", sim_bad, now / 72e6); sim_done = 1; swapcontext(&sc, &fw);
}
static int sim_running(void)
{
    mm32_tester();
    if (pty >= 0) return 1;
    if (now >= wake) swapcontext(&fw, &sc);
    return !sim_done;
}
int main(int c, char **v)
{
    memset(flashmem, 0xFF, sizeof flashmem); REG(0x40010C0C) = 0;
    if (c > 1 && !strcmp(v[1], "--pty")) {
        struct termios t; pty = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK); grantpt(pty); unlockpt(pty); tcgetattr(pty, &t); cfmakeraw(&t); tcsetattr(pty, TCSANOW, &t);
        int keep = open(ptsname(pty), O_RDWR | O_NOCTTY); tcgetattr(keep, &t); cfmakeraw(&t); tcsetattr(keep, TCSANOW, &t); printf("%s\n", ptsname(pty)); fflush(stdout); clock_gettime(CLOCK_MONOTONIC, &wall0);
        sg.hz = 1000; sg.pp = 3300; if (c > 2) result = v[2];
    } else if (c > 1 && !strcmp(v[1], "--test")) {
        dir = c > 2 ? v[2] : 0; getcontext(&sc); sc.uc_stack.ss_sp = stack_; sc.uc_stack.ss_size = sizeof stack_; sc.uc_link = &fw; makecontext(&sc, script, 0);
    } else return 2;
    run(); return sim_bad != 0;
}
