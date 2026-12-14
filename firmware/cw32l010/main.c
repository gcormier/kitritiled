/*
 * main.c
 * kitritiled firmware for CW32L010F8U6: replaces the PIC12LF1571 + 74LVC1G123
 * pair of the tritiled v3.0 "selectable runtime" design.
 *
 * Behaviour is a port of tritiled_v30_selectable_runtime.c (Ted Yapo, MIT):
 *   - power-on reset: config mode (preview, button advances the level,
 *     blink out the level number N_CYCLES times, save to flash)
 *   - any other reset: load the level from flash, go to run mode
 *   - run mode: one LED pulse per LPTIM period, DeepSleep in between
 *
 * Power strategy (RM = CW32L010 Reference Manual Rev 1.0):
 *   - SYSCLK = HSI = HSIOSC/HSI_DIV (48 MHz by default). In DeepSleep the
 *     HSIOSC is switched off automatically and LSI keeps running (RM 3.3,
 *     Table 3-1). With SYSCTRL_CR2.WAKEUPCLK = 0 (reset value) the core
 *     wakes up on the same clock source it went to sleep on (RM 4.3.2,
 *     datasheet 7.3.6: wake-up 5.5 us typ, SYSCLK source retained), so no
 *     clock re-configuration is needed per pulse.
 *   - LPTIM clocked from LSI (ICLKSRC = 11, RM 12.7.1), continuous mode,
 *     auto-reload match interrupt (IRQ19) wakes the core from DeepSleep
 *     (RM 3.3.2 Table 3-3: LPTIM can wake from DeepSleep).
 *   - The LPTIM ISR and the pulse code run from SRAM (.ramfunc), which has
 *     zero wait states at any clock (RM 2.3), so the GATE high time is an
 *     exact number of CPU cycles.
 *   - Run mode uses SLEEPONEXIT (RM 3.3.1 Table 3-2): after the ISR returns
 *     the core drops straight back into DeepSleep without ever running
 *     thread-mode code again.
 *   - IWDT is never started (it only runs after IWDT_KR = 0xCCCC, RM 15).
 */
#include <stdint.h>
#include <stdbool.h>
#include "cw32l010_regs.h"
#include "board.h"
#include "config.h"

/* ======================================================================
 * Derived constants
 * ==================================================================== */

#define STATIC_ASSERT(c, m) _Static_assert(c, m)

STATIC_ASSERT(HSI_DIV >= 1 && HSI_DIV <= 16, "HSI_DIV must be 1..16");

/*
 * Pulse width.
 * The pulse is "str BSRR ; N x nop ; str BRR" executed from SRAM with
 * interrupts masked. On the Cortex-M0+ a STR takes 2 cycles and a NOP 1
 * cycle with zero-wait-state memory, so the two GPIO writes land exactly
 * (N + 2) HCLK cycles apart:
 *     t_high = (PULSE_NOPS + 2) / F_CPU
 * Resolution is one HCLK cycle: 20.83 ns at 48 MHz (41.67 ns at 24 MHz).
 * Minimum pulse is 2 cycles (41.7 ns at 48 MHz).
 * Default PULSE_NS = 160 at 48 MHz -> 8 cycles -> 166.7 ns.
 * (Any fixed latency of the GPIO block itself applies equally to both
 * edges, so it does not change the width; pad rise/fall times do.)
 */
#define PULSE_CYCLES  ((uint32_t)(((uint64_t)PULSE_NS * (F_CPU / 1000UL) + 500000UL) / 1000000UL))
STATIC_ASSERT(PULSE_CYCLES >= 2, "PULSE_NS too short: minimum is 2 CPU cycles");
STATIC_ASSERT(PULSE_CYCLES <= 200, "PULSE_NS unreasonably long (inductor current!)");
#define PULSE_NOPS    (PULSE_CYCLES - 2)

/* Gap between pulses of a blink, in CPU cycles (lower bound). */
#define PULSE_GAP_CYCLES ((uint32_t)((F_CPU / 1000UL) * PULSE_GAP_US / 1000UL))

/* LSI ticks from milliseconds, rounded. */
#define MS_TO_TICKS(ms)  ((uint32_t)((F_LSI_HZ * (uint32_t)(ms) + 500UL) / 1000UL))

/*
 * Level table. The PIC ran its PWM from the 31 kHz LFINTOSC, period P
 * counts, so rate = 31000 / P Hz:
 *
 *   level  PIC P   rate (Hz)   LPTIM ticks @32768   actual rate
 *     1     732     42.35          774                42.34
 *     2     553     56.06          585                56.01
 *     3     392     79.08          414                79.15
 *     4     248    125.0           262               125.07
 *     5     118    262.7           125               262.14
 *     6      86    360.5            91               360.09
 *     7      67    462.7            71               461.52
 *     8      55    563.6            58               564.97
 *     9      47    659.6            50               655.36
 *    10      41    756.1            43               762.05
 *
 * ticks = round(F_LSI * P / 31000) = round(F_LSI / rate). The LPTIM in
 * continuous mode counts 0..ARR, i.e. ARR + 1 ticks per period
 * (RM 12.3.4), so ARR = ticks - 1 is programmed in lptim_start().
 */
#define PIC_FOSC 31000UL
#define LVL_TICKS(p) ((uint16_t)((F_LSI_HZ * (p) + PIC_FOSC / 2) / PIC_FOSC))
#define N_LEVELS 10u

static const uint16_t level_ticks[N_LEVELS] = {
    LVL_TICKS(732), LVL_TICKS(553), LVL_TICKS(392), LVL_TICKS(248),
    LVL_TICKS(118), LVL_TICKS(86),  LVL_TICKS(67),  LVL_TICKS(55),
    LVL_TICKS(47),  LVL_TICKS(41),
};

STATIC_ASSERT(DEFAULT_LEVEL_IDX < N_LEVELS, "DEFAULT_LEVEL_IDX out of range");

/* ======================================================================
 * State shared with interrupt handlers
 * ==================================================================== */
static volatile uint32_t g_elapsed;   /* LSI ticks since last wait start */
static volatile uint32_t g_period;    /* current LPTIM period in ticks   */
static volatile uint8_t  g_pulsing;   /* 1: fire a GATE pulse per period */
static volatile uint8_t  g_button;    /* 1: falling edge seen on BUTTON  */

/* ======================================================================
 * GATE pulse (runs from SRAM)
 * ==================================================================== */

/*
 * The core of the pulse. Must be inlined into SRAM-resident code only.
 * Everything between the two stores is in one asm block so the compiler
 * cannot insert anything; interrupts are masked around it so the GATE can
 * never be left high by a preempting handler.
 */
__attribute__((always_inline))
static inline void gate_pulse_core(void)
{
    uint32_t primask = cpu_get_primask();
    cpu_irq_disable();
    __asm volatile (
        "str  %[m], [%[g], %[bsrr]]  \n\t"   /* GATE high (BSRR set bit)  */
        ".rept %c[n]                 \n\t"
        "nop                         \n\t"
        ".endr                       \n\t"
        "str  %[m], [%[g], %[brr]]   \n\t"   /* GATE low  (BRR)           */
        :
        : [g] "l" (GPIOA_BASE),
          [m] "l" (GATE_MASK),
          [bsrr] "I" (GPIO_BSRR_OFS),
          [brr] "I" (GPIO_BRR_OFS),
          [n] "i" (PULSE_NOPS)
        : "memory");
    cpu_set_primask(primask);
}

/* Callable single pulse for code running from flash (config-mode blinks).
 * long_call: SRAM is out of BL range from flash. */
__attribute__((section(".ramfunc"), noinline, long_call))
void gate_pulse(void);

__attribute__((section(".ramfunc"), noinline, long_call))
void gate_pulse(void)
{
    gate_pulse_core();
}

/*
 * LPTIM auto-reload match: one period elapsed. Lives in SRAM so that, after
 * the DeepSleep wake-up, the path to the GATE pulse has no flash wait
 * states. In run mode this is the only code that executes.
 */
__attribute__((section(".ramfunc")))
void LPTIM_IRQHandler(void)
{
    /* Clear ARRM (R1W0: write 0 to the bit to clear, 1 elsewhere). */
    LPTIM_ICR = LPTIM_ICR_ALL_BITS & ~LPTIM_IT_ARRM;
    if (g_pulsing)
        gate_pulse_core();
    g_elapsed += g_period;
    /* Read back so the flag clear has completed before exception return. */
    (void)LPTIM_ISR;
}

/* ======================================================================
 * Button (PA00) interrupt
 * ==================================================================== */
void GPIOA_IRQHandler(void)
{
    GPIOA_ICR = 0x1FFu & ~BUTTON_MASK;   /* R1W0: clear PA00 flag */
    g_button = 1;
}

/* Any fault: GATE low, then reset (see Default_Handler in startup.c). */
void Default_Handler(void);
void HardFault_Handler(void)
{
    GPIOA_BRR = GATE_MASK;
    Default_Handler();
}

/* ======================================================================
 * Helpers
 * ==================================================================== */

/* Busy-wait for at least `cycles` CPU cycles (3 cycles per iteration at
 * zero wait states; slower from flash with wait states). */
static void delay_cycles_min(uint32_t cycles)
{
    uint32_t n = cycles / 3u + 1u;
    __asm volatile (
        "1: subs %0, %0, #1 \n\t"
        "   bne  1b         \n\t"
        : "+l" (n) :: "cc");
}

static inline void nvic_enable(uint32_t irq)    { NVIC_ISER = 1u << irq; }
static inline void nvic_disable(uint32_t irq)   { NVIC_ICER = 1u << irq; cpu_dsb(); cpu_isb(); }
static inline void nvic_clear_pending(uint32_t irq) { NVIC_ICPR = 1u << irq; }

/* ======================================================================
 * Clocks (RM 4.5.2 "HSI clock switching between different frequencies",
 * RM 4.5.5 / 4.3.6 for LSI start-up)
 * ==================================================================== */
static void clocks_init(void)
{
    /* FLASH configuration clock is needed to write FLASH_CR2 (RM 7.4). */
    SYSCTRL_AHBEN = CW_KEY_5A5A | (SYSCTRL_AHBEN & 0xFFFFu) | SYSCTRL_AHBEN_FLASH;

    /* RM 4.5.2 step 1: wait states for the higher of old/new frequency. */
    const uint32_t wait = (F_CPU > 24000000UL) ? FLASH_CR2_WAIT_1 : FLASH_CR2_WAIT_0;
    FLASH_CR2 = CW_KEY_5A5A | wait;

    /* RM 4.5.2 steps 2-3: change only DIV, keep TRIM. HSIOSC is already
     * running and trimmed (we are executing from it), so TRIM is not
     * touched: RM 4.3.4 forbids changing HSIOSC parameters while it runs.
     * DIV encoding (RM 4.7.4): 0000 = /16, otherwise /DIV. */
    const uint32_t div_code = (HSI_DIV == 16) ? 0u : (uint32_t)HSI_DIV;
    uint32_t hsi = SYSCTRL_HSI & 0x7FFFu;          /* drop RO STABLE bit */
    hsi = (hsi & ~SYSCTRL_HSI_DIV_MASK) | (div_code << SYSCTRL_HSI_DIV_POS);
    SYSCTRL_HSI = hsi;
    /* RM 4.5.2 step 4: WAIT already correct for the new frequency. */

    /* LSI: set TRIM and WAITCYCLE before enabling (RM 4.3.6, 4.5.5 step 1).
     * Factory 32.8 kHz trim word at 0x001007C2 (RM 4.4.2, 4.7.5). */
#ifdef LSI_TRIM_OVERRIDE
    uint32_t trim = (uint32_t)(LSI_TRIM_OVERRIDE) & SYSCTRL_LSI_TRIM_MASK;
    const bool trim_ok = true;
#else
    const uint16_t cal = *(volatile const uint16_t *)CAL_LSI_ADDR;
    uint32_t trim = cal & SYSCTRL_LSI_TRIM_MASK;
    const bool trim_ok = (cal != 0xFFFFu) && (cal != 0x0000u);
#endif
    uint32_t lsi = SYSCTRL_LSI & 0x0FFFu;          /* drop RO/RFU bits */
    lsi &= ~SYSCTRL_LSI_WAITCYCLE_MASK;            /* 00: 6 cycles */
    if (trim_ok)
        lsi = (lsi & ~SYSCTRL_LSI_TRIM_MASK) | trim;
    SYSCTRL_LSI = lsi;

    SYSCTRL_CR1 = CW_KEY_5A5A | (SYSCTRL_CR1 & 0xFFFFu) | SYSCTRL_CR1_LSIEN;
    while (!(SYSCTRL_LSI & SYSCTRL_LSI_STABLE))
        ;   /* <= 50 us (datasheet table 7-19) */

    /* SYSCTRL_CR2 left at reset value: WAKEUPCLK = 0 (keep HSI source on
     * wake-up), SWDIO = 0 (PA07/PA08 stay SWD), RSTIO = 0 (PB07 = NRST). */
}

/* ======================================================================
 * GPIO: everything unused to analog (lowest leakage, RM 8.3.4; datasheet
 * section 7.3, "I/O static current consumption", recommends analog mode).
 * ==================================================================== */
static void gpio_init(void)
{
    SYSCTRL_AHBEN = CW_KEY_5A5A | (SYSCTRL_AHBEN & 0xFFFFu)
                  | SYSCTRL_AHBEN_GPIOA | SYSCTRL_AHBEN_GPIOB;

    gate_force_low();

    /* PA00 (button) is analog until config mode needs it. PA07/PA08 are
     * left alone: the SWD function owns them (SYSCTRL_CR2.SWDIO = 0). */
    GPIOA_FALLIE &= ~(UNUSED_MASK_A | BUTTON_MASK);
    GPIOA_RISEIE &= ~(UNUSED_MASK_A | BUTTON_MASK);
    GPIOA_PUR    &= ~(UNUSED_MASK_A | BUTTON_MASK);
    GPIOA_ANALOG |=  (UNUSED_MASK_A | BUTTON_MASK);

    GPIOB_FALLIE &= ~UNUSED_MASK_B;
    GPIOB_RISEIE &= ~UNUSED_MASK_B;
    GPIOB_PUR    &= ~UNUSED_MASK_B;      /* PB07 (NRST) pull-up untouched */
    GPIOB_ANALOG |=  UNUSED_MASK_B;
}

static void button_init(void)
{
    nvic_disable(IRQn_GPIOA);
    GPIOA_FILTER &= ~BUTTON_MASK;        /* no hardware filter */
    GPIOA_PUR    |=  BUTTON_MASK;        /* pull-up            */
    GPIOA_DIR    |=  BUTTON_MASK;        /* input              */
    GPIOA_ANALOG &= ~BUTTON_MASK;        /* digital            */
    delay_cycles_min(F_CPU / 10000UL);   /* ~100 us for pull-up to settle */
    GPIOA_ICR = 0x1FFu & ~BUTTON_MASK;
    GPIOA_FALLIE |= BUTTON_MASK;         /* falling edge = press */
    nvic_clear_pending(IRQn_GPIOA);
    g_button = 0;
}

static void button_deinit(void)
{
    nvic_disable(IRQn_GPIOA);
    GPIOA_FALLIE &= ~BUTTON_MASK;
    GPIOA_ICR = 0x1FFu & ~BUTTON_MASK;
    nvic_clear_pending(IRQn_GPIOA);
    GPIOA_PUR    &= ~BUTTON_MASK;
    GPIOA_ANALOG |=  BUTTON_MASK;        /* back to analog: no pull-up current */
    g_button = 0;
}

static inline bool button_is_down(void)
{
    return (GPIOA_IDR & BUTTON_MASK) == 0;
}

/* ======================================================================
 * LPTIM (RM 12)
 * ==================================================================== */
static void lptim_init(void)
{
    SYSCTRL_APBEN2 = CW_KEY_5A5A | (SYSCTRL_APBEN2 & 0xFFFFu) | SYSCTRL_APBEN2_LPTIM;
    LPTIM_CR = LPTIM_CR_IDLE;
    nvic_clear_pending(IRQn_LPTIM);
    nvic_enable(IRQn_LPTIM);
}

/*
 * (Re)start the LPTIM in continuous mode with a period of `ticks` LSI
 * clocks and an interrupt on every auto-reload match.
 * RM 12.3.2: CFGR and IER may only be written while EN = 0, CNTSTART only
 * while EN = 1. RM 12.3.7: wait for ARROK after writing ARR.
 */
static void lptim_start(uint32_t ticks)
{
    if (ticks < 2u)
        ticks = 2u;
    if (ticks > 65536u)
        ticks = 65536u;

    LPTIM_CR   = LPTIM_CR_IDLE;                      /* EN = 0             */
    LPTIM_CFGR = LPTIM_CFGR_ICLKSRC_LSI;             /* LSI, /1, timing, SW start */
    LPTIM_IER  = LPTIM_IT_ARRM;
    LPTIM_CR   = LPTIM_CR_IDLE | LPTIM_CR_EN;
    LPTIM_ARR  = ticks - 1u;
    for (uint32_t guard = 0; guard < 200000u; guard++) {
        if (LPTIM_ISR & LPTIM_IT_ARROK)
            break;
    }
    LPTIM_ICR = 0u;                                  /* clear all flags    */
    nvic_clear_pending(IRQn_LPTIM);
    g_period = ticks;
    LPTIM_CR = LPTIM_CR_IDLE | LPTIM_CR_EN | LPTIM_CR_CNTSTART;
}

/*
 * DeepSleep until `ticks` LSI ticks have elapsed (counted in whole LPTIM
 * periods, so the wait can run up to one period long) or, if
 * wake_on_button, until a button edge has been latched. Returns true if
 * the button ended the wait. Race-free: the condition is checked with
 * PRIMASK set; WFI still wakes on a pending enabled interrupt, which is
 * then serviced when PRIMASK is cleared.
 * SCB_SCR.SLEEPDEEP is set once in main() (RM 3.3.1, 3.5).
 */
static bool wait_ticks(uint32_t ticks, bool wake_on_button)
{
    bool pressed;
    cpu_irq_disable();
    g_elapsed = 0;
    for (;;) {
        pressed = wake_on_button && g_button;
        if (pressed || g_elapsed >= ticks)
            break;
        cpu_dsb();
        cpu_wfi();
        cpu_irq_enable();
        cpu_isb();
        cpu_irq_disable();
    }
    cpu_irq_enable();
    return pressed;
}

/* ======================================================================
 * Level storage in the last flash page (RM 7.5.1 page erase, 7.5.2 write)
 * ==================================================================== */
#define LEVEL_ADDR      0x0000FE00u          /* page 127, see cw32l010.ld   */
#define LEVEL_LOCK_BIT  (1u << 15)           /* LOCK15: pages 120-127, RM 7.6.1 */
#define LEVEL_MAGIC     0x4C560000u          /* "LV" */

STATIC_ASSERT(LEVEL_ADDR == FLASH_MEM_SIZE - FLASH_PAGE_SIZE, "level page must be the last page");

static uint32_t level_record(uint8_t lvl)
{
    return LEVEL_MAGIC | ((uint32_t)(uint8_t)~lvl << 8) | lvl;
}

static uint8_t level_load(void)
{
    const uint32_t rec = *(volatile const uint32_t *)LEVEL_ADDR;
    const uint8_t lvl = (uint8_t)rec;
    if (lvl < N_LEVELS && rec == level_record(lvl))
        return lvl;
    return DEFAULT_LEVEL_IDX;            /* blank (0xFFFFFFFF) or corrupt */
}

static void flash_wait_idle(void)
{
    while (FLASH_ISR & FLASH_ISR_BUSY)
        ;
}

static void level_save(uint8_t lvl)
{
    const uint32_t rec = level_record(lvl);
    volatile uint32_t *const p = (volatile uint32_t *)LEVEL_ADDR;

    if (*p == rec)
        return;                          /* already stored, spare the flash */

    const uint32_t primask = cpu_get_primask();
    cpu_irq_disable();

    flash_wait_idle();
    FLASH_ICR = 0x0Cu;                   /* clear PROG/PAGELOCK/PC (R1W0), RFU bits 3:2 kept 1 */

    /* Page erase: RM 7.5.1 steps 1-4 */
    FLASH_CR1 = CW_KEY_5A5A | FLASH_CR1_MODE_PAGEERASE;
    FLASH_PAGELOCK = CW_KEY_5A5A | LEVEL_LOCK_BIT;
    *p = 0xFFFFFFFFu;                    /* any write in the page triggers erase */
    flash_wait_idle();

    /* Program: RM 7.5.2 steps 1-4 (page still unlocked) */
    FLASH_CR1 = CW_KEY_5A5A | FLASH_CR1_MODE_PROGRAM;
    *p = rec;
    flash_wait_idle();

    /* Re-lock and back to read mode: RM 7.5.2 steps 6-7. MODE must be 0
     * before DeepSleep (RM 3.3.1 caution). */
    FLASH_PAGELOCK = CW_KEY_5A5A;
    FLASH_CR1 = CW_KEY_5A5A | FLASH_CR1_MODE_READ;

    cpu_set_primask(primask);
}

/* ======================================================================
 * Config mode: port of the PIC main() POR branch
 * ==================================================================== */

/* N_PULSES pulses back to back: one bright "blink". */
static void blink(void)
{
    for (uint32_t i = 0; i < N_PULSES; i++) {
        gate_pulse();
        delay_cycles_min(PULSE_GAP_CYCLES);
    }
}

static uint8_t config_mode(void)
{
    uint8_t level = DEFAULT_LEVEL_IDX;
    uint8_t cycle = N_CYCLES;

    button_init();

    do {
        /* PIC: IOCIE = 1; start_pwm(mode_idx); WDT 4 s; SLEEP() */
        nvic_enable(IRQn_GPIOA);
        g_pulsing = 1;
        lptim_start(level_ticks[level]);         /* preview brightness */

        if (wait_ticks(MS_TO_TICKS(PREVIEW_TIMEOUT_MS), true)) {
            /* PIC: IOCIE = 0; WDT 64 ms; SLEEP() (PWM keeps running) */
            nvic_disable(IRQn_GPIOA);
            wait_ticks(MS_TO_TICKS(DEBOUNCE_MS), false);
            /* PIC: IOCAF3 = 0 (discard bounce); IOCIE = 1 */
            GPIOA_ICR = 0x1FFu & ~BUTTON_MASK;
            nvic_clear_pending(IRQn_GPIOA);
            g_button = 0;
            nvic_enable(IRQn_GPIOA);
            /* PIC: if (!RA3) -> still pressed after debounce */
            if (button_is_down()) {
                level++;
                if (level == N_LEVELS)
                    level = 0;
                cycle = N_CYCLES;
            }
        } else {
            /* blink out the level number */
            cycle--;
            nvic_disable(IRQn_GPIOA);            /* PIC: IOCIE = 0 */
            g_pulsing = 0;                       /* PIC: stop_pwm() */
            lptim_start(MS_TO_TICKS(BLINK_GAP_MS));
            wait_ticks(MS_TO_TICKS(BLINK_GAP_MS), false);
            for (uint8_t b = 0; b < level + 1u; b++) {
                blink();
                wait_ticks(MS_TO_TICKS(BLINK_GAP_MS), false);
            }
        }
    } while (cycle > 0);

    button_deinit();                             /* PIC: IOCIE = 0; IOCAN = 0 */
    g_pulsing = 0;
    level_save(level);
    return level;
}

/* ======================================================================
 * Run mode
 * ==================================================================== */
__attribute__((noreturn))
static void run_mode(uint8_t level)
{
    g_pulsing = 1;
    lptim_start(level_ticks[level]);

    /* From here on only LPTIM_IRQHandler (in SRAM) runs: SLEEPONEXIT puts
     * the core back into DeepSleep on every exception return. */
    SCB_SCR = SCB_SCR_SLEEPDEEP | SCB_SCR_SLEEPONEXIT;
    cpu_dsb();
    for (;;)
        cpu_wfi();
}

/* ======================================================================
 * main
 * ==================================================================== */
int main(void)
{
    gate_force_low();                    /* already done in Reset_Handler */
    clocks_init();
    gpio_init();

    /* RM 4.7.17: read, then clear (RW0, write 0) so the next reset is
     * classified correctly. */
    const uint32_t rf = SYSCTRL_RESETFLAG;
    SYSCTRL_RESETFLAG = 0u;

    lptim_init();
    SCB_SCR = SCB_SCR_SLEEPDEEP;         /* WFI -> DeepSleep (RM 3.3.1) */

    uint8_t level;
    if (rf & RESETFLAG_POR)
        level = config_mode();
    else
        level = level_load();

    run_mode(level);
}
