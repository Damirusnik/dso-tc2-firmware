/* Registers of the MM32F103RET6 used here, and small helpers shared by the files. */
#pragma once
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define GPIOA 0x48000000u
#define GPIOB 0x48000400u
#define GPIOC 0x48000800u
#define CRL(p) REG((p) + 0x00) /* CRH follows at + 4 */
#define IDR(p) REG((p) + 0x08)
#define BSRR(p) REG((p) + 0x10)
#define SPI3_TX REG(0x40003C00)
#define SPI3_STAT REG(0x40003C08) /* bit 0: all sent, bit 2: TX full */
#define IWDG_KR REG(0x40003000)
#define ADC_CFG REG(0x40012404)
#define ADC_CR REG(0x40012408)  /* bit 8: start; mode 0: one conversion */
#define ADC_CHS REG(0x4001240C) /* channel mask */
#define ADC_STA REG(0x40012414) /* bit 0: done, cleared by writing 1 */
#define ADC_DR(ch) REG(0x40012418 + 4 * (ch))
#define CYCCNT REG(0xE0001004)
#define AIRCR REG(0xE000ED0C)
#define MHZ 96u

static inline void feed(void) { IWDG_KR = 0xAAAA; }

static inline void delay_us(uint32_t us) {
    uint32_t t = CYCCNT;
    while (CYCCNT - t < us * MHZ) {}
}

/* measure.c */
enum { OK_ = 0, E_ADC = 1, E_CHARGED = 2 };
struct resistor {
    uint8_t a, b;   /* sockets 0..2 */
    uint16_t high;  /* 1: measured through 470 kohm */
    float ohm, fwd, rev;
};
struct result {
    uint32_t error, count;
    struct resistor r[3];
    float raw[3][2][5]; /* pair, direction, voltages of divider() */
};
extern struct result result;
void measure(void);
