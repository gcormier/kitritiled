/*
 * config.h
 * User-tunable parameters for the kitritiled CW32L010 firmware.
 * Every value can also be overridden from the make command line, e.g.
 *   make CFLAGS_EXTRA="-DPULSE_NS=200 -DF_LSI_HZ=32800"
 */
#ifndef CONFIG_H
#define CONFIG_H

/* ======================== LED pulse ===================================== */

/* GATE high time in nanoseconds. Converted to whole CPU cycles at compile
 * time (rounded to nearest). At F_CPU = 48 MHz one cycle is 20.83 ns and
 * the shortest possible pulse is 2 cycles (41.7 ns), see pulse code in
 * main.c. Default 160 ns -> 8 cycles -> 166.7 ns. */
#ifndef PULSE_NS
#define PULSE_NS            160
#endif

/* Minimum gap between the back-to-back pulses of a config-mode blink, in
 * microseconds. The inductor needs well under 1 us to discharge after a
 * ~160 ns pulse; 10 us is a conservative floor. The busy loop used for the
 * gap only ever runs long, never short. */
#ifndef PULSE_GAP_US
#define PULSE_GAP_US        10
#endif

/* ======================== Clocks ======================================== */

/* HSI divider: SYSCLK = HCLK = 48 MHz / HSI_DIV (RM 4.7.4, 1..16).
 * 1 -> 48 MHz (flash needs 1 wait state, RM 7.4), 2 -> 24 MHz (0 WS).
 * The pulse routine runs from SRAM (0 wait states at any clock, RM 2.3), so
 * its timing is deterministic either way. */
#ifndef HSI_DIV
#define HSI_DIV             1
#endif
#define HSIOSC_HZ           48000000UL
#define F_CPU               (HSIOSC_HZ / HSI_DIV)

/* LSI frequency used to compute LPTIM reload values. The manual specifies
 * 32.8 kHz typ (factory trimmed, +-1 % at 25 C, +-3 % over temperature,
 * datasheet table 7-19). 32768 is used as the nominal value; measure the
 * LSI (e.g. via MCO, or by timing the LED rate) and put the real value
 * here for exact rates. */
#ifndef F_LSI_HZ
#define F_LSI_HZ            32768UL
#endif

/* Optional user LSI trim. If defined, this 10-bit value is written to
 * SYSCTRL_LSI.TRIM instead of the factory calibration word at 0x001007C2.
 * Each step lowers the LSI frequency by about 0.16 % (RM 4.7.5). */
/* #define LSI_TRIM_OVERRIDE  0x1A0 */

/* ======================== Config-mode UX ================================ */

/* Same names and values as the PIC firmware (tritiled_v30). */
#ifndef N_CYCLES
#define N_CYCLES            3       /* blink-out cycles before leaving config */
#endif
#ifndef N_PULSES
#define N_PULSES            15      /* LED pulses per blink                  */
#endif
#ifndef DEFAULT_LEVEL_IDX
#define DEFAULT_LEVEL_IDX   0       /* 0 = dimmest                           */
#endif

#define PREVIEW_TIMEOUT_MS  4000u   /* PIC: WDTPS 0b01100 (4 s)   */
#define DEBOUNCE_MS         64u     /* PIC: WDTPS 0b00110 (64 ms) */
#define BLINK_GAP_MS        512u    /* PIC: WDTPS 0b01001 (512 ms)*/

#endif /* CONFIG_H */
