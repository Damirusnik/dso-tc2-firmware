/* Screens of the scope, the menu and the generator, 320x240, 16 colours. No hardware access: the same file is built for the chip and
 * for the computer. The chip has no room for a whole picture, so everything is drawn in strips of STRIP rows, top to bottom. */
#ifndef UI_H
#define UI_H
#include <stdint.h>
enum { W = 320, HT = 240 };
#ifndef STRIP
#define STRIP 16                                   /* rows in fb */
#endif
/* Texts: English, German, Russian. With TXT = 0, 1 or 2 only that language is built in (the trials for RAM), else ui_lang chooses at run time.
 * CP1251: no umlauts. TEXT is one text, LIST text i out of n in a row, TEXT4 four short ones in a row, the same in English and German: ui_word takes one out */
enum { EN, DE, RU, LANGS };
const char *ui_word(const char *s, int n);         /* skips n texts */
#ifdef TXT
#define ui_lang ((int)TXT)
#if TXT == 0
#define TEXT(en, de, ru) en
#elif TXT == 1
#define TEXT(en, de, ru) de
#else
#define TEXT(en, de, ru) ru
#endif
#define LIST(n, i, en, de, ru) ui_word(TEXT(en, de, ru), i)
#if TXT == 2
#define TEXT4(latin, ru) ru
#else
#define TEXT4(latin, ru) latin
#endif
#else
extern int ui_lang;
#define TEXT(en, de, ru) ui_word(en "\0" de "\0" ru, ui_lang)
#define LIST(n, i, en, de, ru) ui_word(en "\0" de "\0" ru, ui_lang * (n) + (i))
#define TEXT4(latin, ru) ui_word(latin "\0" ru, ui_lang == RU ? 4 : 0)
#endif
#ifndef HSHIFT
#define HSHIFT 2                                   /* level histogram: one bin holds 1 << HSHIFT codes, 2 bytes per bin */
#endif
enum { LINE, PANEL, BIG, LAYOUTS };                /* where the readings go: one line, a panel on the right, large on top */
/* what UP and DOWN change, OK takes the next one: in the order of their places in the two bars */
#ifndef BARS
#define BARS 4
#endif
#if BARS == 1                                      /* all but the time in the lower bar */
enum { T_TIME, T_VOLT, T_POS, T_COUP, T_PROBE, T_MODE, T_EDGE, T_LEVEL, ITEMS };
#elif BARS == 2                                    /* 0 V beside the time */
enum { T_TIME, T_POS, T_VOLT, T_COUP, T_PROBE, T_MODE, T_EDGE, T_LEVEL, ITEMS };
#elif BARS == 4                                    /* the two scales on top: OK goes between them; held for 0.7 s it goes to the other bar */
enum { T_TIME, T_VOLT, T_POS, T_COUP, T_PROBE, T_MODE, T_EDGE, T_LEVEL, ITEMS };
#else                                              /* time and trigger on top, the input below */
enum { T_TIME, T_MODE, T_EDGE, T_LEVEL, T_VOLT, T_POS, T_COUP, T_PROBE, ITEMS };
#endif
enum { AUTO, NORMAL, SINGLE, MODES };
enum { ZERO = 1792, GAIN = 100 };                  /* ADC code of 0 V, codes per division: the same in every range of the DSO-TC2 */
struct ui {
    int run, tb, vd;                               /* running?, index of time/div, index of volts/div = range code of the MM32 */
    int sel, layout, ac, x10, fall, mode;          /* chosen item; layout; coupling; probe x10; falling edge; trigger mode */
    int level, level_auto, pos;                    /* trigger level and the value in the middle of the screen, ADC codes above 0 V */
    int bat_mv, charging, waiting;                 /* battery, 0 = not known; NORMAL or SINGLE without a trigger yet */
    int held;                                      /* the last event stays on the screen, but its samples are gone: the buffer waits for the next one */
    int other;                                     /* BARS 4: the item that was chosen last in the other bar */
};
struct ui_place { short x, y, w; }; extern const struct ui_place place[ITEMS];            /* where an item stands in the bars */
struct sig { const uint16_t *s; uint32_t n, rate; int zero, gain; };                  /* 12-bit samples, samples per second */
struct meas { uint32_t freq_hz, duty; int lo, hi, mean, rms, level, trig, fast; };    /* codes above 0 V (mean, rms: x 16), duty in %, sample of the trigger or -1, 1 = the signal is too fast for this time/div */
extern uint8_t fb[W * STRIP / 2];                  /* left dot of each pair in the high half */
extern int ui_top;                                 /* first row of the strip that the draw functions make */
extern const uint16_t palette[16];                 /* RGB565 */
void ui_defaults(struct ui *u);
void ui_adjust(struct ui *u, int up);              /* UP: 1, DOWN: -1 */
void ui_ok(struct ui *u, int held);                /* OK, short or long */
int ui_back(struct ui *u);                         /* long TEST: the chosen level or position back to its start; 0 = nothing to do here, change the layout */
void ui_layout(struct ui *u);                      /* the next one; the trials in RAM have only the panel */
int ui_key(struct ui *u, char k);                  /* '<' '>' time, '-' '+' volts, ' ' run/stop, 'm' next item, 'u' 'n' up and down, 'l' layout,
                                                      'c' coupling, 'x' probe, 'e' edge, 'r' trigger mode, 'H' 'J' level, 'P' 'O' position up and down, 'h' both
                                                      back; 1 = known key */
uint32_t ui_tb_us(const struct ui *u);             /* time per division */
int ui_tb_last(void), ui_rolls(const struct ui *u);                                   /* slow settings: the trace moves through the screen */
uint32_t ui_mv_div(const struct ui *u);            /* input millivolts per division, without the probe */
int64_t ui_uv(const struct ui *u, const struct sig *g, int codes16);                  /* codes x 16 -> microvolts at the probe tip */
void measure(const struct ui *u, const struct sig *g, struct meas *m);                /* overwrites fb */
void ui_draw(const struct ui *u, const struct sig *g, const struct meas *m);
void ui_roll(const struct ui *u, int lo, int hi);  /* roll: one more column, codes above 0 V, lo > hi = gap */
void ui_roll_clear(void);
int ui_roll_rows(const uint8_t **lo, const uint8_t **hi, int *width, int *mid);                  /* rows of the picture per column; column that comes next */
int ui_autoset(struct ui *u, const struct meas *m, int step);                          /* 1 = settings changed, capture again with step + 1 */
#ifdef TXT
enum { MENU_SCOPE, MENU_TESTER, MENU_GEN, MENU_ZERO, MENU_ITEMS, MENU_LANG };
#else
enum { MENU_SCOPE, MENU_TESTER, MENU_GEN, MENU_ZERO, MENU_LANG, MENU_ITEMS };
#endif
struct gen { int khz, duty, sel; };
void ui_menu(int sel, const struct ui *u, const struct gen *q, int bat_mv, int charging);
int gen_key(struct gen *g, int up);
void ui_gen(const struct gen *g);
void ui_note(const char *title, const char *a, const char *b);                        /* a page with two lines of text */
void ui_value(char *o, uint32_t v, const char *unit);               /* three digits; four units in a row: the first for v < 1000, the next above and so on */
int ui_battery(int mv);                            /* percent, rough Li-ion curve */
extern const unsigned char *ui_glyph(unsigned char c);                                /* 8x16, leftmost dot = bit 7, CP1251 */
#endif
