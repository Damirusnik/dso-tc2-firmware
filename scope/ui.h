/* Scope screen, 320x240, 16 colours. No hardware access: the same file is built for the chip and for the computer. */
#ifndef UI_H
#define UI_H
#include <stdint.h>
enum { W = 320, HT = 240 };
#ifndef STRIP
#define STRIP 240                                  /* rows in fb: a chip with little RAM draws the screen in strips of 16 */
#endif
#ifndef HSHIFT
#define HSHIFT 0                                   /* level histogram: one bin holds 1 << HSHIFT codes, 2 bytes per bin */
#endif
enum { LINE, PANEL, BIG, LAYOUTS };                /* where the readings go: one line, a panel on the right, large on top */
struct ui {
    int run, tb, vd;                               /* running?, index of time/div, index of mV/div */
    int sel, dc, layout;                           /* what the arrow keys change: 0 time, 1 volts, 2 trigger; DC input?; layout */
    int bat_mv, charging;                          /* battery, 0 = not known */
};
struct sig { const uint16_t *s; uint32_t n, rate, vref_mv; };       /* 12-bit samples, samples per second */
struct meas { uint32_t freq_hz, vpp_mv, mean_mv, level, duty; int trig; };      /* duty in % of the time above the level */
extern uint8_t fb[W * STRIP / 2];                  /* left dot of each pair in the high half */
extern int ui_top;                                 /* first row of the strip that ui_draw makes */
extern const uint16_t palette[16];                 /* RGB565 */
void ui_defaults(struct ui *u);
int ui_key(struct ui *u, char k);                  /* '<' '>' time, '-' '+' volts, ' ' run/stop, 'm' next item, 'l' layout; 1 = known key */
uint32_t ui_span_us(const struct ui *u);           /* time across the screen */
void measure(const struct sig *g, struct meas *m); /* overwrites fb */
void ui_draw(const struct ui *u, const struct sig *g, const struct meas *m);
void ui_value(char *o, uint32_t v, const char *const unit[4]);      /* three digits, unit[0] for v < 1000, unit[1] above and so on */
int ui_battery(int mv);                            /* percent, rough Li-ion curve */
#endif
