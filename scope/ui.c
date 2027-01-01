#include "ui.h"
#include "font.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64;

uint8_t fb[W * STRIP / 2] __attribute__((aligned(4))); int ui_top;
enum { BLACK, GRID, AXIS, BAR, GREY, WHITE, TRACE, TRIG, OK, STOP, INFO, SEL };
#define C(r, g, b) ((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3)
const u16 palette[16] = { C(0, 0, 0), C(40, 52, 60), C(80, 100, 112), C(16, 40, 64), C(150, 165, 175), C(255, 255, 255),
    C(255, 220, 0), C(255, 140, 0), C(60, 220, 90), C(255, 70, 60), C(90, 200, 255), C(24, 90, 200), 0, 0, 0, 0 };

enum { DIV = 32, BARH = 20 };
static int PX, PY, PW, PH, MID, MIDX;              /* plot area */
static const u16 tbs[] = { 5, 10, 20, 50, 100, 200, 500, 1000 }, vds[] = { 20, 50, 100, 200, 500, 1000 };      /* us/div, mV/div */
#define N(a) (int)(sizeof a / sizeof *a)

static void dot(int x, int y, int c)
{
    y -= ui_top;
    if ((unsigned)x >= W || (unsigned)y >= STRIP) return;
    u8 *p = &fb[(y * W + x) / 2]; *p = x & 1 ? (*p & 0xF0) | c : (*p & 0x0F) | c << 4;
}
static void box(int x, int y, int w, int h, int c) 
{
    int end = y + h < ui_top + STRIP ? y + h : ui_top + STRIP;
    if (x < 0) { w += x; x = 0; }
    if (w > W - x) w = W - x;
    for (int j = y > ui_top ? y : ui_top; j < end; j++) {
        int i = x; u8 *p = fb + (j - ui_top) * (W / 2);
        if (i & 1 && i < x + w) dot(i++, j, c);
        for (; i + 1 < x + w; i += 2) p[i >> 1] = c * 17;            /* two dots at once */
        if (i < x + w) dot(i, j, c);
    }
}
static int text(int x, int y, const char *s, int c)
{
    if (y >= ui_top + STRIP || y + 16 <= ui_top) { while (*s++) x += 8; return x; }
    for (; *s; s++, x += 8) for (int j = 0; j < 16; j++) for (int i = 0; i < 8; i++)
        if ((u8)*s >= 32 && font[(u8)*s - 32][j] & 0x80 >> i) dot(x + i, y + j, c);
    return x;
}
static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int big(int x, int y, const char *s, int c)                                  /* twice the size */
{
    for (; *s; s++, x += 16) for (int j = 0; j < 32; j++) for (int i = 0; i < 16; i++)
        if ((u8)*s >= 32 && font[(u8)*s - 32][j / 2] & 0x80 >> i / 2) dot(x + i, y + j, c);
    return x;
}

static char *num(char *o, u32 v) { char t[10]; int n = 0; do t[n++] = '0' + v % 10; while (v /= 10); while (n) *o++ = t[--n]; *o = 0; return o; }
static void cat(char *o, const char *s) { while ((*o++ = *s++)); }
void ui_value(char *o, u32 v, const char *const unit[4])
{
    int u = 0; u32 d = 0, p = 1;
    while (v >= 999500 && u < 2) { v = v / 1000 + (v % 1000 >= 500); u++; }
    if (v >= 1000) {
        u++;
        if (v < 9995) { v = (v + 5) / 10; d = 2; p = 100; } else if (v < 99950) { v = (v + 50) / 100; d = 1; p = 10; } else v = (v + 500) / 1000;
    }
    o = num(o, v / p);
    if (d) { *o++ = ','; if (d == 2) *o++ = '0' + v % p / 10; *o++ = '0' + v % 10; }
    *o++ = ' '; cat(o, unit[u]);
}
static const char *const HZ[4] = { "Гц", "кГц", "МГц", "ГГц" }, *const MV[4] = { "мВ", "В", "кВ", "МВ" },
    *const US[4] = { "мкс", "мс", "с", "" }, *const NS[4] = { "нс", "мкс", "мс", "с" };

int ui_battery(int mv)
{
    static const short t[][2] = { { 3300, 0 }, { 3500, 6 }, { 3600, 14 }, { 3700, 35 }, { 3800, 55 }, { 3900, 70 }, { 4000, 82 }, { 4100, 93 }, { 4180, 100 } };
    if (mv <= t[0][0]) return 0;
    for (int i = 1; i < N(t); i++) if (mv < t[i][0]) return t[i - 1][1] + (mv - t[i - 1][0]) * (t[i][1] - t[i - 1][1]) / (t[i][0] - t[i - 1][0]);
    return 100;
}
static void battery(const struct ui *u)                                             /* right end of the top bar */
{
    char t[8]; int x = W - 26, p = ui_battery(u->bat_mv), c = p < 10 ? STOP : p < 30 ? TRIG : OK;
    if (!u->bat_mv) c = GREY;
    box(x, 5, 21, 10, WHITE); box(x + 21, 8, 2, 4, WHITE); box(x + 1, 6, 19, 8, BLACK);
    if (!u->bat_mv) { cat(t, "?"); text(x + 7, 2, t, c); return; }
    box(x + 2, 7, (17 * p + 50) / 100, 6, c);
    if (u->charging) for (int i = 0; i < 6; i++) { dot(x + 11 - i / 2, 7 + i, WHITE); dot(x + 12 - i / 2, 7 + i, WHITE); }
    cat(num(t, p), "%"); text(x - 4 - 8 * len(t), 2, t, c);
}
/* a value in a bar; the one the arrow keys change gets a box */
static int item(const struct ui *u, int id, int x, int y, const char *s, int c)
{
    int w = 8 * len(s) + 8;
    if (u->sel == id) { box(x, y - 1, w, 17, SEL); c = WHITE; }
    text(x + 4, y, s, c); return x + w;
}

void ui_defaults(struct ui *u) { u->run = 1; u->tb = 1; u->vd = 2; u->sel = 0; u->dc = 1; u->layout = PANEL; u->bat_mv = 0; u->charging = 0; }
u32 ui_span_us(const struct ui *u) { return tbs[u->tb] * (W / DIV); }
int ui_key(struct ui *u, char k)
{
    if (k == '<') { if (u->tb) u->tb--; }
    else if (k == '>') { if (u->tb < N(tbs) - 1) u->tb++; }
    else if (k == '+') { if (u->vd) u->vd--; }
    else if (k == '-') { if (u->vd < N(vds) - 1) u->vd++; }
    else if (k == ' ') u->run = !u->run;
    else if (k == 'm') u->sel = (u->sel + 1) % 3;
    else if (k == 'l') u->layout = (u->layout + 1) % LAYOUTS;
    else return 0;
    return 1;
}

/* Low and high levels leave out the outer 1 % of the samples on each side: single spikes used to hide most edges of a real signal.
   Level is half way between them, a crossing counts only after the signal went a quarter of the swing below it. */
enum { BINS = 4096 >> HSHIFT };
#if 160 * STRIP >= 8192 >> HSHIFT
typedef u16 __attribute__((may_alias)) bin;
#define hist ((bin *)fb)                           /* measure() runs between two pictures, when fb is free */
#else
static u16 hist[BINS];
#endif
/* middle one of three neighbours: a spike one sample long is not an edge; limits the counter to about 1/5 of the sample rate */
static u32 med(const u16 *p) { u32 a = p[-1], b = p[0], c = p[1]; return a > b ? (b > c ? b : a > c ? c : a) : (a > c ? a : b > c ? c : b); }
static u32 near(u32 a, u32 b) { return a < b ? b - a : a - b; }
/* rising edges with hysteresis; span = first to last edge in 1/256 sample; uneven = 1024 x variance of the period / its mean squared */
enum { EVEN = 60 };                                 /* spread of the period up to about a quarter */
struct edges { u32 count, uneven; u64 span; s32 trig; };
static void edges(const struct sig *g, u32 level, u32 arm, int filter, struct edges *e)
{
    u64 last = 0, sq = 0; u32 armed = 0; e->count = 0; e->span = 0; e->trig = -1; e->uneven = 0xFFFFFFFF;
    for (u32 i = 1, p = g->s[0]; i + 1 < g->n; i++) {
        u32 v = filter ? med(g->s + i) : g->s[i], was = p; p = v;
        if (v < arm) armed = 1;
        else if (armed && v >= level) {
            u64 t = (u64)(i - 1) * 256 + (was < level ? (level - was) * 256 / (v - was) : 0), d = t - last;
            if (e->count++) { e->span += d; sq += d * d; }
            last = t; armed = 0;
            if (e->trig < 0 || near(i, g->n / 2) < near(e->trig, g->n / 2)) e->trig = i;      /* the edge nearest to the middle */
        }
    }
    if (e->count > 1) { u64 r = (e->count - 1) * sq / ((e->span * e->span >> 10) + 1); e->uneven = r > 1024 ? (u32)(r - 1024) : 0; }
}

void measure(const struct sig *g, struct meas *m)
{
    u32 lo = 0, hi = BINS - 1, min = 4095, max = 0, cut = g->n / 100, k; u64 sum = 0;
    m->freq_hz = 0; m->trig = -1; m->level = 2048; m->vpp_mv = 0; m->mean_mv = 0; m->duty = 0;
    if (!g->n || g->n > 65535) return;
    for (u32 i = 0; i < BINS; i++) hist[i] = 0;
    for (u32 i = 0; i < g->n; i++) { u32 v = g->s[i] & 4095; hist[v >> HSHIFT]++; if (v < min) min = v; if (v > max) max = v; sum += v; }
    for (k = hist[0]; k <= cut; k += hist[++lo]);
    for (k = hist[BINS - 1]; k <= cut; k += hist[--hi]);
    lo = (lo << HSHIFT) + ((1 << HSHIFT) >> 1); hi = (hi << HSHIFT) + ((1 << HSHIFT) >> 1);
    if (hi < lo + 12 && max - min > 40) { lo = min; hi = max; }                      /* pulses shorter than 1 % of the time */
    m->level = (lo + hi) / 2;
    m->vpp_mv = (hi - lo) * g->vref_mv / 4095; m->mean_mv = (u32)(sum * g->vref_mv / g->n / 4095);
    if (hi - lo < 12) return;                       /* about 10 mV: noise */
    for (u32 i = m->level >> HSHIFT, k = 0; i < BINS; i++) { k += hist[i]; m->duty = (k * 100 + g->n / 2) / g->n; }
    /* twice: every sample as it is, and the median of three against single spikes. The median swallows signals with fewer than about five
       samples per period: then the plain count is far higher and still even. Uneven periods: no frequency, a wrong number is worse than none */
    struct edges e[2]; edges(g, m->level, m->level - (hi - lo) / 4, 0, &e[0]); edges(g, m->level, m->level - (hi - lo) / 4, 1, &e[1]);
    const struct edges *x = &e[e[0].uneven < EVEN && e[0].count * 2 > e[1].count * 3 ? 0 : 1];
    m->trig = x->trig;
    if (x->count > 1 && x->uneven < EVEN) m->freq_hz = (u32)(((u64)(x->count - 1) * g->rate * 256 + x->span / 2) / x->span);
}

static int ypos(const struct ui *u, const struct sig *g, s32 v16, s32 mid)       /* v16: sample x 16 */
{
    s32 mv16 = (v16 - mid * 16) * (s32)g->vref_mv / 4095, y = MID - mv16 * DIV / (vds[u->vd] * 16);
    return y < PY ? PY : y > PY + PH - 1 ? PY + PH - 1 : y;
}

static u8 lo[W], hi[W]; static s32 shown;            /* the trace: rows from lo to hi in every column, nothing if lo > hi; trigger on the screen or -1 */
static void trace(const struct ui *u, const struct sig *g, const struct meas *m)        /* once per picture, the strips only copy it */
{
    s32 mid = m->level, trig = m->trig;               /* the middle of the signal is the middle of the screen */
    for (int x = 0; x < W; x++) lo[x] = 255, hi[x] = 0;
    if (g->n > 1) {
        u32 step = (u32)((u64)g->rate * tbs[u->tb] * 65536 / (1000000u * DIV));            /* samples per column, 16.16 */
        s32 half = (u32)(((u64)step * (PW / 2)) >> 16) + 2;
        if (trig < half || trig + half >= (s32)g->n) trig = -1;                             /* too close to an end: show the middle, not half a screen */
        s32 c = trig >= 0 ? trig : (s32)g->n / 2;
        for (int x = PX; x < PX + PW; x++) {
            int64_t p = ((int64_t)c << 16) + (int64_t)(x - MIDX) * step, e = p + step;
            if (p < 0 || e >> 16 >= (int64_t)g->n - 1) continue;
            u32 i = p >> 16, k = e >> 16, f = p >> 12 & 15;
            s32 a = g->s[i] * (16 - f) + g->s[i + 1] * f, b = a;
            for (u32 j = i + 1; j <= k; j++) { s32 v = g->s[j] * 16; if (v < a) a = v; if (v > b) b = v; }
            f = e >> 12 & 15; s32 end = g->s[k] * (16 - f) + g->s[k + 1] * f;              /* the next column starts here */
            if (end < a) a = end;
            if (end > b) b = end;
            lo[x] = ypos(u, g, b, mid); hi[x] = ypos(u, g, a, mid);                         /* larger values are higher up */
        }
    }
    shown = trig;
}

static void plot(const struct ui *u, const struct sig *g, const struct meas *m)
{
    if (!ui_top) trace(u, g, m);
    int right = PX + PW, bot = PY + PH, last = bot < ui_top + STRIP ? bot : ui_top + STRIP;
    for (int y = MID % DIV + (PY - MID % DIV + DIV - 1) / DIV * DIV; y < bot; y += DIV) for (int x = PX; x < right; x += 4) dot(x, y, GRID);
    for (int x = PX + (PW / 2) % DIV; x < right; x += DIV) for (int y = PY; y < bot; y += 4) dot(x, y, GRID);
    for (int x = PX; x < right; x += 2) dot(x, MID, AXIS);
    for (int y = PY; y < bot; y += 2) dot(MIDX, y, AXIS);
    for (int x = PX; x < right; x++) for (int y = lo[x] > ui_top ? lo[x] : ui_top; y <= hi[x] + 1 && y < last; y++) dot(x, y, TRACE);
    if (shown >= 0) for (int i = 0; i < 6; i++) { box(right - 1 - i, MID - i, 1, 2 * i + 1, TRIG); box(MIDX - 5 + i, PY + i, 11 - 2 * i, 1, TRIG); }
}

void ui_draw(const struct ui *u, const struct sig *g, const struct meas *m)
{
    char t[24], freq[16], vpp[16]; int x, y;
    PX = 0; PW = u->layout == PANEL ? W - 72 : W; PY = u->layout == BIG ? BARH + 34 : BARH; PH = u->layout == BIG ? 5 * DIV : 6 * DIV;
    MID = PY + PH / 2; MIDX = PX + PW / 2;
    for (u32 i = 0; i < sizeof fb; i++) fb[i] = 0;
    plot(u, g, m);
    if (m->freq_hz) ui_value(freq, m->freq_hz, HZ); else cat(freq, "---");
    ui_value(vpp, m->vpp_mv, MV);

    box(0, 0, W, BARH - 1, BAR);
    text(4, 2, u->run ? "ПУСК" : "СТОП", u->run ? OK : STOP);
    ui_value(t, tbs[u->tb], US); item(u, 0, MIDX - 4 * len(t) - 4, 2, t, WHITE);
    battery(u);

    if (u->layout == LINE) {                                                        /* readings over the lowest row of the plot */
        y = PY + PH - 17; box(0, y, W, 17, BLACK);
        text(4, y, freq, INFO); x = text(104, y, "Размах ", GREY); text(x, y, vpp, WHITE);
        ui_value(t, m->mean_mv, MV); text(text(232, y, "Ср ", GREY), y, t, WHITE);
    } else if (u->layout == PANEL) {
        static const char *const name[5] = { "Частота", "Период", "Размах", "Среднее", "Заполн." };
        box(PW, PY, W - PW, PH, BLACK); box(PW, PY, 1, PH, AXIS);
        for (int i = 0; i < 5; i++) {
            y = PY + 2 + 38 * i; text(PW + 3, y, name[i], GREY);
            if (i == 0) cat(t, freq); else if (i == 1) { if (m->freq_hz) ui_value(t, 1000000000u / m->freq_hz, NS); else cat(t, "---"); }
            else if (i == 2) cat(t, vpp); else if (i == 3) ui_value(t, m->mean_mv, MV); else cat(num(t, m->duty), " %");
            text(PW + 2, y + 16, t, i ? WHITE : INFO);
        }
    } else {
        big(4, BARH + 1, freq, INFO); big(W - 4 - 16 * len(vpp), BARH + 1, vpp, WHITE);
    }

    y = PY + PH; box(0, y + 1, W, HT - y - 1, BAR); y += (HT - y - 16) / 2 + 1;
    ui_value(t, vds[u->vd], MV); x = item(u, 1, 2, y, t, TRACE);
    text(x + 8, y, u->dc ? "DC" : "AC", GREY);
    ui_value(t, m->level * g->vref_mv / 4095, MV); x = W - 8 * len(t) - 30;
    if (u->sel == 2) box(x, y - 1, W - x - 2, 17, SEL);
    for (int i = 0; i < 6; i++) dot(x + 4 + i, y + 12, TRIG), dot(x + 9, y + 12 - i, TRIG), dot(x + 9 + i, y + 6, TRIG);    /* rising edge */
    text(x + 20, y, t, TRIG);
}
