/* Pages of the component tester: the MM32 sends every page over SPI as a list of texts with their dot pictures and of filled boxes.
 * The title bar, the sockets, the tabs and the symbols of two-pin parts are not in the list, they are drawn here.
 * No hardware access: the three functions below come from the program (main.c) or from the computer (host.c). */
#ifndef TESTER_H
#define TESTER_H
#include <stdint.h>
enum { PG_TESTING = 1, PG_FAIL, PG_DIODE, PG_RESISTOR, PG_CAPACITOR, PG_INDUCTOR, PG_PMOS, PG_IGBT, PG_NPN = 11, PG_CELL = 12, PG_IR, PG_MENU = 14, PG_MENU_KEY = 15 };
void lcd_window(int x1, int y1, int x2, int y2);   /* inclusive; then exactly (x2 - x1 + 1) * (y2 - y1 + 1) dots follow */
void lcd_dot(unsigned colour);                     /* RGB565 */
void lcd_fill(unsigned colour, unsigned n);
/* draws the page without the 3-byte header; number of objects, or -1 - objects if the page is damaged: then only the good part is drawn */
int tester_page(int code, const uint8_t *p, unsigned n);
int tester_unknown(void);                          /* the last page was of a kind nobody has seen: code << 8 | byte before the number of objects; else 0 */
void tester_reset(void);                           /* the next page starts on a cleared screen */
int tester_battery(const uint8_t *p, unsigned n);  /* mV from "Vbat = 3.79V", 0 = not on this page */
#endif
