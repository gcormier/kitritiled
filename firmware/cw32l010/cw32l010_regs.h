/*
 * cw32l010_regs.h
 * Minimal register definitions for the CW32L010 (Cortex-M0+), only what the
 * kitritiled firmware uses. No vendor SDK.
 *
 * All section/page references are to the "CW32L010 Reference Manual,
 * Rev 1.0" (English edition, 610 pages), abbreviated "RM" below.
 *
 * RM 2.7: apart from FLASH, SRAM, GPIOx_ODR and CRC_DR, peripheral registers
 * only support 32-bit accesses (8/16-bit accesses HardFault), so every
 * register here is a volatile uint32_t.
 *
 * Bit access conventions (RM 1.2):
 *   RW0  : only 0 can be written (write 0 to clear a flag)
 *   R1W0 : write 0 to clear (interrupt-flag clear registers, ICR)
 *   R0W1 : write 1 to act (GPIO BSRR/BRR/TOG)
 *
 * Several SYSCTRL and FLASH registers are KEY protected (RM 4.7, 7.10):
 * the upper 16 bits of the written value must be 0x5A5A or the write is
 * ignored.
 */
#ifndef CW32L010_REGS_H
#define CW32L010_REGS_H

#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))

#define CW_KEY_5A5A   0x5A5A0000u   /* KEY field value, RM 4.7.1 / 7.10.1 */

/* ------------------------------------------------------------------------
 * Memory map, RM 2.2.2 Table 2-1 (p.27), RM 7.3 (p.107)
 * ---------------------------------------------------------------------- */
#define FLASH_MEM_BASE      0x00000000u   /* 64 KB main flash               */
#define FLASH_MEM_SIZE      0x00010000u
#define FLASH_PAGE_SIZE     512u          /* RM 7.3: 128 pages of 512 bytes  */
#define SRAM_BASE           0x20000000u   /* 4 KB SRAM                       */
#define SRAM_SIZE           0x00001000u

/* Factory calibration values, RM 4.4.2 (p.56) and RM 4.7.4 / 4.7.5 */
#define CAL_HSI_48M_ADDR    0x001007C0u   /* 16-bit, SYSCTRL_HSI.TRIM[10:0]  */
#define CAL_LSI_ADDR        0x001007C2u   /* 16-bit, SYSCTRL_LSI.TRIM[9:0]   */

/* ------------------------------------------------------------------------
 * SYSCTRL (RCC), RM 4.6 Table 4-9 (p.66), RM 4.7 (p.67-89)
 * ---------------------------------------------------------------------- */
#define SYSCTRL_BASE        0x40004000u
#define SYSCTRL_CR0         REG32(SYSCTRL_BASE + 0x00u)  /* KEY, RM 4.7.1 */
#define SYSCTRL_CR1         REG32(SYSCTRL_BASE + 0x04u)  /* KEY, RM 4.7.2 */
#define SYSCTRL_CR2         REG32(SYSCTRL_BASE + 0x08u)  /* KEY, RM 4.7.3 */
#define SYSCTRL_HSI         REG32(SYSCTRL_BASE + 0x18u)  /* RM 4.7.4      */
#define SYSCTRL_LSI         REG32(SYSCTRL_BASE + 0x20u)  /* RM 4.7.5      */
#define SYSCTRL_AHBEN       REG32(SYSCTRL_BASE + 0x30u)  /* KEY, RM 4.7.11 */
#define SYSCTRL_APBEN2      REG32(SYSCTRL_BASE + 0x34u)  /* KEY, RM 4.7.13 */
#define SYSCTRL_APBEN1      REG32(SYSCTRL_BASE + 0x38u)  /* KEY, RM 4.7.12 */
#define SYSCTRL_RESETFLAG   REG32(SYSCTRL_BASE + 0x4Cu)  /* RW0, RM 4.7.17 */

/* SYSCTRL_CR1 (RM 4.7.2) */
#define SYSCTRL_CR1_HSIEN           (1u << 0)
#define SYSCTRL_CR1_LSIEN           (1u << 3)

/* SYSCTRL_CR2 (RM 4.7.3) */
#define SYSCTRL_CR2_WAKEUPCLK       (1u << 3)  /* 1: wake on HSI 4 MHz      */
#define SYSCTRL_CR2_SWDIO           (1u << 1)  /* 1: PA07/PA08 become GPIO  */

/* SYSCTRL_HSI (RM 4.7.4) */
#define SYSCTRL_HSI_STABLE          (1u << 15)
#define SYSCTRL_HSI_DIV_POS         11u
#define SYSCTRL_HSI_DIV_MASK        (0xFu << SYSCTRL_HSI_DIV_POS)
#define SYSCTRL_HSI_TRIM_MASK       0x7FFu

/* SYSCTRL_LSI (RM 4.7.5) */
#define SYSCTRL_LSI_STABLE          (1u << 15)
#define SYSCTRL_LSI_WAITCYCLE_POS   10u
#define SYSCTRL_LSI_WAITCYCLE_MASK  (3u << SYSCTRL_LSI_WAITCYCLE_POS)
#define SYSCTRL_LSI_TRIM_MASK       0x3FFu

/* SYSCTRL_AHBEN (RM 4.7.11) */
#define SYSCTRL_AHBEN_FLASH         (1u << 1)
#define SYSCTRL_AHBEN_GPIOA         (1u << 4)
#define SYSCTRL_AHBEN_GPIOB         (1u << 5)

/* SYSCTRL_APBEN2 (RM 4.7.13) */
#define SYSCTRL_APBEN2_LPTIM        (1u << 7)

/* SYSCTRL_RESETFLAG (RM 4.7.17), write 0 to clear */
#define RESETFLAG_POR               (1u << 0)  /* POR / BOR                 */
#define RESETFLAG_LVD               (1u << 3)
#define RESETFLAG_IWDT              (1u << 4)
#define RESETFLAG_RSTB              (1u << 6)  /* NRST pin                  */
#define RESETFLAG_LOCKUP            (1u << 8)
#define RESETFLAG_SYSRESETREQ       (1u << 9)

/* ------------------------------------------------------------------------
 * FLASH controller, RM 7.9 Table 7-5 (p.119), RM 7.10 (p.120-124)
 * ---------------------------------------------------------------------- */
#define FLASHCTRL_BASE      0x40022000u
#define FLASH_CR1           REG32(FLASHCTRL_BASE + 0x00u)  /* KEY, RM 7.10.1 */
#define FLASH_CR2           REG32(FLASHCTRL_BASE + 0x04u)  /* KEY, RM 7.10.2 */
#define FLASH_PAGELOCK      REG32(FLASHCTRL_BASE + 0x08u)  /* KEY, RM 7.10.3 */
#define FLASH_ISR           REG32(FLASHCTRL_BASE + 0x24u)  /* RM 7.10.5      */
#define FLASH_ICR           REG32(FLASHCTRL_BASE + 0x28u)  /* R1W0, 7.10.6   */

/* FLASH_CR1.MODE[1:0] (RM 7.10.1) */
#define FLASH_CR1_MODE_READ         0u
#define FLASH_CR1_MODE_PROGRAM      1u
#define FLASH_CR1_MODE_PAGEERASE    2u
/* FLASH_CR2.WAIT[2:0] (RM 7.4 Table 7-1, RM 7.10.2) */
#define FLASH_CR2_WAIT_0            0u     /* HCLK <= 24 MHz */
#define FLASH_CR2_WAIT_1            1u     /* HCLK <= 48 MHz */
/* FLASH_ISR (RM 7.10.5) */
#define FLASH_ISR_PC                (1u << 0)
#define FLASH_ISR_PAGELOCK          (1u << 1)
#define FLASH_ISR_PROG              (1u << 4)
#define FLASH_ISR_BUSY              (1u << 5)
#define FLASH_ICR_ALL               0x13u  /* PROG | PAGELOCK | PC */

/* ------------------------------------------------------------------------
 * GPIO, RM 8.5 Table 8-4 (p.135), RM 8.6 (p.136-141)
 * GPIO sits on AHB (RM 8.2).
 * ---------------------------------------------------------------------- */
#define GPIOA_BASE          0x48000000u
#define GPIOB_BASE          0x48000100u

#define GPIO_DIR_OFS        0x00u   /* 1 = input, 0 = output    RM 8.6.1  */
#define GPIO_OPENDRAIN_OFS  0x04u   /* 0 = push-pull            RM 8.6.2  */
#define GPIO_PUR_OFS        0x10u   /* 1 = pull-up on           RM 8.6.3  */
#define GPIO_AFRL_OFS       0x18u   /*                          RM 8.6.5  */
#define GPIO_ANALOG_OFS     0x1Cu   /* 1 = analog               RM 8.6.6  */
#define GPIO_RISEIE_OFS     0x24u   /*                          RM 8.6.7  */
#define GPIO_FALLIE_OFS     0x28u   /*                          RM 8.6.8  */
#define GPIO_ISR_OFS        0x34u   /*                          RM 8.6.9  */
#define GPIO_ICR_OFS        0x38u   /* R1W0                     RM 8.6.10 */
#define GPIO_FILTER_OFS     0x40u   /*                          RM 8.6.11 */
#define GPIO_IDR_OFS        0x50u   /*                          RM 8.6.12 */
#define GPIO_ODR_OFS        0x54u   /*                          RM 8.6.13 */
#define GPIO_BRR_OFS        0x58u   /* write 1 -> ODR bit = 0   RM 8.6.14 */
#define GPIO_BSRR_OFS       0x5Cu   /* [15:0] set, [31:16] clr  RM 8.6.15 */

#define GPIOA_DIR           REG32(GPIOA_BASE + GPIO_DIR_OFS)
#define GPIOA_OPENDRAIN     REG32(GPIOA_BASE + GPIO_OPENDRAIN_OFS)
#define GPIOA_PUR           REG32(GPIOA_BASE + GPIO_PUR_OFS)
#define GPIOA_AFRL          REG32(GPIOA_BASE + GPIO_AFRL_OFS)
#define GPIOA_ANALOG        REG32(GPIOA_BASE + GPIO_ANALOG_OFS)
#define GPIOA_RISEIE        REG32(GPIOA_BASE + GPIO_RISEIE_OFS)
#define GPIOA_FALLIE        REG32(GPIOA_BASE + GPIO_FALLIE_OFS)
#define GPIOA_ISR           REG32(GPIOA_BASE + GPIO_ISR_OFS)
#define GPIOA_ICR           REG32(GPIOA_BASE + GPIO_ICR_OFS)
#define GPIOA_FILTER        REG32(GPIOA_BASE + GPIO_FILTER_OFS)
#define GPIOA_IDR           REG32(GPIOA_BASE + GPIO_IDR_OFS)
#define GPIOA_ODR           REG32(GPIOA_BASE + GPIO_ODR_OFS)
#define GPIOA_BRR           REG32(GPIOA_BASE + GPIO_BRR_OFS)
#define GPIOA_BSRR          REG32(GPIOA_BASE + GPIO_BSRR_OFS)

#define GPIOB_DIR           REG32(GPIOB_BASE + GPIO_DIR_OFS)
#define GPIOB_PUR           REG32(GPIOB_BASE + GPIO_PUR_OFS)
#define GPIOB_ANALOG        REG32(GPIOB_BASE + GPIO_ANALOG_OFS)
#define GPIOB_RISEIE        REG32(GPIOB_BASE + GPIO_RISEIE_OFS)
#define GPIOB_FALLIE        REG32(GPIOB_BASE + GPIO_FALLIE_OFS)

/* ------------------------------------------------------------------------
 * LPTIM, RM 12.6 Table 12-5 (p.216), RM 12.7 (p.217-224)
 * ---------------------------------------------------------------------- */
#define LPTIM_BASE          0x40006000u
#define LPTIM_ISR           REG32(LPTIM_BASE + 0x00u)   /* RM 12.7.7        */
#define LPTIM_ICR           REG32(LPTIM_BASE + 0x04u)   /* R1W0, RM 12.7.8  */
#define LPTIM_IER           REG32(LPTIM_BASE + 0x08u)   /* RM 12.7.6        */
#define LPTIM_CFGR          REG32(LPTIM_BASE + 0x0Cu)   /* RM 12.7.1        */
#define LPTIM_CR            REG32(LPTIM_BASE + 0x10u)   /* RM 12.7.2        */
#define LPTIM_CMP           REG32(LPTIM_BASE + 0x14u)   /* RM 12.7.5        */
#define LPTIM_ARR           REG32(LPTIM_BASE + 0x18u)   /* RM 12.7.3        */
#define LPTIM_CNT           REG32(LPTIM_BASE + 0x1Cu)   /* RM 12.7.4        */

/* LPTIM_CFGR (RM 12.7.1) */
#define LPTIM_CFGR_ICLKSRC_POS      25u
#define LPTIM_CFGR_ICLKSRC_LSI      (3u << LPTIM_CFGR_ICLKSRC_POS)
#define LPTIM_CFGR_PRS_POS          9u     /* 000 = /1                       */
/* LPTIM_CR (RM 12.7.2). ARST/SRST: writing 0 while they read 1 resets the
 * counter, so always write them as 1 unless a reset is wanted. */
#define LPTIM_CR_EN                 (1u << 0)
#define LPTIM_CR_SNGSTART           (1u << 1)
#define LPTIM_CR_CNTSTART           (1u << 2)
#define LPTIM_CR_SRST               (1u << 3)
#define LPTIM_CR_ARST               (1u << 4)
#define LPTIM_CR_IDLE               (LPTIM_CR_SRST | LPTIM_CR_ARST) /* reset value 0x18 */
/* LPTIM_IER / ISR / ICR bits (RM 12.7.6 - 12.7.8) */
#define LPTIM_IT_CMPM               (1u << 0)
#define LPTIM_IT_ARRM               (1u << 1)
#define LPTIM_IT_EXTTRIG            (1u << 2)
#define LPTIM_IT_CMPOK              (1u << 3)
#define LPTIM_IT_ARROK              (1u << 4)
#define LPTIM_ICR_ALL_BITS          0x7Fu

/* ------------------------------------------------------------------------
 * Interrupt numbers, RM 5.4 Table 5-1 (p.91-92)
 * ---------------------------------------------------------------------- */
#define IRQn_GPIOA                  5u
#define IRQn_GPIOB                  6u
#define IRQn_LPTIM                  19u

/* ------------------------------------------------------------------------
 * Cortex-M0+ core peripherals (ARMv6-M), RM 5.6 Table 5-2 (p.95) for NVIC,
 * RM 3.5 (p.41) for SCB->SCR.
 * ---------------------------------------------------------------------- */
#define NVIC_ISER           REG32(0xE000E100u)
#define NVIC_ICER           REG32(0xE000E180u)
#define NVIC_ISPR           REG32(0xE000E200u)
#define NVIC_ICPR           REG32(0xE000E280u)

#define SCB_SCR             REG32(0xE000ED10u)   /* RM 3.5 */
#define SCB_SCR_SLEEPONEXIT (1u << 1)
#define SCB_SCR_SLEEPDEEP   (1u << 2)

#define SCB_AIRCR           REG32(0xE000ED0Cu)   /* ARMv6-M ARM, B3.2.6 */
#define SCB_AIRCR_VECTKEY   (0x05FAu << 16)
#define SCB_AIRCR_SYSRESETREQ (1u << 2)

/* ------------------------------------------------------------------------
 * Tiny intrinsics (no CMSIS)
 * ---------------------------------------------------------------------- */
static inline void cpu_irq_disable(void) { __asm volatile ("cpsid i" ::: "memory"); }
static inline void cpu_irq_enable(void)  { __asm volatile ("cpsie i" ::: "memory"); }
static inline void cpu_wfi(void)         { __asm volatile ("wfi" ::: "memory"); }
static inline void cpu_dsb(void)         { __asm volatile ("dsb" ::: "memory"); }
static inline void cpu_isb(void)         { __asm volatile ("isb" ::: "memory"); }

static inline uint32_t cpu_get_primask(void)
{
    uint32_t r;
    __asm volatile ("mrs %0, primask" : "=r"(r) :: "memory");
    return r;
}

static inline void cpu_set_primask(uint32_t v)
{
    __asm volatile ("msr primask, %0" :: "r"(v) : "memory");
}

#endif /* CW32L010_REGS_H */
