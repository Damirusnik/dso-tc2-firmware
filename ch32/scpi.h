/* The second language on the USB port: SCPI, the way a Hameg HMO1002 answers. PulseView and sigrok-cli (driver hameg-hmo) read the signal and change
 * the settings with it, no program of ours is needed. That model because its driver works over a serial port and takes the samples as numbers in
 * volts: the one for Rigol (rigol-ds) repeats its question too early there, or wants a line feed as the last sample. Written from the behaviour of
 * libsigrok 0.5.2. Channel 2 and the logic channels are always off. A picture is 12 divisions in 1200 points. Included by main.c. */
#define SC_N 1200
static u32 sc_ns, sc_seq;
static int sc_tb = -1;                    /* the time per division that the computer knows: it does not ask again, so this holds while it reads */
static u32 asked_t, sent_seq;             /* last answer with samples: time, number of the capture */

static void word(const char *s) { while (*s && outn < sizeof out - 2) out[outn++] = *s++; }
static void num10(s64 v, const char *tail) { if (v < 0) { word("-"); v = -v; } putn("", (u32)v); word(tail); }
/* "0.0002", "-1.5E+03" -> billionths */
static s64 nano(const char *p)
{
    s64 v = 0; int neg, e = 9, dot = 0;
    while (*p == ' ') p++;
    neg = *p == '-'; if (neg || *p == '+') p++;
    for (; *p == '.' || (*p >= '0' && *p <= '9'); p++) {
        if (*p == '.') dot = 1; else if (v < 100000000000000) { v = v * 10 + *p - '0'; e -= dot; } else e += !dot;
    }
    if ((*p | 32) == 'e') { int n = *++p == '-', x = 0; if (n || *p == '+') p++; while (*p >= '0' && *p <= '9' && x < 99) x = x * 10 + *p++ - '0'; e += n ? -x : x; }
    for (; e > 0 && v < 100000000000000000; e--) v *= 10;
    for (; e < 0; e++) v /= 10;
    return neg ? -v : v;
}
static u32 sc_div(void) { return sc_tb >= 0 && sc_ns ? sc_ns : ui_tb_us(&u) * 1000; }                 /* ns per division; the computer may have asked for less than our fastest setting */
static s64 sc_code(void) { return (s64)ui_mv_div(&u) * (u.x10 ? 10 : 1) * (1000000 / GAIN); }          /* billionths of a volt per code */

/* #8, eight digits, the points as 32-bit floating point numbers, line feed. fb is free between two pictures */
static void sc_data(int channel)
{
    const u32 t = CYC; const u8 *lo, *hi; int w, mid, head; u8 *b = fb;
    if (sc_tb >= 0 && sc_tb != u.tb) { u.tb = sc_tb; disarm(); g.n = 0; redraw = 1; }
    while (u.run && !ui_rolls(&u) && (!g.n || (u.mode == AUTO && sc_seq == cap_seq)) && CYC - t < 700000 * MHZ && !key_ready) { usb_poll(); scope_loop(); }       /* a new one every time */
    head = ui_roll_rows(&lo, &hi, &w, &mid); if (!ui_rolls(&u)) head = 0;
    const s64 step = (s64)((uint64_t)g.rate * sc_div() / 1000 * 12 * 65536 / (1000000ull * SC_N)); const s32 half = (s32)(step * (SC_N / 2) >> 16) + 2;      /* samples per point, 16.16 */
    const s32 c = m.trig >= half && m.trig + half < (s32)g.n ? m.trig : (s32)g.n / 2; const uint64_t volt = ((uint64_t)sc_code() << 36) / 1000000000;       /* of 1/16 code, in 2^-40 V */
    b[0] = '#'; b[1] = '8'; for (u32 i = 9, v = SC_N * 4; i > 1; i--, v /= 10) b[i] = '0' + v % 10;
    for (u32 k = 0, at = 10; k < SC_N; k++) {
        const s32 x = (s32)k - SC_N / 2; s32 v = 0;
        if (channel != 1) ;
        else if (g.n && !u.held) {
            s64 p = ((s64)c << 16) + x * step; if (p < 0) p = 0;
            if (p >> 16 >= (s64)g.n - 1) p = ((s64)g.n - 1) << 16;
            const u32 i = p >> 16, f = p >> 12 & 15; v = g.s[i] * (16 - f) + (f ? g.s[i + 1] * f : 0) - g.zero * 16;
        } else {                          /* roll, or NORMAL without a new event: what the screen shows, 32 rows per division */
            s32 a = w / 2 + (s32)((s64)x * 12 * 32 * sc_div() / (ui_tb_us(&u) * 1000) / SC_N); if (a >= 0 && a < w) { a = (a + head) % w; if (lo[a] <= hi[a]) v = (2 * mid - lo[a] - hi[a]) * (GAIN / 4) - u.pos * 16; }
        }
        u32 f = 0; uint64_t q = (v < 0 ? -v : v) * volt;
        if (q) { int e = 127 + 23 - 40; while (q >> 24) { q >>= 1; e++; } while (!(q >> 23)) { q <<= 1; e--; } f = (u32)(v < 0) << 31 | (u32)e << 23 | ((u32)q & 0x7FFFFF); }
        u32 h = f >> 16 & 255, l = f >> 8 & 255;                     /* sigrok leaves software flow control on, and the system then swallows the bytes 0x11 and 0x13 */
        if (h == 0x11 || h == 0x13) { if (l < 128) h--, l = 255; else h++, l = 0; }
        if (l == 0x11 || l == 0x13) l++;
        f = (f & 0xFF000000) | h << 16 | l << 8;
        for (int i = 0; i < 4; i++, f >>= 8) { b[at++] = f; if (at == 1024) { if (!send_part(b, at, 0)) return; at = 0; } }
        if (k == SC_N - 1) { b[at++] = '\n'; send(b, at); }
    }
    sc_seq = sent_seq = cap_seq; asked_t = CYC;
}

static int sc_is(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a == *b; }
/* 0 = samples were sent, 2 = more commands will follow at once */
static u32 scpi1(const char *p)
{
    char w[28]; u32 n = 0, ask; int old = scale(), set = 1; const int one = u.x10 ? 10 : 1;
    while ((*p == ':' || *p == '*') && n < sizeof w - 10) {          /* long or short words, capital or small letters: four letters, three if the fourth is a vowel */
        u32 len = 0; w[n++] = *p++;
        for (; (*p | 32) >= 'a' && (*p | 32) <= 'z'; p++) if (len++ < 4) w[n++] = *p & ~32;
        if (len > 4) { char v = w[n - 1]; if (v == 'A' || v == 'E' || v == 'I' || v == 'O' || v == 'U') n--; }
        for (; *p >= '0' && *p <= '9'; p++) if (len++ < 8) w[n++] = *p;
    }
    w[n] = 0; ask = *p == '?'; if (ask) p++;
    while (*p == ' ') p++;
    const char a = *p & ~32; outn = 0;
#define IS(s) sc_is(w, s)
    const int time = IS(":TIM:SCAL"), volt = IS(":CHAN1:SCAL"), coup = IS(":CHAN1:COUP"), slope = IS(":TRIG:A:EDGE:SLOP"), level = IS(":TRIG:A:LEV1"), sweep = IS(":TRIG:A:MODE");
    if (ask) {
        static const char *const fixed[][2] = { { "*IDN", "HAMEG,HMO1002,DSO-TC2," NAME }, { "*OPC", "1" }, { ":CHAN1:STAT", "1" }, { ":CHAN2:SCAL", "1" }, { ":CHAN2:COUP", "DCL" }, { ":PROB1:SET:ATT:UNIT", "V" }, { ":PROB2:SET:ATT:UNIT", "V" },
            { ":TIM:DIV", "12" }, { ":TRIG:A:SOUR", "CH1" }, { ":TRIG:A:PATT:SOUR", "\"\"" }, { ":POD1:THR", "TTL" }, { ":ACQ:HRES", "OFF" }, { ":ACQ:PEAK", "OFF" } };
        if (IS(":CHAN1:DATA") || IS(":CHAN2:DATA")) { sc_data(w[5] - '0'); return 0; }
        if (IS("*IDN")) { sc_tb = -1; if (mode == M_MENU && HAS_TESTER) enter(M_SCOPE); }
        for (u32 i = 0; i < sizeof fixed / sizeof *fixed; i++) if (IS(fixed[i][0])) word(fixed[i][1]);
        if (outn) ;
        else if (time) { if (sc_tb < 0) { sc_tb = u.tb; sc_ns = ui_tb_us(&u) * 1000; } num10(sc_div(), "e-9"); }
        else if (volt) { const u32 v = ui_mv_div(&u) * one; num10(v > 10000 ? 10000 : v, "e-3"); }               /* the list of the driver ends at 10 V, the samples do not depend on it */
        else if (coup) word(u.ac ? "ACL" : "DCL");
        else if (slope) word(u.fall ? "NEG" : "POS");
        else if (level) num10(m.level * sc_code() / 1000, "e-6");
        else if (sweep) word(u.mode == AUTO ? "AUTO" : "NORM");
        else if (IS(":ACQ:SRAT")) num10((s64)(SC_N / 12) * 1000000 / (sc_div() / 1000), "");
        else word("0");                                              /* the other channels, questions that are not known: an answer, or the program waits for it */
        out[outn++] = '\n'; send(out, outn); return 2;
    }
    if (IS(":RUN")) u.run = 1;
    else if (IS(":STOP")) { u.run = 0; u.waiting = 0; }
#if HAS_AUTO
    else if (IS(":AUT")) { auto_step = 0; m = (struct meas){ 0 }; redraw = 1; sc_tb = -1; return 2; }
#endif
    else if (time) {
        const int was = u.tb; u.tb = ui_tb_last(); s64 v = nano(p), last = (s64)ui_tb_us(&u) * 1000; if (v > last) v = last;
        u.tb = was; if (v >= 1000 && (u.run || !u.held)) { for (u.tb = 0; (s64)ui_tb_us(&u) * 1000 < v; u.tb++); sc_ns = (u32)v; sc_tb = u.tb; }      /* the next slower one of ours; faster than the fastest: the same samples, drawn wider */
    }
    else if (volt) { if (u.run) { s64 v = nano(p) / 1000000 / one; for (u.vd = 0; u.vd < 9 && ui_mv_div(&u) < v; u.vd++); } }
    else if (coup) { if (u.run) u.ac = a == 'A'; }
    else if (slope) u.fall = a == 'N';
    else if (level) { s64 v = nano(p) / sc_code(); u.level = v > 900 ? 900 : v < -900 ? -900 : (int)v; u.level_auto = 0; }
    else if (HAS_SLOW && sweep) { u.mode = a == 'N' ? NORMAL : AUTO; u.run = 1; }
    else set = 0;
    if (set) { auto_step = -1; redraw = 1; disarm(); if (old != scale()) g.n = 0; }
    return 2;
#undef IS
}
/* several commands in one line, a semicolon between them */
static u32 scpi(const char *p) { for (;; p++) { u32 r = scpi1(p); while (*p && *p != ';') p++; if (!*p) return r; } }
