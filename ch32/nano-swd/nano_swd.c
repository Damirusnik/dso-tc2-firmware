/* Arduino Nano (ATmega328P, 16 MHz) as a slow SWD probe for 3.3 V chips.
 * D2 = SWCLK, D3 = SWDIO, GND. Both lines need a resistor (1 to 2.2 kOhm) to 3.3 V: the Nano only pulls them low and never drives 5 V.
 * UART 500000 baud, commands: V version, S switch to SWD, X one transfer, W n words to DRW, R n words from DRW. */
#include <stdint.h>
typedef uint8_t u8; typedef uint32_t u32;
#ifdef SIM
#include "target.h"
#else
#include <avr/io.h>
#include <util/delay.h>
#define CK_LOW()  (DDRD |= 1 << 2)
#define CK_HIGH() (DDRD &= ~(1 << 2))
#define D_LOW()   (DDRD |= 1 << 3)
#define D_HIGH()  (DDRD &= ~(1 << 3))
#define D_IN()    (PIND >> 3 & 1)
#define HALF()    _delay_us(2)
static void start(void) { PORTD &= ~(3 << 2); DDRD &= ~(3 << 2); UCSR0A = 1 << U2X0; UBRR0 = 3; UCSR0C = 3 << UCSZ00; UCSR0B = 1 << RXEN0 | 1 << TXEN0; }
static u8 get(void) { while (!(UCSR0A & 1 << RXC0)); return UDR0; }
static void put(u8 c) { while (!(UCSR0A & 1 << UDRE0)); UDR0 = c; }
#endif

/* the data line changes only while the clock is held low. On the device a transfer still fails now and then, and 2 to 3 % do while another SWD probe works on wires next to these: nano.py repeats */
static void wr(u8 b) { CK_LOW(); if (b) D_HIGH(); else D_LOW(); HALF(); CK_HIGH(); HALF(); }
static u8 rd(void) { CK_LOW(); HALF(); u8 b = D_IN(); CK_HIGH(); HALF(); return b; }
static void bits(u32 v, u8 n) { while (n--) { wr(v & 1); v >>= 1; } }

/* q: bit 0 AP, bit 1 read, bits 2-3 address. Answer: 1 fine, 2 wait, 4 fault, 7 nobody there, 8 wrong parity */
static u8 once(u8 q, u32 *d) {
    u8 p = (q ^ q >> 1 ^ q >> 2 ^ q >> 3) & 1, a = 0;
    bits(1 | (q & 15) << 1 | p << 5 | 1 << 7, 8); D_HIGH(); rd();
    for (u8 i = 0; i < 3; i++) a |= rd() << i;
    if (a != 1) { rd(); D_HIGH(); if (a != 2 && a != 4) for (u8 i = 0; i < 33; i++) rd(); return a; }
    p = 0;
    if (q & 2) {
        u32 v = 0; for (u8 i = 0; i < 32; i++) { u8 b = rd(); p ^= b; v = v >> 1 | (u32)b << 31; }
        if (rd() != p) a = 8;
        rd(); *d = v;
    } else {
        rd(); u32 v = *d; for (u8 i = 0; i < 32; i++) { u8 b = v & 1; p ^= b; wr(b); v >>= 1; }
        wr(p);
    }
    bits(0, 8); D_HIGH(); return a;
}
static u8 xfer(u8 q, u32 *d) { u8 a = 2; for (u8 i = 0; i < 200 && a == 2; i++) a = once(q, d); return a; }

static u8 buf[256];
static void put32(u32 v) { for (u8 i = 0; i < 4; i++) { put(v); v >>= 8; } }
static u32 word(const u8 *b) { return b[0] | (u32)b[1] << 8 | (u32)b[2] << 16 | (u32)b[3] << 24; }

int main(void) {
    start();
    for (;;) {
        u8 c = get(), a = 1; u32 v = 0;
        if (c == 'V') { put('N'); put('1'); }
        else if (c == 'S') { for (u8 i = 0; i < 56; i++) wr(1); bits(0xE79E, 16); for (u8 i = 0; i < 56; i++) wr(1); bits(0, 8); D_HIGH(); a = xfer(2, &v); put(a); put32(v); }
        else if (c == 'X') { u8 q = get(); if (!(q & 2)) { for (u8 i = 0; i < 4; i++) buf[i] = get(); v = word(buf); } a = xfer(q, &v); put(a); put32(v); }
        else if (c == 'W') {
            u8 n = get(); if (n > 64) n = 64;
            for (int i = 0; i < n * 4; i++) buf[i] = get();
            for (u8 i = 0; i < n && a == 1; i++) { v = word(buf + 4 * i); a = xfer(1 | 3 << 2, &v); }
            if (a == 1) a = xfer(2 | 3 << 2, &v);
            put(a);
        } else if (c == 'R') {
            u8 n = get(); a = xfer(3 | 3 << 2, &v);
            for (u8 i = 0; i < n; i++) { if (a == 1) a = xfer(i + 1 < n ? 3 | 3 << 2 : 2 | 3 << 2, &v); put32(v); }
            put(a);
        }
    }
}
