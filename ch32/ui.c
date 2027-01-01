#include "ui.h"
#include "font.h"
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32; typedef uint64_t u64; typedef int64_t s64;

uint8_t fb[W * STRIP / 2] __attribute__((aligned(4))); int ui_top;
enum { BLACK, GRID, AXIS, BAR, GREY, WHITE, TRACE, TRIG, OK, STOP, INFO, SEL };
#define C(r, g, b) ((r) >> 3 << 11 | (g) >> 2 << 5 | (b) >> 3)
const u16 palette[16] = { C(0, 0, 0), C(40, 52, 60), C(80, 100, 112), C(16, 40, 64), C(150, 165, 175), C(255, 255, 255),
    C(255, 220, 0), C(255, 140, 0), C(60, 220, 90), C(255, 70, 60), C(90, 200, 255), C(24, 90, 200), 0, 0, 0, 0 };

enum { DIV = 32, BARH = 20 };
static int PX, PY, PW, PH, MID, MIDX;              /* plot area */
static const u32 tbs[] = { 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000 };      /* us/div */
enum { ROLL = 12 };                                /* from 50 ms/div on */
static const u16 vds[] = { 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };     /* mV/div, in the order of the range codes */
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
const unsigned char *ui_glyph(unsigned char c) { int i = N(fontcode); while (i && fontcode[i - 1] != c) i--; return font[i]; }
static int chars(int x, int y, const char *s, int c, int k)                         /* k = 1 or 2: size */
{
    if (y >= ui_top + STRIP || y + 16 * k <= ui_top) { while (*s++) x += 8 * k; return x; }
    for (; *s; s++, x += 8 * k) {
        const u8 *g = ui_glyph(*s);
        for (int j = 0; j < 16; j++) if (g[j]) for (int i = 0; i < 8; i++) if (g[j] & 0x80 >> i) { if (k == 1) dot(x + i, y + j, c); else box(x + 2 * i, y + 2 * j, 2, 2, c); }
    }
    return x;
}
static int text(int x, int y, const char *s, int c) { return chars(x, y, s, c, 1); }
static int big(int x, int y, const char *s, int c) { return chars(x, y, s, c, 2); }
static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void clear(void) { u32 *p = (void *)fb; for (u32 i = 0; i < sizeof fb / 4; i++) p[i] = 0; }

const char *ui_word(const char *s, int n) { while (n) n -= !*s++; return s; }
#ifndef TXT
int ui_lang;
#endif
static char *num(char *o, u32 v) { char t[10]; int n = 0; do t[n++] = '0' + v % 10; while (v /= 10); while (n) *o++ = t[--n]; *o = 0; return o; }
static void cat(char *o, const char *s) { while ((*o++ = *s++)); }
void ui_value(char *o, u32 v, const char *unit)
{
    int u = 0; u32 d = 0, p = 1;
    while (v >= 999500 && u < 2) { v = v / 1000 + (v % 1000 >= 500); u++; }
    if (v >= 1000) {
        u++;
        if (v < 9995) { v = (v + 5) / 10; d = 2; p = 100; } else if (v < 99950) { v = (v + 50) / 100; d = 1; p = 10; } else v = (v + 500) / 1000;
    }
    o = num(o, v / p);
    if (d) { *o++ = ui_lang == EN ? '.' : ','; if (d == 2) *o++ = '0' + v % p / 10; *o++ = '0' + v % 10; }
    *o++ = ' '; cat(o, ui_word(unit, u));
}
static void signed_value(char *o, s64 v, const char *unit) { if (!v) { *o++ = '0'; *o++ = ' '; cat(o, ui_word(unit, 2)); return; } if (v < 0) { *o++ = '-'; v = -v; } ui_value(o, v > 0xFFFFFFFF ? 0xFFFFFFFF : (u32)v, unit); }
#define HZ TEXT4("Hz\0kHz\0MHz\0GHz", "Гц\0кГц\0МГц\0ГГц")
#define UV TEXT4("µV\0mV\0V\0kV", "мкВ\0мВ\0В\0кВ")
#define US TEXT4("µs\0ms\0s\0", "мкс\0мс\0с\0")
#define NS TEXT4("ns\0µs\0ms\0s", "нс\0мкс\0мс\0с")
#define PER_DIV TEXT("/div", "/div", "/дел")

int ui_battery(int mv)
{
    static const short t[][2] = { { 3300, 0 }, { 3500, 6 }, { 3600, 14 }, { 3700, 35 }, { 3800, 55 }, { 3900, 70 }, { 4000, 82 }, { 4100, 93 }, { 4180, 100 } };
    if (mv <= t[0][0]) return 0;
    for (int i = 1; i < N(t); i++) if (mv < t[i][0]) return t[i - 1][1] + (mv - t[i - 1][0]) * (t[i][1] - t[i - 1][1]) / (t[i][0] - t[i - 1][0]);
    return 100;
}
static void battery(int mv, int charging)                                            /* right end of the top bar */
{
    char t[8]; int x = W - 26, p = ui_battery(mv), c = p < 10 ? STOP : p < 30 ? TRIG : OK;
    box(x, 5, 21, 10, WHITE); box(x + 21, 8, 2, 4, WHITE); box(x + 1, 6, 19, 8, BLACK);
    if (!mv) { text(x + 7, 2, "?", GREY); return; }
    box(x + 2, 7, (17 * p + 50) / 100, 6, c);
    if (charging) for (int i = 0; i < 6; i++) { dot(x + 11 - i / 2, 7 + i, WHITE); dot(x + 12 - i / 2, 7 + i, WHITE); }
    cat(num(t, p), "%"); text(x - 4 - 8 * len(t), 2, t, c);
}
/* a value in a bar; the one the arrow keys change gets a box. Each has a place of its own, as wide as its longest text: nothing moves when a value changes */
enum { UPPER = 2, LOWER = 219 };
const struct ui_place place[ITEMS] = {
#if BARS == 1
    [T_TIME] = { 92, UPPER, 64 }, [T_VOLT] = { 2, LOWER, 61 }, [T_POS] = { 63, LOWER, 76 }, [T_COUP] = { 139, LOWER, 22 }, [T_PROBE] = { 161, LOWER, 30 }, [T_MODE] = { 191, LOWER, 38 }, [T_EDGE] = { 229, LOWER, 18 }, [T_LEVEL] = { 247, LOWER, 72 },
#elif BARS == 4
    [T_TIME] = { 42, UPPER, 96 }, [T_VOLT] = { 142, UPPER, 96 }, [T_POS] = { 1, LOWER, 76 }, [T_COUP] = { 82, LOWER, 24 }, [T_PROBE] = { 110, LOWER, 32 }, [T_MODE] = { 158, LOWER, 40 }, [T_EDGE] = { 202, LOWER, 18 }, [T_LEVEL] = { 232, LOWER, 84 },
#elif BARS == 2
    [T_TIME] = { 92, UPPER, 64 }, [T_POS] = { 168, UPPER, 76 }, [T_VOLT] = { 1, LOWER, 62 }, [T_COUP] = { 67, LOWER, 24 }, [T_PROBE] = { 95, LOWER, 32 }, [T_MODE] = { 185, LOWER, 40 }, [T_EDGE] = { 227, LOWER, 18 }, [T_LEVEL] = { 247, LOWER, 72 },
#else
    [T_TIME] = { 42, UPPER, 64 }, [T_MODE] = { 108, UPPER, 40 }, [T_EDGE] = { 148, UPPER, 18 }, [T_LEVEL] = { 166, UPPER, 72 }, [T_VOLT] = { 1, LOWER, 62 }, [T_POS] = { 66, LOWER, 76 }, [T_COUP] = { 146, LOWER, 24 }, [T_PROBE] = { 174, LOWER, 32 },
#endif
};
/* the arrow keys do nothing here: stopped, the samples belong to their range; the roll has no trigger; some trials in RAM have no trigger modes */
#if defined PART && !(PART & 4)
#define ONLY_AUTO 1
#else
#define ONLY_AUTO 0
#endif
static int fixed(const struct ui *u, int id) { return ONLY_AUTO && id == T_MODE ? 1 : ui_rolls(u) ? id == T_MODE || id == T_EDGE || id == T_LEVEL : !u->run && (id == T_VOLT || id == T_COUP || (id == T_TIME && u->held)); }
static void item(const struct ui *u, int id, const char *s, int c)
{
    int x = place[id].x, y = place[id].y, sel = u->sel == id, off = fixed(u, id);
    if (off) c = AXIS;
    if (sel) { box(x, y - 1, place[id].w, 17, off ? AXIS : SEL); c = WHITE; }
    if (id == T_POS) { for (int i = 0; i < 5; i++) box(x + 3 + i, y + 3 + i, 1, 9 - 2 * i, sel ? WHITE : INFO); x += 8; }          /* the arrow of 0 V */
    if (id == T_EDGE) { c = off ? sel ? WHITE : AXIS : TRIG; box(x + 8, y + 2, 2, 11, c); box(x + (u->fall ? 2 : 8), y + 2, 8, 2, c); box(x + (u->fall ? 8 : 2), y + 11, 8, 2, c); }
    if (BARS == 4 && id == T_LEVEL) { for (int i = 0; i < 6; i++) box(x + 9 - i, y + 7 - i, 1, 2 * i + 1, sel ? WHITE : off ? AXIS : TRIG); x += 8; }      /* the arrow of the level */
    text(x + 4, y, s, c);
}

/* ---------- settings ---------- */
void ui_defaults(struct ui *u)
{
    for (u32 i = 0; i < sizeof *u / sizeof(int); i++) ((int *)u)[i] = 0;
    u->run = 1; u->tb = 5; u->vd = 6; u->layout = PANEL; u->ac = 1; u->level_auto = 1;
}
u32 ui_tb_us(const struct ui *u) { return tbs[u->tb]; }
#if defined PART && !(PART & 4)                     /* no slow settings */
int ui_tb_last(void) { return ROLL - 1; }
#else
int ui_tb_last(void) { return N(tbs) - 1; }
#endif
int ui_rolls(const struct ui *u) { return u->tb >= ROLL; }
#if defined PART && PART != 7                       /* trials in RAM: one layout */
#define ONLY_PANEL 1
#else
#define ONLY_PANEL 0
#endif
u32 ui_mv_div(const struct ui *u) { return vds[u->vd]; }
s64 ui_uv(const struct ui *u, const struct sig *g, int v16) { return (s64)v16 * vds[u->vd] * (u->x10 ? 10000 : 1000) / (g->gain * 16); }
static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
void ui_adjust(struct ui *u, int up)
{
    switch (u->sel) {
    case T_TIME: if (u->run || !u->held) u->tb = clamp(u->tb + up, 0, ui_tb_last()); break;
    case T_VOLT: if (u->run) u->vd = clamp(u->vd + up, 0, N(vds) - 1); break;                      /* stopped: the samples belong to their range */
    case T_LEVEL: u->level = clamp(u->level + 10 * up, -900, 900); u->level_auto = 0; break;      /* 0.1 division */
    case T_POS: u->pos = clamp(u->pos - 25 * up, -900, 900); break;                               /* UP moves the trace up */
    case T_COUP: if (u->run) u->ac = !u->ac; break;
    case T_PROBE: u->x10 = !u->x10; break;
    case T_EDGE: u->fall = !u->fall; break;
    case T_MODE: if (ONLY_AUTO) break; u->mode = (u->mode + MODES + up) % MODES; u->run = 1; break;
    }
}
void ui_ok(struct ui *u, int held)
{
#if BARS == 4
    enum { TOP = 2 }; int s = u->sel;
    if (held) { u->sel = u->other == s || !u->other ? (s < TOP ? T_LEVEL : T_TIME) : u->other; u->other = s; }
    else u->sel = s < TOP ? (s + 1) % TOP : TOP + (s - TOP + 1) % (ITEMS - TOP);
#else
    if (held) { u->level_auto = 1; u->level = 0; u->pos = 0; } else u->sel = (u->sel + 1) % ITEMS;
#endif
}
int ui_back(struct ui *u)
{
    if (BARS != 4 || (u->sel != T_LEVEL && u->sel != T_POS)) return 0;
    if (u->sel == T_POS) u->pos = 0; else u->level_auto = 1, u->level = 0;
    return 1;
}
void ui_layout(struct ui *u) { u->layout = ONLY_PANEL ? PANEL : (u->layout + 1) % LAYOUTS; }
int ui_key(struct ui *u, char k)
{
    static const char set[] = "<>+-cxerHJPO", id[] = { T_TIME, T_TIME, T_VOLT, T_VOLT, T_COUP, T_PROBE, T_EDGE, T_MODE, T_LEVEL, T_LEVEL, T_POS, T_POS };
    static const signed char dir[] = { -1, 1, -1, 1, 1, 1, 1, 1, 1, -1, 1, -1 };
    for (int i = 0; i < 12; i++) if (k == set[i]) {
        int s = u->sel; u->sel = id[i]; ui_adjust(u, dir[i]); u->sel = s; return 1;
    }
    if (k == ' ') u->run = !u->run;
    else if (k == 'h') { u->level_auto = 1; u->level = 0; u->pos = 0; }
    else if (k == 'm') ui_ok(u, 0);
    else if (k == 'u' || k == 'n') ui_adjust(u, k == 'u' ? 1 : -1);
    else if (k == 'l') ui_layout(u);
    else return 0;
    return 1;
}

/* ---------- measuring ----------
   Low and high levels leave out the outer 1 % of the samples on each side: single spikes used to hide most edges of a real signal.
   A crossing of a level counts only after the signal went away from it by a part of the swing. */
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
/* edges with hysteresis, falling ones with fall = 1; span = first to last edge in 1/256 sample; uneven = 1024 x variance of the period / its
   mean squared. */
enum { EVEN = 60 };                                 /* spread of the period up to about a quarter */
struct edges { u32 count, uneven, first, last; u64 span; s32 trig; };
static void edges(const struct sig *g, int level, int gap, int filter, int fall, struct edges *e)
{
    u64 last = 0, sq = 0; u32 armed = 0, m = fall ? 4095 : 0, mid = g->n / 2; s32 arm;
    if (fall) level = 4095 - level;
    arm = level - gap; e->count = 0; e->span = 0; e->trig = -1; e->uneven = 0xFFFFFFFF;
    for (u32 i = 1, p = g->s[0] ^ m; i + 1 < g->n; i++) {
        u32 v = (filter ? med(g->s + i) : g->s[i]) ^ m, was = p; p = v;
        if ((s32)v < arm) armed = 1;
        else if (armed && (s32)v >= level) {
            u64 t = (u64)(i - 1) * 256 + ((s32)was < level ? (level - was) * 256 / (v - was) : 0), d = t - last;
            if (e->count++) { e->span += d; sq += d * d; } else e->first = i;
            last = t; armed = 0; e->last = i;
            if (e->trig < 0 || near(i, mid) < near(e->trig, mid)) e->trig = i;                /* the edge nearest to the middle */
        }
    }
    if (e->count > 1) { u64 r = (e->count - 1) * sq / ((e->span * e->span >> 10) + 1); e->uneven = r > 1024 ? (u32)(r - 1024) : 0; }
}
static u32 root(u64 v) { u64 r = 0; for (u64 b = (u64)1 << 40; b; b >>= 2) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; } return (u32)r; }

void measure(const struct ui *u, const struct sig *g, struct meas *m)
{
    u32 lo = 0, hi = BINS - 1, min = 4095, max = 0, cut = g->n / 100, k; s64 sum = 0; u64 sq = 0;
    *m = (struct meas){ 0, 0, 0, 0, 0, 0, u->level, -1, 0 };
    if (!g->n || g->n > 65535) return;
    for (u32 i = 0; i < BINS; i++) hist[i] = 0;
    for (u32 i = 0; i < g->n; i++) {
        u32 v = g->s[i] & 4095; s32 d = (s32)v - g->zero;
        hist[v >> HSHIFT]++; if (v < min) min = v;
        if (v > max) max = v;
        sum += d; sq += (u32)(d * d);
    }
    for (k = hist[0]; k <= cut; k += hist[++lo]);
    for (k = hist[BINS - 1]; k <= cut; k += hist[--hi]);
    lo = (lo << HSHIFT) + ((1 << HSHIFT) >> 1); hi = (hi << HSHIFT) + ((1 << HSHIFT) >> 1);
    if (hi < lo + 12 && max - min > 40) { lo = min; hi = max; }                      /* pulses shorter than 1 % of the time */
    int half = (lo + hi) / 2, flat = hi - lo < 12, gap = (hi - lo) / 4;              /* flat: about a tenth of a division, noise */
    m->lo = (int)lo - g->zero; m->hi = (int)hi - g->zero; m->mean = (int)(sum * 16 / (s64)g->n); m->rms = (int)root(sq * 256 / g->n);
    if (u->level_auto) m->level = half - g->zero;
    if (flat && u->level_auto) return;
    /* twice: every sample as it is, and the median of three against single spikes. The median swallows signals with fewer than about five
       samples per period: then the plain count is far higher or the other one uneven. Uneven periods: no frequency, a wrong number is worse than none */
    struct edges e[2]; edges(g, half, gap, 0, u->fall, &e[0]); edges(g, half, gap, 1, u->fall, &e[1]);
    const struct edges *x = &e[e[0].uneven < EVEN && (e[0].count * 2 > e[1].count * 3 || e[1].uneven >= EVEN) ? 0 : 1];
    if (!flat) {
        for (u32 i = half >> HSHIFT, c = 0; i < BINS; i++) { c += hist[i]; m->duty = (c * 100 + g->n / 2) / g->n; }
        m->trig = x->trig;
        if (x->count > 1 && x->uneven < EVEN && x->span) {
            m->freq_hz = (u32)(((u64)g->rate * 256 * (x->count - 1) + x->span / 2) / x->span);
            u32 n = x->last - x->first, high = 0; sum = 0; sq = 0;                   /* whole periods only: a part of one would shift the mean */
            for (u32 i = x->first; i < x->last; i++) { s32 v = g->s[i] & 4095, d = v - g->zero; sum += d; sq += (u32)(d * d); high += v >= half; }
            m->mean = (int)(sum * 16 / (s64)n); m->rms = (int)root(sq * 256 / n); m->duty = (high * 100 + n / 2) / n;
        }
    }
    if (!u->level_auto) {                            /* the level of the user: another search, the same filter */
        struct edges t; edges(g, u->level + g->zero, gap / 2 > 6 ? gap / 2 : 6, x == &e[1], u->fall, &t); m->trig = t.trig;
    }
}

/* ---------- plot ---------- */
static int ypos(const struct ui *u, const struct sig *g, s32 v16)                   /* v16: sample x 16, above 0 V */
{
    s32 y = MID - (v16 - u->pos * 16) * DIV / (g->gain * 16);
    return y < PY ? PY : y > PY + PH - 1 ? PY + PH - 1 : y;
}
static u8 lo[ONLY_PANEL ? W - 72 : W], hi[N(lo)]; static s32 shown, gap0, drawn;            /* the trace: rows from lo to hi in every column, nothing if lo > hi; trigger on the screen or -1; position it was drawn for */
static u32 head;                                     /* roll: the column after the newest one, counted from the first of the plot */
static void trace(const struct ui *u, const struct sig *g, const struct meas *m)        /* once per picture, the strips only copy it */
{
    s32 trig = m->trig; drawn = u->pos;
    for (int x = 0; x < N(lo); x++) lo[x] = 255, hi[x] = 0;
    if (g->n > 1) {
        u32 step = (u32)((u64)g->rate * tbs[u->tb] * 65536 / (1000000u * DIV));            /* samples per column, 16.16 */
        s32 half = (u32)(((u64)step * (PW / 2)) >> 16) + 2;
        if (trig < half || trig + half >= (s32)g->n) trig = -1;                             /* too close to an end: show the middle, not half a screen */
        s32 c = trig >= 0 ? trig : (s32)g->n / 2;
        for (int x = PX; x < PX + PW; x++) {
            s64 p = ((s64)c << 16) + (s64)(x - MIDX) * step, e = p + step;
            if (p < 0 || e >> 16 >= (s64)g->n - 1) continue;
            u32 i = p >> 16, k = e >> 16, f = p >> 12 & 15;
            s32 a = g->s[i] * (16 - f) + g->s[i + 1] * f, b = a;
            for (u32 j = i + 1; j <= k; j++) { s32 v = g->s[j] * 16; if (v < a) a = v; if (v > b) b = v; }
            f = e >> 12 & 15; s32 end = g->s[k] * (16 - f) + g->s[k + 1] * f;              /* the next column starts here */
            if (end < a) a = end;
            if (end > b) b = end;
            lo[x] = ypos(u, g, b - g->zero * 16); hi[x] = ypos(u, g, a - g->zero * 16);     /* larger values are higher up */
        }
    }
    shown = trig;
}
static void area(const struct ui *u)
{
    PX = 0; PW = u->layout == PANEL ? W - 72 : W; PY = u->layout == BIG ? BARH + 34 : BARH; PH = u->layout == BIG ? 5 * DIV : 6 * DIV;
    MID = PY + PH / 2; MIDX = PX + PW / 2;
}
/* the picture follows the position when there are no samples to draw it from: roll, held event. What was cut off at an edge stays there */
static u8 move(u8 y, int d) { int v = y + d; return y == PY || v < PY ? PY : y == PY + PH - 1 || v > PY + PH - 1 ? PY + PH - 1 : v; }
static void follow(const struct ui *u) { int d = (u->pos - drawn) * DIV / GAIN; drawn = u->pos; if (d) for (int x = PX; x < PX + PW; x++) if (lo[x] <= hi[x]) lo[x] = move(lo[x], d), hi[x] = move(hi[x], d); }
void ui_roll_clear(void) { head = 0; for (int x = 0; x < N(lo); x++) lo[x] = 255, hi[x] = 0; }
void ui_roll(const struct ui *u, int a, int b)
{
    static const struct sig g = { 0, 0, 0, 0, GAIN };
    area(u); follow(u); int x = PX + head % PW; lo[x] = 255; hi[x] = 0;
    if (a <= b) { lo[x] = ypos(u, &g, b * 16); hi[x] = ypos(u, &g, a * 16); }
    head = (head + 1) % PW;
}

int ui_roll_rows(const u8 **a, const u8 **b, int *w, int *mid) { *mid = MID; *a = lo + PX; *b = hi + PX; *w = PW; return PW ? head % PW : 0; }

static void plot(const struct ui *u, const struct sig *g, const struct meas *m)
{
    int right = PX + PW, bot = PY + PH, last = bot < ui_top + STRIP ? bot : ui_top + STRIP, y;
    if (!ui_top) gap0 = ui_rolls(u) ? (s32)(head % PW) : -99;                               /* columns come in between two strips too: the gap stays where it was, or it would lean */
    if (ui_rolls(u)) shown = -1;
    if (!ui_top) { if (!ui_rolls(u) && (!u->held || !g->n)) trace(u, g, m); else follow(u); }
    for (y = MID % DIV + (PY - MID % DIV + DIV - 1) / DIV * DIV; y < bot; y += DIV) if (y >= ui_top && y < last) for (int x = PX; x < right; x += 4) dot(x, y, GRID);
    for (int x = PX + (PW / 2) % DIV; x < right; x += DIV) for (y = PY; y < bot; y += 4) dot(x, y, GRID);
    if (MID >= ui_top && MID < last) for (int x = PX; x < right; x += 2) dot(x, MID, AXIS);
    for (y = PY; y < bot; y += 2) dot(MIDX, y, AXIS);
    y = ypos(u, g, 0); if (u->sel == T_POS) box(PX, y - 8, 9, 17, SEL);
    for (int i = 0; i < 5; i++) box(PX + i, y - 4 + i, 1, 9 - 2 * i, u->sel == T_POS ? WHITE : INFO);         /* 0 V */
    for (int x = PX; x < right; x++) if (gap0 < 0 || (x - PX + PW - gap0) % PW >= 6) for (y = lo[x] > ui_top ? lo[x] : ui_top; y <= hi[x] + 1 && y < last; y++) dot(x, y, TRACE);
    if (shown >= 0) for (int i = 0; i < 6; i++) box(MIDX - 5 + i, PY + i, 11 - 2 * i, 1, TRIG);
    if (!ui_rolls(u)) {
        y = ypos(u, g, m->level * 16); if (u->sel == T_LEVEL) box(right - 10, y - 8, 10, 17, SEL);
        for (int i = 0; i < 6; i++) box(right - 1 - i, y - i, 1, 2 * i + 1, u->sel == T_LEVEL ? WHITE : TRIG);
    }
}

void ui_draw(const struct ui *u, const struct sig *g, const struct meas *m)
{
    char t[24], freq[16], vpp[16]; int x, y;
    area(u); clear(); plot(u, g, m); if (m->fast) { box(PX + 14, PY + 2, 84, 17, BLACK); text(PX + 16, PY + 2, TEXT("few points", "zu grob", "мало точек"), TRIG); }      /* the trace is not the signal */
    if (m->freq_hz) ui_value(freq, m->freq_hz, HZ); else cat(freq, "---");
    signed_value(vpp, ui_uv(u, g, (m->hi - m->lo) * 16), UV);

    box(0, 0, W, BARH - 1, BAR);
    text(4, 2, !u->run ? TEXT("STOP", "STOP", "СТОП") : u->waiting ? TEXT("WAIT", "WAIT", "ЖДУ") : TEXT("RUN", "RUN", "ПУСК"), !u->run ? STOP : u->waiting ? TRIG : OK);
    ui_value(t, tbs[u->tb], US); if (BARS == 4) cat(t + len(t), PER_DIV); item(u, T_TIME, t, WHITE);
    if (!ONLY_PANEL) battery(u->bat_mv, u->charging);

    if (!ONLY_PANEL && u->layout == LINE) {                                                        /* readings over the lowest row of the plot */
        y = PY + PH - 17; box(0, y, W, 17, BLACK);
        text(4, y, freq, INFO); x = text(104, y, TEXT("Vpp ", "Uss ", "Размах "), GREY); text(x, y, vpp, WHITE);
        signed_value(t, ui_uv(u, g, m->mean), UV); text(text(232, y, TEXT("av ", "MW ", "Ср "), GREY), y, t, WHITE);
    } else if (ONLY_PANEL || u->layout == PANEL) {
        box(PW, PY, 1, PH, AXIS);
        for (int i = 0; i < 5; i++) {
            y = PY + 2 + 38 * i; if (y >= ui_top + STRIP || y + 32 <= ui_top) continue;
            text(PW + 3, y, LIST(5, i, "Freq\0Period\0Vpp\0Mean\0Duty", "Frequenz\0Periode\0Uss\0Mittel\0Tastgrad", "Частота\0Период\0Размах\0Среднее\0Заполн."), GREY);
            if (i == 0) cat(t, freq); else if (i == 1) { if (m->freq_hz) ui_value(t, 1000000000u / m->freq_hz, NS); else cat(t, "---"); }
            else if (i == 2) cat(t, vpp); else if (i == 3) signed_value(t, ui_uv(u, g, m->mean), UV); else if (m->freq_hz) cat(num(t, m->duty), " %"); else cat(t, "---");
            text(PW + 2, y + 16, t, i ? WHITE : INFO);
        }
    } else {
        big(4, BARH + 1, freq, INFO); big(W - 4 - 16 * len(vpp), BARH + 1, vpp, WHITE);
    }

    y = PY + PH; box(0, y + 1, W, HT - y - 1, BAR);
    signed_value(t, (s64)vds[u->vd] * (u->x10 ? 10000 : 1000), UV); if (BARS == 4) cat(t + len(t), PER_DIV); item(u, T_VOLT, t, TRACE);
    signed_value(t, ui_uv(u, g, -u->pos * 16), UV); item(u, T_POS, t, INFO);
    item(u, T_COUP, u->ac ? "AC" : "DC", GREY); item(u, T_PROBE, u->x10 ? "X10" : "X1", u->x10 ? TRIG : GREY);
    item(u, T_MODE, LIST(MODES, u->mode, "AUTO\0NORM\0SING", "AUTO\0NORM\0EINZ", "АВТО\0НОРМ\0ОДИН"), GREY); item(u, T_EDGE, "", 0);
    signed_value(t, ui_uv(u, g, m->level * 16), UV); if (BARS == 4 && u->level_auto) cat(t, TEXT("middle", "Mitte", "середина")); item(u, T_LEVEL, t, u->level_auto ? GREY : TRIG);
}

/* ---------- autoset: one step per capture ---------- */
int ui_autoset(struct ui *u, const struct meas *m, int step)
{
    static const u8 tries[] = { 0, 3, 7, 10 };       /* from fast to slow: the other way round a high frequency shows up as a wrong low one */
    enum { RANGE, FOUND = N(tries) + 1 };
    static int stage, whole;                         /* RANGE, 1... looking for the frequency, FOUND; the swing at the slow time/div */
    int swing = m->hi - m->lo, top = m->hi > -m->lo ? m->hi : -m->lo, need, vd = u->vd;
    if (!step) { u->run = 1; u->mode = AUTO; u->level_auto = 1; u->level = 0; u->pos = 0; u->vd = N(vds) - 1; u->tb = 8; stage = RANGE; return 1; }      /* the largest range first, 2 ms/div */
    if (step > 16) return 0;
    if (u->tb >= 7 || stage == FOUND) {              /* a fast time/div shows only a piece of a slow signal: no range from that */
        /* smallest range that shows the swing in 5 divisions and keeps the peaks away from the ends of the converter */
        u32 mv = (u32)swing * vds[vd] / GAIN, peak = (u32)top * vds[vd] / GAIN;
        for (need = 0; need < N(vds) - 1 && (mv > 5u * vds[need] || peak > 12u * vds[need]); need++);
        if (swing < 12 && top < 12) need = vd > 3 ? vd - 3 : 0;                      /* only noise here: look closer */
        if (need == vd + 1 && swing < 560 && top < 1250) need = vd;                  /* a little over the limit: stay, or it jumps to and fro */
        if (need != vd && !(stage == RANGE && step > 4)) { u->vd = need; return 1; }      /* a signal that the slow rate cannot show gives a new swing every time: do not hunt it */
    }
    if (stage == RANGE) {
        whole = swing;               /* nothing here: a direct voltage, or a high frequency that is a multiple of the slow rate */
        u->tb = tries[0]; stage = 1; return 1;
    }
    if (m->freq_hz && (u->tb >= 7 || stage == FOUND || swing * 2 > whole)) {         /* about three periods on the screen */
        u32 want = 3000000000u / m->freq_hz / 8; int tb = 0;                         /* ns per division */
        while (tb < ROLL - 1 && (u64)tbs[tb] * 1000 < want) tb++;
        int mid = (m->hi + m->lo) / 2, pos = top > 280 ? mid / 25 * 25 : 0;          /* off the screen: move the middle there */
        int again = stage != FOUND; stage = FOUND;                                   /* the range was guessed at the slow rate: one more look */
        if (again || tb != u->tb || pos != u->pos) { u->tb = tb; u->pos = pos; return 1; }
        return 0;
    }
    if (stage < N(tries)) { u->tb = tries[stage++]; return 1; }
    u->tb = 7; if (whole < 12) u->pos = top > 280 ? m->mean / 16 / 25 * 25 : 0;
    return 0;                                        /* a direct voltage or a signal without a frequency */
}

#if !defined PART || PART & 2
/* ---------- menu, generator, notes ---------- */
static void title(const char *s, int bat_mv, int charging) { box(0, 0, W, BARH - 1, BAR); text(4, 2, s, WHITE); battery(bat_mv, charging); }
static void rim(int x, int y, int w, int h, int t, int c) { box(x, y, w, t, c); box(x, y + h - t, w, t, c); box(x, y, t, h, c); box(x + w - t, y, t, h, c); }
/* 72 x 44 dots, made of boxes: a bitmap would take 400 bytes each */
static void icon(int i, int x, int y)
{
    static const u8 scope[][4] = { { 4, 32, 14, 3 }, { 16, 10, 3, 25 }, { 16, 10, 18, 3 }, { 32, 10, 3, 25 }, { 32, 32, 18, 3 }, { 48, 10, 3, 25 }, { 48, 10, 20, 3 } },
        part[][4] = { { 0, 20, 14, 3 }, { 58, 20, 14, 3 } }, zero[][4] = { { 0, 21, 24, 3 }, { 48, 21, 24, 3 } },
        gen[][4] = { { 2, 32, 12, 3 }, { 13, 8, 3, 27 }, { 13, 8, 15, 3 }, { 26, 8, 3, 27 }, { 28, 32, 12, 3 }, { 39, 8, 3, 27 }, { 39, 8, 15, 3 }, { 52, 8, 3, 27 }, { 54, 32, 12, 3 } };
    static const struct { const u8 (*b)[4]; int n; } set[] = { { scope, N(scope) }, { part, N(part) }, { gen, N(gen) }, { zero, N(zero) } };
    if (i == MENU_SCOPE) { rim(x, y, 72, 44, 2, AXIS); for (int k = 1; k < 6; k++) box(x + 12 * k, y + 2, 1, 40, AXIS); box(x + 2, y + 21, 68, 1, AXIS); }
    if (i == MENU_TESTER) rim(x + 12, y + 11, 48, 21, 3, TRACE);
    if (i == MENU_GEN) for (int k = 0; k < 7; k++) box(x + 64 + k, y + 27 + k, 1, 13 - 2 * k, TRACE);
    if (i == MENU_LANG) { big(x + 20, y + 6, ui_word("EN\0DE\0RU", ui_lang), TRACE); return; }
    if (i == MENU_ZERO) rim(x + 27, y + 6, 18, 33, 3, TRACE);
    for (int k = 0; k < set[i].n; k++) { const u8 *b = set[i].b[k]; box(x + b[0], y + b[1], b[2], b[3], TRACE); }
}
/* the list on the left, on the right what the chosen item is set to */
void ui_menu(int sel, const struct ui *u, const struct gen *q, int bat_mv, int charging)
{
    char a[32], *o = a; const char *b;
    enum { STEP = 184 / MENU_ITEMS };
    clear(); title("DSO-TC2", bat_mv, charging);
    for (int i = 0; i < MENU_ITEMS; i++) { int y = 30 + STEP * i; if (i == sel) box(0, y, 136, STEP - 6, SEL); 
        text(8, y + STEP / 2 - 11, LIST(5, i, "Oscilloscope\0Component test\0Generator\0Calibrate zero\0Language", "Oszilloskop\0Bauteiltester\0Generator\0Nullabgleich\0Sprache", "Осциллограф\0Тестер деталей\0Генератор\0Калибровка нуля\0Язык"), i == sel ? WHITE : GREY); }
    box(144, 30, 168, 178, BAR); icon(sel, 192, 58);
    if (sel == MENU_SCOPE) {
        signed_value(o, (s64)vds[u->vd] * (u->x10 ? 10000 : 1000), UV); o += len(o); cat(o, ", "); ui_value(o + 2, ui_tb_us(u), US);
        b = LIST(4, !!u->ac * 2 + !!u->x10, "DC, probe X1\0DC, probe X10\0AC, probe X1\0AC, probe X10", "DC, Tastkopf X1\0DC, Tastkopf X10\0AC, Tastkopf X1\0AC, Tastkopf X10", "DC, щуп X1\0DC, щуп X10\0AC, щуп X1\0AC, щуп X10");
    } else if (sel == MENU_GEN) { o = num(o, q->khz); cat(o, TEXT(" kHz, ", " kHz, ", " кГц, ")); o = num(o + 6, q->duty); cat(o, " %"); b = TEXT("output 5 V", "Ausgang 5 V", "выход 5 В"); }
    else if (sel == MENU_TESTER) { cat(o, TEXT("3 sockets: 1 2 3", "3 Kontakte: 1 2 3", "3 гнезда: 1 2 3")); b = TEXT("part, then TEST", "Bauteil, dann TEST", "деталь, затем TEST"); }
    else if (sel == MENU_LANG) { cat(o, TEXT("English", "Deutsch", "Русский")); b = TEXT("OK - next one", "OK - andere", "OK - другой"); }
    else { cat(o, TEXT("about 3 seconds", "etwa 3 Sekunden", "около 3 секунд")); b = TEXT("take the probe off", "Tastkopf abnehmen", "щуп снять"); }
    text(228 - 4 * len(a), 134, a, WHITE); text(228 - 4 * len(b), 160, b, GREY);
    text(20, 221, TEXT("UP, DOWN - choose, OK - open", "AUF, AB - Auswahl, OK - Start", "ВВЕРХ, ВНИЗ - выбор, OK - вход"), AXIS);
}
int gen_key(struct gen *g, int up)
{
    int *v = g->sel ? &g->duty : &g->khz, was = *v;
    *v = g->sel ? clamp(*v + up, 0, 100) : clamp(*v + up, 1, 80); return *v != was;
}
void ui_gen(const struct gen *g)
{
    char t[16]; clear(); title(TEXT("Generator, 5 V", "Generator, 5 V", "Генератор, 5 В"), 0, 0);
    for (int i = 0; i < 2; i++) {
        int y = 32 + 44 * i; if (i == g->sel) box(8, y, W - 16, 40, SEL);
        text(20, y + 12, i ? TEXT("Duty", "Tastgrad", "Заполнение") : TEXT("Frequency", "Frequenz", "Частота"), i == g->sel ? WHITE : GREY);
        cat(num(t, i ? g->duty : g->khz), i ? " %" : TEXT(" kHz", " kHz", " кГц")); big(W - 20 - 16 * len(t), y + 4, t, i == g->sel ? WHITE : TRACE);
    }
    for (int p = 0; p < 4; p++) {                                                    /* the wave as it comes out */
        int x = 24 + 68 * p, w = 68 * g->duty / 100;
        box(x, 140, w, 2, TRACE); box(x + w, 190, 68 - w, 2, TRACE);
        if (w > 0 && w < 68) { box(x, 140, 2, 52, TRACE); box(x + w, 140, 2, 52, TRACE); }
    }
    text(20, 216, TEXT("OK - other line, MENU - exit", "OK - andere Zeile, MENU - Ende", "OK - другая строка, MENU - выход"), AXIS);
}
void ui_note(const char *head_, const char *a, const char *b) { clear(); title(head_, 0, 0); text(W / 2 - 4 * len(a), 96, a, WHITE); text(W / 2 - 4 * len(b), 120, b, GREY); }
#endif
