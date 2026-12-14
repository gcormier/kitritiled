/*
 * board.h
 * Pin map of the kitritiled CW32L010F8U6 (QFN-20) board.
 *
 *   pin  1  PB07/NRST  reset (kept as NRST, SYSCTRL_CR2.RSTIO = 0)
 *   pin  2  PA00       BUTTON to GND, internal pull-up, falling edge
 *   pin  7  PA02       GATE of AO3400A (1M pull-down on the gate)
 *   pin 14  PA07       SWDIO (kept as SWD, SYSCTRL_CR2.SWDIO = 0)
 *   pin 15  PA08       SWCLK
 *   all other GPIOs (PA01, PA03-PA06, PB00-PB06): analog mode
 *
 * Pin numbers from the CW32L010 datasheet, table 5-2.
 */
#ifndef BOARD_H
#define BOARD_H

#include "cw32l010_regs.h"

#define GATE_PIN            2u                 /* PA02 */
#define GATE_MASK           (1u << GATE_PIN)
#define BUTTON_PIN          0u                 /* PA00 */
#define BUTTON_MASK         (1u << BUTTON_PIN)

#define SWD_MASK_A          ((1u << 7) | (1u << 8))          /* PA07, PA08 */
/* GPIOA pins that are not used at all (PA01, PA03..PA06) */
#define UNUSED_MASK_A       ((1u << 1) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6))
/* GPIOB: PB00..PB06 exist and are unused; PB07 is NRST */
#define UNUSED_MASK_B       0x7Fu

/*
 * Force GATE low and make it a push-pull output. Safe to call at any time,
 * including from the very first instructions of Reset_Handler (it touches
 * no RAM variables). At reset PA02 is an analog, high-impedance pin
 * (RM 8.3.7) and the 1M pull-down holds the MOSFET off; this makes the low
 * level actively driven.
 *
 * Order matters: ODR bit cleared first (ODR is undefined after reset,
 * RM 8.6.13), then direction = output, then the pin is switched from analog
 * to digital, so it can never come up driving high.
 */
static inline void gate_force_low(void)
{
    SYSCTRL_AHBEN = CW_KEY_5A5A | (SYSCTRL_AHBEN & 0xFFFFu) | SYSCTRL_AHBEN_GPIOA;
    GPIOA_BRR = GATE_MASK;
    GPIOA_OPENDRAIN &= ~GATE_MASK;      /* push-pull */
    GPIOA_DIR &= ~GATE_MASK;            /* output    */
    GPIOA_ANALOG &= ~GATE_MASK;         /* digital   */
    GPIOA_BRR = GATE_MASK;
}

#endif /* BOARD_H */
