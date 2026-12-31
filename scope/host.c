/* Runs ui.c on the computer: samples (16-bit, little endian) from a file or a computed square wave -> screen as RGB565.
   host OUT.565 [KEYS [SAMPLES RATE VREF_MV]]     host --selftest */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ui.h"
static uint16_t s[70000];
static uint32_t square(uint32_t n, double rate, double f, double mid, double amp, double band)     /* one-pole low pass */
{
    double v = -amp, k = band > 0 ? 1 - exp(-2 * M_PI * band / rate / 16) : 1;
    for (uint32_t i = 0; i < n; i++) {
        for (int j = 0; j < 16; j++) v += k * ((fmod((i + j / 16.) * f / rate, 1) < .5 ? amp : -amp) - v);
        double c = mid + v; s[i] = c < 0 ? 0 : c > 4095 ? 4095 : (uint16_t)(c + .5);
    }
    return n;
}
static uint8_t full[W * HT / 2];                   /* the whole screen, put together from the strips */
static void draw(const struct ui *u, const struct sig *g, const struct meas *m)
{
    for (ui_top = 0; ui_top < HT; ui_top += STRIP) { ui_draw(u, g, m); memcpy(full + ui_top * W / 2, fb, sizeof fb); }
}
static int fail(const char *what, double got, double want) { printf("FAIL %s: %.4f, expected %.4f\n", what, got, want); return 1; }
static int selftest(void)
{
    struct sig g = { s, 0, 3600000, 3300 }; struct meas m; struct ui u; int bad = 0;
    double fs[] = { 500, 1000, 12345, 50000, 100000, 400000, 800000, 1300000 };
    for (int i = 0; i < 8; i++) {
        g.n = square(40000, 3.6e6, fs[i], 1790, 300, 0); measure(&g, &m);
        if (fabs(m.freq_hz / fs[i] - 1) > 2e-3) bad += fail("frequency", m.freq_hz, fs[i]);
        if (abs((int)m.vpp_mv - 483) > 1 + (1 << HSHIFT)) bad += fail("swing", m.vpp_mv, 483);
        int fast = i > 5;                             /* fewer than 5 samples per period: the plain samples count, not their median */
        if (m.trig < 0 || s[m.trig - 2 + fast] >= m.level || s[m.trig + 1 - fast] < m.level) bad += fail("trigger", m.trig, 0);
    }
    g.n = square(40000, 3.6e6, 50000, 1790, 150, 340000);                                           /* spikes, as in the recordings of 31.12.2026 */
    for (int i = 0; i < 40000; i += 170) s[i] = i % 340 ? 1200 : 2400;
    measure(&g, &m); if (fabs(m.freq_hz / 50000. - 1) > 2e-2 || m.vpp_mv > 260) bad += fail("signal with spikes", m.freq_hz, 50000);
    for (int i = 0, k = 0; i < 40000; k = !k) for (int j = 3 + rand() % 90; j-- && i < 40000;) s[i++] = k ? 2300 : 1790;      /* no steady period, like a serial line */
    measure(&g, &m); if (m.freq_hz) bad += fail("uneven signal must have no frequency", m.freq_hz, 0);
    for (int i = 0; i < 40000; i++) s[i] = i % 7200 < 20 ? 2300 : 1790;                               /* 0.3 % pulses, 500 Hz */
    measure(&g, &m); if (abs((int)m.freq_hz - 500) > 2) bad += fail("short pulses", m.freq_hz, 500);
    for (int i = 0; i < 40000; i++) s[i] = 1790 + rand() % 7;
    g.n = 40000; measure(&g, &m); if (m.trig >= 0 || m.freq_hz) bad += fail("noise taken for a signal", m.freq_hz, 0);
    static const char *const X[4] = { "a", "b", "c", "d" };
    static const struct { uint32_t v; const char *want; } vt[] = { { 0, "0 a" }, { 999, "999 a" }, { 1000, "1,00 b" }, { 9994, "9,99 b" }, { 9995, "10,0 b" }, { 49741, "49,7 b" },
        { 99949, "99,9 b" }, { 99950, "100 b" }, { 999499, "999 b" }, { 999500, "1,00 c" }, { 20104543, "20,1 c" }, { 1000000000, "1,00 d" } };
    for (unsigned i = 0; i < sizeof vt / sizeof *vt; i++) { char t[24]; ui_value(t, vt[i].v, X); if (strcmp(t, vt[i].want)) { printf("FAIL value %u: %s, expected %s\n", vt[i].v, t, vt[i].want); bad++; } }
    for (int v = 3000, p = 0; v < 4400; v += 10) { int q = ui_battery(v); if (q < p || q > 100) bad += fail("battery curve", q, p); p = q; }
    ui_defaults(&u); g.n = 0; measure(&g, &m); draw(&u, &g, &m);                                  /* must not crash */
    for (int f = 0; f < 9; f++) {
        u.layout = f / 3; u.bat_mv = f % 3 ? 3300 + 250 * (f % 3) : 0; u.charging = f & 1; u.sel = f % 3;                                                                    /* every setting, extreme signals */
        g.n = f % 3 == 2 ? 2 : square(f % 3 ? 40000 : 300, 3.6e6, 1000, 2048, 5000, 0);
        for (int a = 0; a < 12; a++) { ui_key(&u, '<'); ui_key(&u, '+'); }
        for (int a = 0; a < 10; a++) { for (int b = 0; b < 8; b++) { measure(&g, &m); draw(&u, &g, &m); ui_key(&u, '-'); } ui_key(&u, '>'); for (int b = 0; b < 8; b++) ui_key(&u, '+'); }
    }
    /* one division on the screen is one division of the signal */
    ui_defaults(&u); if (u.layout != PANEL) bad += fail("default layout", u.layout, PANEL);
    u.layout = LINE; g.n = square(40000, 3.6e6, 25000, 1790, 124.1, 0); measure(&g, &m); draw(&u, &g, &m);
    int top = 0, first = -1, second = -1;
    for (int y = 26; y < 212 && !top; y++) if ((full[(y * W + 170) / 2] >> 4) == 6) top = y;             /* half swing 100 mV = 1 div */
    if (abs(top - (116 - 32)) > 1) bad += fail("height of one division", 116 - top, 32);
    for (int x = 161; x < 319; x++) { int c = full[(116 * W + x) / 2]; c = x & 1 ? c & 15 : c >> 4; if (c == 6) { if (first < 0 && x > 165) first = x; else if (first > 0 && x > first + 5 && second < 0) second = x; } }
    if (abs(second - first - 64) > 1) bad += fail("half period of 20 us", second - first, 64);
    for (u.tb = 0; u.tb < 8; u.tb++) {               /* the trace has no gaps between columns, inside the plot */
        g.n = square(40000, 3.6e6, 20000, 1790, 300, 0); measure(&g, &m); draw(&u, &g, &m);
        int pt = 0, pb = 0, gaps = 0;
        for (int x = 10; x < 310; x++) {
            int t = 0, b = 0;
            for (int y = 27; y < 194; y++) { int c = full[(y * W + x) / 2]; if ((x & 1 ? c & 15 : c >> 4) == 6) { if (!t) t = y; b = y; } }
            if (!t) continue;
            if (pt && (t > pb + 1 || b < pt - 1)) gaps++;
            pt = t; pb = b;
        }
        if (gaps) bad += fail("gaps in the trace", gaps, 0);
    }
    /* short pulses 47 us apart, as USB leaves them on an open input: the trace fills the whole width, the 1st, middle and last column too */
    for (int gap = 100; gap < 2300; gap += 73) {
        ui_defaults(&u); u.layout = LINE; g.n = 2448;
        for (uint32_t i = 0; i < g.n; i++) s[i] = 1585 + (i % gap < 4 ? 90 : i % gap < 8 ? -40 : (int)(i % 3));
        measure(&g, &m); draw(&u, &g, &m); int empty = 0;
        for (int x = 0; x < W; x++) { int t = 0; for (int y = 20; y < 194; y++) { int c = full[(y * W + x) / 2]; t |= (x & 1 ? c & 15 : c >> 4) == 6; } empty += !t; }
        if (empty) { bad += fail("empty columns with rare pulses", empty, 0); break; }
    }
    printf(bad ? "%d failures\n" : "ok\n", bad); return bad != 0;
}
int main(int c, char **v)
{
    if (c > 1 && !strcmp(v[1], "--selftest")) return selftest();
    if (c < 2) return 2;
    struct sig g = { s, 0, 3600000, 3300 }; struct ui u; struct meas m; ui_defaults(&u);
    for (const char *k = c > 2 ? v[2] : ""; *k; k++) if (!ui_key(&u, *k) && *k == 'b') u.bat_mv += u.bat_mv ? 100 : 3420;      /* b: battery */
    if (c > 5) { FILE *f = fopen(v[3], "rb"); if (!f) return 1; g.n = fread(s, 2, 70000, f); fclose(f); g.rate = atoi(v[4]); g.vref_mv = atoi(v[5]); }
    else g.n = square(40000, 3.6e6, 50000, 1792, 146, 340000);
    measure(&g, &m); draw(&u, &g, &m);
    FILE *f = fopen(v[1], "wb"); if (!f) return 1;
    for (int i = 0; i < W * HT; i++) { uint16_t p = palette[i & 1 ? full[i / 2] & 15 : full[i / 2] >> 4]; fputc(p & 255, f); fputc(p >> 8, f); }
    fclose(f); printf("%u Hz, %u mV p-p, level %u, trigger at %d\n", m.freq_hz, m.vpp_mv, m.level, m.trig); return 0;
}
