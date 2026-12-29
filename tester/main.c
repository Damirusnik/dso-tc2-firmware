/* DSO-TC2 tester MCU (MM32F103RET6), runs from RAM on top of the state left by the
 * vendor firmware: clocks, SPI3, pin modes and the backlight are already set up. */
#include <stdint.h>
#include "font.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define GPIOA 0x48000000u
#define GPIOB 0x48000400u
#define GPIOC 0x48000800u
#define IDR(p) REG((p) + 0x08)
#define BSRR(p) REG((p) + 0x10)
#define SPI3_TX REG(0x40003C00)
#define SPI3_STAT REG(0x40003C08) /* bit 0: all sent, bit 2: TX full */
#define IWDG_KR REG(0x40003000)
#define CYCCNT REG(0xE0001004)
#define AIRCR REG(0xE000ED0C)
#define MHZ 96u

extern uint32_t bss_start, bss_end, stack_top;
void start(void);
void fault(void);
void irq(void);

/* status: read over SWD by run_ram.py, stays right behind the vectors */
#define VECTORS 84
__attribute__((section(".vectors"), used)) struct {
    void *vec[VECTORS];
    volatile uint32_t magic, loops, presses, last, fault, ipsr, cfsr, hfsr, bfar, stack[8];
} head = {{&stack_top, start, fault, fault, fault, fault, fault,
    /* a vendor interrupt already on its way when the core was stopped ends here */
    [7 ... VECTORS - 1] = irq}, 0, 0, 0, 0, 0, 0, 0, 0, 0, {0}};

static void feed(void) { IWDG_KR = 0xAAAA; }

__attribute__((used, noreturn)) void fault_c(uint32_t *sp) {
    uint32_t n;
    __asm volatile("mrs %0, ipsr" : "=r"(n));
    head.ipsr = n;
    head.cfsr = REG(0xE000ED28);
    head.hfsr = REG(0xE000ED2C);
    head.bfar = REG(0xE000ED38);
    for (n = 0; n < 8; n++) head.stack[n] = sp[n];
    head.fault = 1;
    for (;;) {} /* the watchdog restarts the vendor firmware */
}

__attribute__((naked, used)) void irq(void) { __asm volatile("bx lr\n"); }

__attribute__((naked, used)) void fault(void) {
    __asm volatile("mrs r0, msp\n b fault_c\n");
}

static void delay_us(uint32_t us) {
    uint32_t t = CYCCNT;
    while (CYCCNT - t < us * MHZ) {}
}

/* ---- screen: frames in the format the vendor CH32 understands ---- */
static uint8_t frame[3200];
static uint32_t len, objects;

static void put8(uint32_t v) { if (len < sizeof frame) frame[len++] = v; }
static void put16(uint32_t v) { put8(v >> 8 & 255); put8(v & 255); }

static void begin(void) { len = 3; objects = 0; }

static void text(uint32_t x, uint32_t y, uint32_t color, const char *s) {
    uint32_t n = 0;
    while (s[n]) n++;
    for (uint32_t i = 0; i < n; i++) put8('A'); /* only the count matters */
    put8(0);
    put8(32);
    put16(x); put16(y); put16(color); put16(0);
    for (uint32_t i = 0; i < n; i++)
        for (uint32_t k = 0; k < 64; k++) put8(font[(uint8_t)s[i] - 32][k]);
    objects++;
}

static void send(uint32_t code) {
    put8(objects);
    if (len >= sizeof frame) fault();
    frame[0] = code;
    frame[1] = (len - 3) >> 8;
    frame[2] = (len - 3) & 255;
    BSRR(GPIOA) = 1u << 31; /* CS = PA15 low */
    delay_us(2);
    for (uint32_t i = 0; i < len; i++) {
        while (SPI3_STAT & 4) {}
        SPI3_TX = frame[i];
    }
    while (!(SPI3_STAT & 1)) {}
    delay_us(60); /* the last byte takes 17 us to leave */
    BSRR(GPIOA) = 1u << 15;
}

/* ---- buttons, active low ---- */
enum { B_POWER = 1, B_OK = 2, B_MENU = 4, B_UP = 8, B_DOWN = 16, B_TEST = 32 };

static uint32_t buttons(void) {
    uint32_t a = ~IDR(GPIOA), b = ~IDR(GPIOB), c = ~IDR(GPIOC);
    return (b >> 13 & 7) | (c >> 8 & 3) << 3 | (a >> 8 & 1) << 5;
}

static const char *const NAME[6] = {"POWER", "OK", "MENU", "UP", "DOWN", "TEST"};

static void number(char *s, uint32_t v) {
    char t[10];
    uint32_t n = 0;
    do t[n++] = '0' + v % 10; while (v /= 10);
    while (n) *s++ = t[--n];
    *s = 0;
}

static void draw(uint32_t b) {
    const char *name = "жду кнопку";
    char num[12];
    for (uint32_t i = 0; i < 6; i++) if (b >> i & 1) name = NAME[i];
    number(num, head.presses);
    begin();
    text(56, 48, 0x07E0, "Свой код MM32");
    text(80, 84, 0xFFFF, name);
    text(80, 118, 0xFFE0, num);
    send(0x02);
}

__attribute__((naked, used)) void start(void) {
    __asm volatile("cpsid i\n ldr r0, =stack_top\n mov sp, r0\n b run\n");
}

__attribute__((used, noreturn)) void run(void) {
    for (uint32_t *p = &bss_start; p < &bss_end; p++) *p = 0;
    feed();
    REG(0xE000EDFC) |= 1u << 24; /* cycle counter on */
    REG(0xE0001000) |= 1;
    head.magic = 0x7C2A55ED;
    draw(0);
    uint32_t old = buttons();
    for (;;) {
        feed();
        head.loops++;
        delay_us(20000);
        uint32_t b = buttons();
        uint32_t down = b & ~old;
        old = b;
        if (!down) continue;
        if (down & B_POWER) {
            AIRCR = 0x05FA0004; /* back to the vendor firmware */
            for (;;) {}
        }
        head.presses++;
        head.last = down;
        draw(down);
    }
}
