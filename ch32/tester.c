#include "tester.h"
typedef uint8_t u8; typedef uint16_t u16;
#ifndef LEAN
#define LEAN 0
#endif
enum { W = 320, H = 240, TITLE = 0x2B12, SOCKET = 0x7FFF, PANEL_ = 0x2945, INK = 0xFFFF, GREEN = 0x07E0, DARK = 0x0000, OUTLINE = 0x5D9F };

struct obj { const u8 *name, *dots; int len, size, x, y, fg, bg, x2, y2, fill; };
static int be(const u8 *p) { return p[0] << 8 | p[1]; }
/* next object at p; its length, or 0 if the rest is not an object. The page ends with up to five bytes that are not one. */
static unsigned next(const u8 *p, unsigned n, struct obj *o)
{
    unsigned k = 0, d = 0; while (k < n && p[k]) k++;
    if (!k || k > 60 || k + 10 > n) return 0;
    o->name = p; o->len = k; o->fill = k == 4 && p[0] == 'F' && p[1] == 'i' && p[2] == 'l' && p[3] == 'l';
    const u8 *q = p + k + 1;
    if (o->fill) { if (k + 11 > n) return 0; o->x = be(q); o->y = be(q + 2); o->x2 = be(q + 4); o->y2 = be(q + 6); o->fg = be(q + 8);
        if (o->x2 == W) o->x2 = W - 1;                              /* the infrared page fills one dot too far */
        return o->x <= o->x2 && o->y <= o->y2 && o->x2 < W && o->y2 < H ? k + 11 : 0; }
    o->size = q[0]; o->x = be(q + 1); o->y = be(q + 3); o->fg = be(q + 5); o->bg = be(q + 7); o->dots = q + 9;
    if (o->size < 8 || o->size > 96 || o->x >= W || o->y >= H) return 0;
    for (unsigned i = 0; i < k;) { int two = p[i] >= 0x80, w = two ? o->size : o->size / 2; d += (w + 7) / 8 * o->size; i += 1 + two; }
    return k + 10 + d <= n ? k + 10 + d : 0;
}
static int same(const struct obj *o, const char *s) { int i = 0; while (i < o->len && s[i] && o->name[i] == (u8)s[i]) i++; return i == o->len && !s[i]; }

static void box(int x1, int y1, int x2, int y2, int c) { lcd_window(x1, y1, x2, y2); lcd_fill(c, (x2 - x1 + 1) * (y2 - y1 + 1)); }
static __attribute__((noinline)) void line(int x1, int y1, int x2, int y2) { box(x1, y1, x2, y2, GREEN); }          /* one argument less in some forty calls */
static void frame(int x1, int y1, int x2, int y2, int c) { box(x1, y1, x2, y1, c); box(x1, y2, x2, y2, c); box(x1, y1, x1, y2, c); box(x2, y1, x2, y2, c); }
static void rounded(int x1, int y1, int x2, int y2, int c, int top_only)
{
    static const u8 in[6] = { 6, 4, 3, 2, 1, 1 };
    for (int i = 0; i < 6; i++) { box(x1 + in[i], y1 + i, x2 - in[i], y1 + i, c); if (!top_only) box(x1 + in[i], y2 - i, x2 - in[i], y2 - i, c); }
    box(x1, y1 + 6, x2, top_only ? y2 : y2 - 6, c);
}
static void glyphs(const struct obj *o)
{
    const u8 *d = o->dots; int x = o->x, s = o->size;
    for (int i = 0; i < o->len;) {
        int two = o->name[i] >= 0x80, w = two ? s : s / 2, row = (w + 7) / 8, vw = x + w > W ? W - x : w, vh = o->y + s > H ? H - o->y : s;
        if (vw > 0) {
            lcd_window(x, o->y, x + vw - 1, o->y + vh - 1);
            for (int j = 0; j < vh; j++) for (int k = 0; k < vw; k++) lcd_dot(d[j * row + k / 8] & 0x80 >> k % 8 ? o->fg : o->bg);
        }
        d += row * s; x += w; i += 1 + two;
    }
}
static void sockets(void)                          /* 2 x 7 contacts, the texts 1 2 3 1 2 3 2 / K A A 1 2 3 3 follow in the page */
{
    box(84, 156, 283, 231, SOCKET);
    for (int r = 0; r < 2; r++) for (int i = 0; i < 7; i++) { int x = (i < 3 ? 96 : 100) + 24 * i, y = 163 + 31 * r; frame(x, y, x + 20, y + 29, TITLE); }
    box(44, 225, 83, 229, TITLE); rounded(22, 219, 46, 233, SOCKET, 0);
}
/* The byte before the number of objects says where a part with two leads sits: 0 = sockets 1 and 2, 1 = 1 and 3, 2 = 2 and 3 (all three seen on the device).
 * The symbol stands between the two numbers, a wire goes from each end down to its number. */
static int pair; static const short num[3] = { 16, 160, 304 };
static int middle(void) { return pair == 0 ? 88 : pair == 2 ? 232 : 160; }
static void wires(int half, int y)
{
    if (pair > 2) return;
    int a = num[pair == 2], b = num[pair ? 2 : 1], m = middle();
    line(a - 1, y, m - half, y + 2); line(m + half - 1, y, b + 1, y + 2); line(a - 1, y, a + 1, 205); line(b - 1, y, b + 1, 205);
}
static __attribute__((noinline)) void body(int x1, int y1, int x2, int y2) { line(x1, y1, x2, y2); box(x1 + 3, y1 + 3, x2 - 3, y2 - 3, DARK); }      /* of a resistor */
/* LEAN: the trial in RAM leaves out the symbols that have been looked at on the device, to have room for the longest page; the flash build has them all */
static void symbol(int code)
{
    int m = middle();
    if (code == PG_RESISTOR && (pair == 5 || pair == 7)) {          /* a trimmer with socket 1 or 3 in the middle: one between 1 and 3, the other below, between two neighbours */
        int x = pair == 5 ? 88 : 232; pair = 1; wires(44, 159);
        body(116, 145, 203, 175); body(x - 44, 209, x + 43, 238);
        line(x - 55, 222, x - 45, 224); line(x + 44, 222, x + 55, 224);
    } else if (code == PG_RESISTOR && (LEAN < 1 || pair == 4)) for (int k = 0, two = pair == 4; k <= two; k++) {         /* 4: two of them with socket 2 in the middle, a trimmer */
        if (two) pair = 2 * k, m = middle();
        wires(44, 164); body(m - 44, 150, m + 43, 180);
    }
    if (code == PG_CELL && (pair < 3 || (pair > 8 && pair < 12))) {          /* 0 to 2: plus on the left, 9 to 11: on the right */
        static const signed char bar[4][4] = { { -7, 5, -1, 35 }, { 2, 8, 8, 31 }, { -21, 10, -13, 11 }, { -18, 7, -17, 15 } };
        int r = pair > 8; if (r) pair -= 9;
        m = middle(); wires(7, 149);
        for (int i = 0; i < 4; i++) { const signed char *b = bar[i]; line(m + (r ? -b[2] : b[0]), 130 + b[1], m + (r ? -b[0] : b[2]), 130 + b[3]); }
    }
    if (LEAN < 1 && code == PG_CAPACITOR) { wires(8, 164); line(m - 10, 144, m - 7, 186); line(m + 6, 144, m + 9, 186); }
    if (code == PG_INDUCTOR) {                     /* between the two values: four arcs */
        static const u8 arc[12] = { 8, 6, 4, 3, 2, 2, 1, 1, 0, 0, 0, 0 };
        wires(40, 148);
        for (int k = 0; k < 4; k++) for (int j = 0; j < 12; j++) { int x = m - 40 + 20 * k, y = 139 + j, a = arc[j], b = j ? arc[j - 1] + 1 : 10; if (b < a + 3) b = a + 3; if (b > 10) b = 10; line(x + a, y, x + b - 1, y); line(x + 20 - b, y, x + 19 - a, y); }
    }
}
/* a diode is a letter of the page with its own short wires, a transistor one of 96 dots: join them to the numbers beside them */
static void leads(const struct obj *o)
{
    if (o->len == 2 && o->size == 32 && o->fg == GREEN && o->name[0] >= 0x80 && o->y < 180) { pair = o->x < 108 ? 0 : o->x > 180 ? 2 : 1; wires(16, o->y + 15); }
    if (o->len == 2 && o->size == 32 && o->fg == GREEN && o->name[0] >= 0x80 && o->y > 200) {           /* the lower of two diodes, between two neighbours */
        int a = o->x < 144 ? 32 : 176; line(a, o->y + 15, o->x - 1, o->y + 17); line(o->x + 32, o->y + 15, a + 111, o->y + 17);
    }
    if (o->len == 1 && o->size == 96 && o->x > 40 && o->x < 96 && o->y > 4 && o->y < 140) {
        int k = 0; while (k < 47 && !(o->dots[k / 8] & 0x80 >> k % 8)) k++;             /* the upper lead */
        line(32, o->y + 47, o->x - 1, o->y + 49); line(o->x + k, o->y - 3, 143, o->y - 1);
        for (k = 47; k && !(o->dots[95 * 6 + k / 8] & 0x80 >> k % 8);) k--;             /* and the lower one */
        line(o->x + k - 1, o->y + 96, 143, o->y + 98);
    }
}
/* what the page leaves out of a transistor: the arrow of the channel (low two bits: 1 N, 2 P) and a diode between the two right leads (0x40 up, 0x80 down) */
static void extras(int code, int t)
{
    if (code == PG_PMOS) for (int i = 0; i < 10; i++) { int h = i / 2, x = (t & 3) == 2 ? 99 - i : 90 + i; line(x, 138 - h, x, 139 + h); }
    if (!(t & 0xC0)) return;
    line(121, 91, 122, 186); line(116, t & 0x80 ? 143 : 133, 127, t & 0x80 ? 144 : 134);
    for (int i = 0; i < 8; i++) { int w = i * 5 / 7, y = t & 0x80 ? 142 - i : 135 + i; line(121 - w, y, 122 + w, y); }
}
/* infrared: a wave above each of the two codes, high bit first; low 5 dots, then high 5 dots for a 0 and 10 for a 1 */
static void wave(const u8 *c)
{
    for (int i = 0, x = 58, y = 65; i < 32; i++) {
        if (i == 16) x = 58, y = 161;
        int w = c[i / 8] & 0x80 >> i % 8 ? 15 : 10;
        line(x, y, x, y + 31); line(x, y + 31, x + 5, y + 31); line(x + 5, y, x + 5, y + 31); line(x + 5, y, x + w, y);
        x += w; line(x, y, x, y + 31);
    }
}
static void tabs(int active)
{
    static const short x[4][2] = { { 4, 77 }, { 79, 159 }, { 161, 236 }, { 238, 315 } };
    for (int i = 0; i < 4; i++) if (i != active) rounded(x[i][0], 14, x[i][1], 47, TITLE, 1);
    box(0, 48, W - 1, 48, TITLE);
}
static void voltmeter(int y)
{
    static const u8 half[11] = { 10, 10, 10, 9, 9, 9, 8, 7, 6, 4, 2 };
    for (int j = -10; j <= 10; j++) { int a = half[j < 0 ? -j : j]; box(244 - a, y + j, 244 + a, y + j, INK); if (a > 2 && j > -9 && j < 9) box(246 - a, y + j, 242 + a, y + j, PANEL_); }
    for (int i = 0; i < 9; i++) { box(240 + i / 2, y - 4 + i, 241 + i / 2, y - 4 + i, INK); box(248 - i / 2, y - 4 + i, 249 - i / 2, y - 4 + i, INK); }
    box(200, y, 233, y, INK); box(255, y, 288, y, INK); box(200, y, 200, y + 12, INK); box(288, y, 288, y + 12, INK); frame(197, y + 12, 203, y + 18, INK); frame(285, y + 12, 291, y + 18, INK);
}

static int shown;                                  /* what is on the screen: 0 nothing known, a result code, 32 + tab, 64 + item of the Function page */
static int unknown;
int tester_unknown(void) { return unknown; }
void tester_reset(void) { shown = 0; }
int tester_page(int code, const u8 *p, unsigned n)
{
    struct obj o; unsigned at = 0, k; int count = 0, tab = -1, item = 0, fn = 0, y0 = H;
    while ((k = next(p + at, n - at, &o))) {       /* first look: what kind of page is it */
        if (!o.fill && o.y == 24 && o.size == 16 && o.bg == 0) tab = same(&o, "Setting") ? 0 : same(&o, "Function") ? 1 : same(&o, "Explain") ? 2 : same(&o, "About") ? 3 : tab;
        if (!o.fill && o.size == 16 && o.x == 46 && o.y >= 64 && o.y <= 208 && o.fg == GREEN && (o.y - 64) % 24 == 0) fn = 1, item = (o.y - 64) / 24 + 1;
        if (o.y < y0) y0 = o.y;
        at += k; count++;
    }
    int good = count && n - at <= 5 && n > at && p[n - 1] == count;
    unknown = 0; if (!count) return -1;
    if (code >= PG_TESTING && code < PG_MENU && tab < 0) {                            /* a result: a new screen every time */
        box(0, 0, W - 1, 39, TITLE); box(0, 40, W - 1, H - 1, DARK);
        pair = n - at == 2 ? p[at] : 1; if (code <= PG_FAIL) sockets(); else symbol(code);
        shown = code;
        if (!(0x39FE >> code & 1) || (code == PG_CELL && p[n - 2] > 2 && (p[n - 2] < 9 || p[n - 2] > 11)) || (code == PG_PMOS && (p[n - 2] & 0x3C) != 0x14) || ((code == PG_NPN || code == PG_IGBT) && p[n - 2] & 0x3C) || (code >= PG_RESISTOR && code <= PG_INDUCTOR && p[n - 2] > 2 && !(code == PG_RESISTOR && p[n - 2] != 3 && p[n - 2] != 6 && p[n - 2] < 8))) unknown = code << 8 | p[n - 2];         /* 1 to 8 and 11 to 13 are known */
    } else if (tab >= 0) {                                                           /* settings, functions, explanation, about */
        if (shown != 32 + tab || tab == 1) { box(0, 0, W - 1, H - 1, DARK); tabs(tab); if (tab == 1) rounded(188, 56, 300, 232, PANEL_, 0); }
        if (tab == 0) { frame(154, 163, 257, 179, OUTLINE); frame(154, 196, 257, 212, OUTLINE); }
        shown = tab == 1 && fn ? 64 + item : 32 + tab;
    } else if (fn && shown != 64 + item) {                                           /* another function: the list stays, the panel on the right is new */
        if (shown != 33 && shown < 64) { box(0, 0, W - 1, H - 1, DARK); tabs(1); }   /* the page with the tabs was missed */
        rounded(188, 56, 300, 232, PANEL_, 0); if (item == 2) voltmeter(190);
        if (item == 5 || item == 6) { frame(198, 64, 232, 112, 0xBC40); for (int i = 0; i < 3; i++) box(205 + 10 * i, 113, 206 + 10 * i, 190, 0xBC40); }      /* sensor */
        if (item == 3) frame(190, 144, 293, 160, OUTLINE);
        shown = 64 + item;
    }
    for (at = 0; (k = next(p + at, n - at, &o)); at += k) { if (o.fill) box(o.x, o.y, o.x2, o.y2, o.fg); else { if (shown > PG_FAIL && shown < PG_MENU) leads(&o); glyphs(&o); } }
    if (n - at == 2 && (shown == PG_PMOS || shown == PG_IGBT || shown == PG_NPN)) extras(shown, p[at]);
    if (n - at == 5 && shown == PG_IR) wave(p + at);                                 /* the four bytes of the code stand in front of the number of objects */
    return good ? count : -1 - count;
}
int tester_battery(const u8 *p, unsigned n)
{
    struct obj o; unsigned at = 0, k;
    while ((k = next(p + at, n - at, &o))) {
        if (!o.fill && o.len > 8 && o.name[0] == 'V' && o.name[1] == 'b' && o.name[2] == 'a') {
            int v = 0, digits = -1;
            for (int i = 4; i < o.len; i++) { int c = o.name[i]; if (c == '.') digits = 0; else if (c >= '0' && c <= '9') { if (digits < 3) v = v * 10 + c - '0', digits += digits >= 0; } else if (digits >= 0) break; }
            for (; digits >= 0 && digits < 3; digits++) v *= 10;
            return digits < 0 ? 0 : v;
        }
        at += k;
    }
    return 0;
}
