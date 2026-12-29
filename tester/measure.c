/* Resistor search and measurement on the three test sockets.
 *
 * Every socket has three pins: the ADC pin (straight to the part), one behind
 * 680 ohm and one behind 470 kohm. Unused pins are analog inputs. */
#include "hw.h"

#define R_LOW 680.0f
#define R_HIGH 470000.0f
#define SW_LOW 25.0f  /* output switches to ground and to plus, measured 2026-12-29 */
#define SW_HIGH 44.0f

struct pin { uint32_t port, n; };
enum { DIRECT, LOW, HIGH }; /* the way to the socket */
static const struct pin PIN[3][3] = {
    {{GPIOA, 3}, {GPIOA, 7}, {GPIOB, 0}},
    {{GPIOA, 4}, {GPIOB, 1}, {GPIOB, 2}},
    {{GPIOA, 5}, {GPIOB, 10}, {GPIOB, 11}},
};

struct result result;

static void mode(const struct pin *p, uint32_t m) {
    volatile uint32_t *cr = &CRL(p->port) + (p->n >> 3);
    uint32_t sh = (p->n & 7) * 4;
    *cr = (*cr & ~(15u << sh)) | m << sh;
}

static void release(int s) { for (int w = 0; w < 3; w++) mode(&PIN[s][w], 0); }

static void release_all(void) { for (int s = 0; s < 3; s++) release(s); }

static void drive(int s, int way, int level) {
    const struct pin *p = &PIN[s][way];
    BSRR(p->port) = level ? 1u << p->n : 1u << (p->n + 16);
    mode(p, 1); /* push-pull, the speed setting of the vendor firmware */
}

static uint32_t adc_once(int s) {
    uint32_t t = CYCCNT;
    ADC_CHS = 1u << (3 + s);
    ADC_STA = 1;
    ADC_CR = 1u << 8;
    while (!(ADC_STA & 1))
        if (CYCCNT - t > 1000 * MHZ) { result.error = E_ADC; return 0; }
    return ADC_DR(3 + s) & 0xFFF;
}

static float adc(int s, int samples) {
    uint32_t sum = 0;
    for (int i = 0; i < 4; i++) adc_once(s); /* let the sampling capacitor settle */
    for (int i = 0; i < samples; i++) sum += adc_once(s);
    feed();
    return (float)sum / samples;
}

static int discharge(void) {
    release_all();
    for (int s = 0; s < 3; s++) { drive(s, LOW, 0); drive(s, HIGH, 0); }
    for (int i = 0; i < 1000; i++) {
        int left = 0;
        delay_us(5000);
        for (int s = 0; s < 3; s++) {
            mode(&PIN[s][DIRECT], 0);
            delay_us(20);
            float v = adc(s, 4);
            if (result.error) break;
            if (v > 4) left = 1;
            if (v < 800) drive(s, DIRECT, 0); /* below 1 V: straight to ground */
        }
        if (result.error || !left) break;
        if (i == 999) result.error = E_CHARGED;
    }
    release_all();
    return !result.error;
}

/* Three states of a pair, voltages in v:
 *   0, 1  "hi" straight to plus, "lo" through "way" to ground
 *   2, 3  "hi" through "way" to plus, "lo" straight to ground
 *   4     both to plus, no current: the supply as this input sees it. The ADC shows
 *         about 4084 there, not 4095, and it cuts off the lowest codes, so only
 *         differences from the supply are used for the result.
 * Returns 0 if the voltages drift (a capacitor). */
static int divider(int hi, int lo, int way, float v[5]) {
    int steady = 1;
    for (int state = 0; state < 3; state++) {
        release_all();
        drive(hi, state ? way : DIRECT, 1);
        drive(lo, state ? DIRECT : way, state == 2);
        delay_us(5000);
        float early_h = adc(hi, 16), early_l = adc(lo, 16);
        delay_us(15000);
        float h = adc(hi, 128), l = adc(lo, 128);
        float dh = h - early_h, dl = l - early_l;
        if (dh > 6 || dh < -6 || dl > 6 || dl < -6) steady = 0;
        v[state * 2] = h;
        if (state < 2) v[state * 2 + 1] = l;
    }
    release_all();
    return steady;
}

/* Resistance for one direction, 0 if there is none. */
static float one_way(int hi, int lo, float v[5], uint16_t *high) {
    *high = 0;
    if (!divider(hi, lo, LOW, v)) return 0;
    float drop = v[4] - v[2];
    if (drop > 100) {
        float sw = SW_HIGH;
        if (v[1] > 500) /* enough current to measure the switch itself */
            sw = (R_LOW + SW_LOW) * (v[4] - v[0]) / v[1];
        return (v[2] - v[3]) / drop * (R_LOW + sw);
    }
    *high = 1;
    if (!divider(hi, lo, HIGH, v)) return 0;
    drop = v[4] - v[2];
    if (drop < 60) return 0; /* above about 30 Mohm */
    return (v[2] - v[3]) / drop * R_HIGH;
}

void measure(void) {
    static const uint8_t PAIR[3][2] = {{0, 1}, {0, 2}, {1, 2}};
    result.error = 0;
    result.count = 0;
    ADC_CR = 0;
    ADC_CFG = 0x1C35; /* as the vendor firmware: 12 bits, longest sampling */
    if (discharge())
        for (int i = 0; i < 3 && !result.error; i++) {
            int a = PAIR[i][0], b = PAIR[i][1];
            uint16_t h1, h2;
            float f = one_way(a, b, result.raw[i][0], &h1);
            float r = one_way(b, a, result.raw[i][1], &h2);
            float d = f > r ? f - r : r - f;
            if (f < 0 && f > -1) f = 0.001f; /* a short piece of wire */
            if (r < 0 && r > -1) r = 0.001f;
            if (f <= 0 || r <= 0 || d > 1 + (f + r) * 0.02f) continue; /* 4 % apart */
            struct resistor *q = &result.r[result.count++];
            q->a = a; q->b = b; q->high = h1 | h2;
            q->fwd = f; q->rev = r; q->ohm = (f + r) / 2;
        }
    release_all();
}

/* the compiler calls these even without a C library */
void *memset(void *d, int c, uint32_t n) {
    for (volatile uint8_t *p = d; n--;) *p++ = c;
    return d;
}

void *memcpy(void *d, const void *s, uint32_t n) {
    const uint8_t *q = s;
    for (volatile uint8_t *p = d; n--;) *p++ = *q++;
    return d;
}
