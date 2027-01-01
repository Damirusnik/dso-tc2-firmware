/* Tests and pictures on the computer.  host --selftest   host OUT.565 KEYS [samples.u16 rate]   host OUT.565 menu N | gen KHZ DUTY SEL | note */
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t s[70000]; static uint8_t full[HT][W]; static int bad;
static const int N = 5000;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static void keep(void) { for (int y = 0; y < STRIP; y++) for (int x = 0; x < W; x++) { int b = fb[(y * W + x) / 2]; full[ui_top + y][x] = x & 1 ? b & 15 : b >> 4; } }
#define WHOLE(call) do { for (ui_top = 0; ui_top < HT; ui_top += STRIP) { call; keep(); } } while (0)
static void draw(const struct ui *u, const struct sig *g, const struct meas *m) { WHOLE(ui_draw(u, g, m)); }
/* the analog input: millivolts -> code, with the ends of the converter; seconds per sample from rate */
static uint16_t adc(const struct ui *u, double mv) { double c = ZERO + mv * GAIN / ui_mv_div(u); return c < 0 ? 0 : c > 4095 ? 4095 : (uint16_t)lrint(c); }
enum { SINE, SQUARE, DC, PULSE };
static struct sig make(const struct ui *u, int kind, double hz, double mv, double off, double duty, double noise, int n)
{
    double span = ui_tb_us(u) * 10e-6 * 1.6, rate = n / span; if (rate > 2571428) rate = 2571428;
    struct sig g = { s, n, (uint32_t)rate, ZERO, GAIN };
    for (int i = 0; i < n; i++) {
        double p = hz * i / rate + .123, f = p - floor(p), v = kind == SINE ? sin(2 * M_PI * p) * mv / 2 : kind == DC ? 0 : f < duty ? mv / 2 : -mv / 2;
        s[i] = adc(u, v + off + noise * ((rand() % 2001) / 1000. - 1));
    }
    return g;
}
static int near_(double a, double b, double rel) { return fabs(a - b) <= fabs(b) * rel + 1e-9; }
static int colour(int x0, int y0, int x1, int y1, int c) { int n = 0; for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) n += full[y][x] == c; return n; }

static int selftest(void)
{
    static const char *const U[4] = { "a", "b", "c", "d" }; char t[32]; struct ui u; struct meas m; struct sig g;
    static const struct { uint32_t v; const char *t; } val[] = { { 0, "0 a" }, { 999, "999 a" }, { 1000, "1,00 b" }, { 9994, "9,99 b" }, { 9996, "10,0 b" }, { 99949, "99,9 b" }, { 99960, "100 b" }, { 999499, "999 b" }, { 999500, "1,00 c" }, { 4290000000u, "4,29 d" } };
    for (unsigned i = 0; i < sizeof val / sizeof *val; i++) { ui_value(t, val[i].v, U); CHECK(!strcmp(t, val[i].t), "%u -> %s", val[i].v, t); }
    /* every range and time/div, sine and square: volts, frequency, duty, mean, rms, place of the trigger */
    for (int vd = 0; vd < 10; vd++) for (int tb = 0; tb < 12; tb++) for (int kind = SINE; kind <= SQUARE; kind++) for (int fall = 0; fall < 2; fall++) {
        ui_defaults(&u); u.vd = vd; u.tb = tb; u.fall = fall; double div = ui_mv_div(&u), T = ui_tb_us(&u) * 10e-6, hz = 3.7 / T, pp = 4 * div, off = .5 * div;
        g = make(&u, kind, hz, pp, off, .3, .03 * div, N); if (hz > g.rate / 8.) continue;
        measure(&u, &g, &m); double uv = 1000.;
        CHECK(near_(m.freq_hz, hz, .01) || fabs(m.freq_hz - hz) < 1, "vd %d tb %d kind %d: %u Hz, not %.1f", vd, tb, kind, m.freq_hz, hz);
        CHECK(near_(ui_uv(&u, &g, (m.hi - m.lo) * 16) / uv, pp, .05), "vd %d tb %d: p-p %f", vd, tb, ui_uv(&u, &g, (m.hi - m.lo) * 16) / uv);
        double mean = off + (kind == SQUARE ? pp * (.3 - .5) : 0), rms = kind == SINE ? sqrt(off * off + pp * pp / 8) : sqrt(.3 * pow(off + pp / 2, 2) + .7 * pow(off - pp / 2, 2));
        CHECK(fabs(ui_uv(&u, &g, m.mean) / uv - mean) < .12 * div, "vd %d tb %d kind %d mean %f, not %f", vd, tb, kind, ui_uv(&u, &g, m.mean) / uv, mean);
        CHECK(near_(ui_uv(&u, &g, m.rms) / uv, rms, .06), "rms %f, not %f", ui_uv(&u, &g, m.rms) / uv, rms);
        if (kind == SQUARE) CHECK(abs((int)m.duty - 30) <= 2, "duty %u", m.duty);
        CHECK(m.trig > 0, "no trigger"); if (m.trig < 3) continue;
        int a = s[m.trig - 3], b = s[m.trig + 3 < N ? m.trig + 3 : N - 1]; CHECK(fall ? a >= b : a <= b, "wrong edge: %d %d", a, b);
        CHECK(m.trig > N / 4 && m.trig < N * 3 / 4, "trigger %d far from the middle", m.trig);
    }
    /* a level set by hand is where the trace crosses it; out of reach: no trigger, still a frequency */
    for (int lv = -150; lv <= 150; lv += 50) {
        ui_defaults(&u); u.level = lv; u.level_auto = 0; g = make(&u, SINE, 1000, 4000, 0, 0, 20, N); measure(&u, &g, &m);
        CHECK(m.trig > 0 && abs(s[m.trig] - ZERO - lv) < 12, "level %d: trigger at %d", lv, m.trig > 0 ? s[m.trig] - ZERO : -1);
    }
    u.level = 400; measure(&u, &g, &m); CHECK(m.trig < 0 && m.freq_hz > 990 && m.freq_hz < 1010, "level out of reach: %d, %u Hz", m.trig, m.freq_hz);
    /* direct voltage and noise: no frequency; x10 multiplies; AC or DC does not change the numbers */
    ui_defaults(&u); g = make(&u, DC, 0, 0, -3210, 0, 10, N); measure(&u, &g, &m); CHECK(!m.freq_hz && m.trig < 0 && llabs(ui_uv(&u, &g, m.mean) + 3210000) < 15000, "DC %lld", (long long)ui_uv(&u, &g, m.mean));
    long long one = ui_uv(&u, &g, m.mean); u.x10 = 1; CHECK(llabs(ui_uv(&u, &g, m.mean) - one * 10) < 10, "x10");
    /* hostile input: no samples, two samples, all codes, a picture in every layout and setting */
    for (int i = 0; i < 70000; i++) s[i] = rand();
    for (int f = 0; f < 60; f++) {
        ui_defaults(&u); for (int k = 0; k < 40; k++) ui_key(&u, "<>+-cxermunlHJPOh _"[rand() % 19]);
        u.level = rand() % 1801 - 900; u.bat_mv = rand() % 2 * (rand() % 5000); g = (struct sig){ s, f % 5 == 0 ? 0 : f % 5 == 1 ? 2 : N, 1 + rand() % 2600000, ZERO - 200 + rand() % 400, GAIN };
        for (int i = 0; i < N; i++) s[i] &= 4095;
        measure(&u, &g, &m); draw(&u, &g, &m);
    }
    /* one division is 32 dots, the zero line in the middle, the position moves it */
    ui_defaults(&u); u.tb = 4; g = make(&u, SQUARE, 1000, 4000, 0, .5, 0, N); measure(&u, &g, &m);
    for (u.pos = -50; u.pos <= 50; u.pos += 50) {
        draw(&u, &g, &m); int top = 0, bot = 0, zero = 0;
        for (int y = 20; y < 212; y++) { int n = colour(30, y, 230, y, 6); if (n > 60) { if (!top) top = y; bot = y; } if (full[y][2] == 10 && full[y][4] == 10) zero = y; }
        int mid = 116 + u.pos * 32 / 100; CHECK(abs(top - (mid - 64)) < 2 && abs(bot - (mid + 65)) < 3 && abs(zero - mid) < 2, "position %d: rows %d %d, zero %d", u.pos, top, bot, zero);
    }
    /* no gaps between the columns of a square wave */
    for (u.tb = 0, u.pos = 0, u.layout = LINE; u.tb < 12; u.tb++) {
        g = make(&u, SQUARE, 2.3 / (ui_tb_us(&u) * 10e-6), 4 * ui_mv_div(&u), 0, .5, 0, N); measure(&u, &g, &m); draw(&u, &g, &m); int pt = 0, pb = 0, gaps = 0, empty = 0;
        for (int x = 10; x < 310; x++) { int a = 0, b = 0; for (int y = 21; y < 194; y++) if (full[y][x] == 6) { if (!a) a = y; b = y; } if (!a) { empty++; continue; } if (pt && (a > pb + 1 || b < pt - 1)) gaps++; pt = a; pb = b; }
        CHECK(!gaps && !empty, "tb %d: %d gaps, %d empty columns", u.tb, gaps, empty);
    }
    /* roll: the newest column sits in front of the gap, the picture wraps around */
    ui_defaults(&u); u.tb = 14; ui_roll_clear(); m = (struct meas){ 0 }; g = (struct sig){ s, 0, 1, ZERO, GAIN };
    for (int i = 0; i < 300; i++) ui_roll(&u, i % 50 * 4 - 100, i % 50 * 4 - 96); draw(&u, &g, &m);
    CHECK(colour(300 % 248, 21, 300 % 248, 210, 6) == 0 && colour(299 % 248, 21, 299 % 248, 210, 6) > 0, "roll");
    /* columns that come in while the picture is drawn: the gap stays upright and at the place it had at the start */
    for (int i = 0; i < 300; i++) ui_roll(&u, -90, 90);
    WHOLE((ui_draw(&u, &g, &m), ui_roll(&u, -90, 90), ui_roll(&u, -90, 90))); { int wrong = 0, all = colour(200, 60, 200, 180, 6); for (int x = 0, at = 600 % 248; x < 248; x++) wrong += colour(x, 60, x, 180, 6) != (x >= at && x < at + 6 ? 0 : all); CHECK(!wrong && all > 50, "the gap leans: %d wrong columns, %d dots", wrong, all); }
    /* the arrow of 0 V: marked when it is chosen, also at 0, with the distance from the middle; no mark otherwise */
    for (int pos = -900; pos <= 900; pos += 300) { ui_defaults(&u); u.pos = pos; g = make(&u, SINE, 2000, 2000, 0, .5, 0, 1576); measure(&u, &g, &m); draw(&u, &g, &m); CHECK(!colour(0, 21, 60, 215, 11), "mark without a choice");
        u.sel = T_POS; draw(&u, &g, &m); int y = 116 + pos * 32 / 100; y = y < 29 ? 29 : y > 203 ? 203 : y; CHECK(colour(0, y - 9, 40, y + 9, 11) > 250 && colour(1, y - 6, 6, y + 6, 5) >= 36, "zero arrow at %d: %d dots, %d white", pos, colour(0, y - 9, 40, y + 9, 11), colour(1, y - 6, 6, y + 6, 5)); }
    /* automatic setting: nothing to see at the slow rate does not end the search; the range is checked again when the frequency is found */
    { int step = 0, r = 1; ui_defaults(&u); m = (struct meas){ 0 }; while (r && step < 17 && (!step || u.tb)) r = ui_autoset(&u, &m, step++);
      CHECK(r && !u.tb, "a multiple of the slow rate taken for a direct voltage: time %d after %d steps", u.tb, step);
      m.hi = 2000; m.lo = -2000; m.freq_hz = 400000; int vd = u.vd; r = ui_autoset(&u, &m, step++); CHECK(r, "range not checked again"); ui_autoset(&u, &m, step); CHECK(u.vd > vd && !u.tb, "range %d, before %d", u.vd, vd); }
    /* automatic setting: signals from 30 mV to 60 V and 20 Hz to 300 kHz must end with 2 to 6 divisions and 1.5 to 10 periods on the screen */
    for (double hz = 20; hz < 3.1e5; hz *= 3.3) for (double pp = 30; pp < 61000; pp *= 2.7) for (int kind = SINE; kind <= SQUARE; kind++) {
        ui_defaults(&u); u.vd = rand() % 10; u.tb = rand() % 17; int k = 0; m = (struct meas){ 0 };
        while (ui_autoset(&u, &m, k)) { g = make(&u, kind, hz, pp, 0, .4, .02 * ui_mv_div(&u), N); measure(&u, &g, &m); if (++k > 20) break; }
        double divs = pp / ui_mv_div(&u), per = hz * ui_tb_us(&u) * 1e-5;
        CHECK(k <= 11 && divs > 1.9 && divs < 6.5 && (per > 1.5 || u.tb == 11) && (per < 10 || u.tb == 0) && near_(m.freq_hz, hz, .03), "auto: %.0f Hz %.0f mV kind %d -> %.1f div, %.1f periods, %u Hz, %d steps", hz, pp, kind, divs, per, m.freq_hz, k);
    }
    for (double v = -36000; v <= 36000; v += 3000) {    /* a direct voltage: inside the screen */
        ui_defaults(&u); int k = 0; m = (struct meas){ 0 }; while (ui_autoset(&u, &m, k) && ++k < 20) { g = make(&u, DC, 0, 0, v, 0, .02 * ui_mv_div(&u), N); measure(&u, &g, &m); }
        CHECK(k <= 11 && abs(m.mean / 16 - u.pos) < 300 && fabs(ui_uv(&u, &g, m.mean) / 1000. - v) < 200, "auto DC %.0f: %lld, %d steps, position %d", v, (long long)ui_uv(&u, &g, m.mean), k, u.pos);
    }
    for (int i = 0; i < MENU_ITEMS; i++) for (int k = 0; k < 680; k++) {       /* every setting stays inside the panel */
        struct gen w = { 80, 100, 0 }; ui_defaults(&u); u.tb = k % 17; u.vd = k / 17 % 10; u.x10 = k / 170 & 1; u.ac = k / 340; WHOLE(ui_menu(i, &u, &w, 3800, 1));
        CHECK(colour(136, 30, 143, 207, 0) == 8 * 178 && colour(144, 130, 147, 179, 3) == 4 * 50 && colour(308, 130, 311, 179, 3) == 4 * 50, "menu %d, setting %d: text too wide", i, k);
    }
    struct gen q = { 1, 50, 0 }; for (int i = 0; i < 200; i++) { q.sel = i / 100; gen_key(&q, i % 100 < 90 ? 1 : -1); WHOLE(ui_gen(&q)); } CHECK(q.khz == 70 && q.duty == 90, "generator %d %d", q.khz, q.duty);
    printf(bad ? "%d failures\n" : "ok\n", bad); return bad != 0;
}
int main(int c, char **v)
{
    if (c > 1 && !strcmp(v[1], "--selftest")) return selftest();
    if (c < 3) return 2;
    struct ui u; struct meas m; struct sig g; ui_defaults(&u); u.bat_mv = 3900;
    if (!strcmp(v[2], "menu")) { struct gen q = { 1, 50, 0 }; WHOLE(ui_menu(atoi(v[3]), &u, &q, 3900, 0)); }
    else if (!strcmp(v[2], "gen")) { struct gen q = { atoi(v[3]), atoi(v[4]), atoi(v[5]) }; WHOLE(ui_gen(&q)); }
    else if (!strcmp(v[2], "note")) WHOLE(ui_note("Калибровка нуля", "Отсоедините щуп, нажмите OK", "MENU - отмена"));
    else {
        for (const char *k = v[2]; *k; k++) ui_key(&u, *k == '_' ? ' ' : *k);
        if (c > 4) { FILE *f = fopen(v[3], "rb"); if (!f) return 1; int n = fread(s, 2, 70000, f); fclose(f); g = (struct sig){ s, n, atoi(v[4]), ZERO, GAIN }; }
        else g = make(&u, SQUARE, 3.1 / (ui_tb_us(&u) * 10e-6), 3.3 * ui_mv_div(&u), .4 * ui_mv_div(&u), .4, .03 * ui_mv_div(&u), N);
        if (ui_rolls(&u)) { ui_roll_clear(); for (int i = 0; i < 400; i++) { int y = lrint(150 * sin(i / 20.)); ui_roll(&u, y - 6, y + 6); } }
        measure(&u, &g, &m); draw(&u, &g, &m);
    }
    FILE *f = fopen(v[1], "wb"); if (!f) return 1;
    for (int y = 0; y < HT; y++) for (int x = 0; x < W; x++) fwrite(&palette[full[y][x]], 2, 1, f);
    fclose(f); return 0;
}
