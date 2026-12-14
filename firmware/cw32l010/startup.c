/*
 * startup.c
 * Vector table and reset handler for the CW32L010 (Cortex-M0+), no SDK.
 *
 * Vector table layout: RM 5.4 Table 5-1 (p.91-92): 16 core entries followed
 * by 32 external IRQ entries (IRQ0..IRQ31). The CPU fetches the initial MSP
 * from 0x00000000 and the reset vector from 0x00000004 (RM 2.6).
 */
#include <stdint.h>
#include "board.h"

extern uint32_t _estack;
extern uint32_t _sidata, _sdata, _edata;   /* .data (incl. .ramfunc) */
extern uint32_t _sbss, _ebss;

extern int main(void);

void Reset_Handler(void);
void Default_Handler(void);

/* Handlers implemented in main.c; anything not implemented falls back to
 * Default_Handler via weak aliases. */
#define WEAK_ALIAS __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void)        WEAK_ALIAS;
void HardFault_Handler(void)  WEAK_ALIAS;
void SVC_Handler(void)        WEAK_ALIAS;
void PendSV_Handler(void)     WEAK_ALIAS;
void SysTick_Handler(void)    WEAK_ALIAS;
void IWDT_IRQHandler(void)    WEAK_ALIAS;
void LVD_IRQHandler(void)     WEAK_ALIAS;
void RTC_IRQHandler(void)     WEAK_ALIAS;
void FLASHRAM_IRQHandler(void) WEAK_ALIAS;
void RCC_IRQHandler(void)     WEAK_ALIAS;
void GPIOA_IRQHandler(void)   WEAK_ALIAS;
void GPIOB_IRQHandler(void)   WEAK_ALIAS;
void ADC_IRQHandler(void)     WEAK_ALIAS;
void ATIM_IRQHandler(void)    WEAK_ALIAS;
void VC1_IRQHandler(void)     WEAK_ALIAS;
void VC2_IRQHandler(void)     WEAK_ALIAS;
void GTIM_IRQHandler(void)    WEAK_ALIAS;
void LPTIM_IRQHandler(void)   WEAK_ALIAS;
void BTIM1_IRQHandler(void)   WEAK_ALIAS;
void BTIM2_IRQHandler(void)   WEAK_ALIAS;
void BTIM3_IRQHandler(void)   WEAK_ALIAS;
void I2C_IRQHandler(void)     WEAK_ALIAS;
void SPI_IRQHandler(void)     WEAK_ALIAS;
void UART1_IRQHandler(void)   WEAK_ALIAS;
void UART2_IRQHandler(void)   WEAK_ALIAS;
void FAULT_IRQHandler(void)   WEAK_ALIAS;

typedef void (*vector_t)(void);

__attribute__((section(".isr_vector"), used))
const vector_t vector_table[48] = {
    (vector_t)(uintptr_t)&_estack, /*  0 initial MSP                  */
    Reset_Handler,                 /*  1                              */
    NMI_Handler,                   /*  2 (not used on CW32L010)       */
    HardFault_Handler,             /*  3                              */
    0, 0, 0, 0, 0, 0, 0,           /*  4-10 reserved                  */
    SVC_Handler,                   /* 11                              */
    0, 0,                          /* 12-13 reserved                  */
    PendSV_Handler,                /* 14                              */
    SysTick_Handler,               /* 15                              */
    IWDT_IRQHandler,               /* IRQ0                            */
    LVD_IRQHandler,                /* IRQ1                            */
    RTC_IRQHandler,                /* IRQ2                            */
    FLASHRAM_IRQHandler,           /* IRQ3                            */
    RCC_IRQHandler,                /* IRQ4                            */
    GPIOA_IRQHandler,              /* IRQ5                            */
    GPIOB_IRQHandler,              /* IRQ6                            */
    0, 0, 0, 0, 0,                 /* IRQ7-11 reserved                */
    ADC_IRQHandler,                /* IRQ12                           */
    ATIM_IRQHandler,               /* IRQ13                           */
    VC1_IRQHandler,                /* IRQ14                           */
    VC2_IRQHandler,                /* IRQ15                           */
    GTIM_IRQHandler,               /* IRQ16                           */
    0, 0,                          /* IRQ17-18 reserved               */
    LPTIM_IRQHandler,              /* IRQ19                           */
    BTIM1_IRQHandler,              /* IRQ20                           */
    BTIM2_IRQHandler,              /* IRQ21                           */
    BTIM3_IRQHandler,              /* IRQ22                           */
    I2C_IRQHandler,                /* IRQ23                           */
    0,                             /* IRQ24 reserved                  */
    SPI_IRQHandler,                /* IRQ25                           */
    0,                             /* IRQ26 reserved                  */
    UART1_IRQHandler,              /* IRQ27                           */
    UART2_IRQHandler,              /* IRQ28                           */
    0, 0,                          /* IRQ29-30 reserved               */
    FAULT_IRQHandler,              /* IRQ31                           */
};

void Reset_Handler(void)
{
    /* First thing: GATE actively low. Uses no RAM variables. */
    gate_force_low();

    /* Copy .data (which also holds .ramfunc code) from flash to SRAM. */
    uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata; )
        *dst++ = *src++;

    /* Zero .bss */
    for (uint32_t *dst = &_sbss; dst < &_ebss; )
        *dst++ = 0;

    main();

    /* main() never returns; if it does, keep the gate off and reset. */
    Default_Handler();
}

/*
 * Any unexpected exception or interrupt: force GATE low (a stuck-high gate
 * would short the cell through the inductor), then request a system reset.
 * After a SYSRESETREQ reset the firmware goes straight to run mode with the
 * saved level (no POR flag).
 */
void Default_Handler(void)
{
    cpu_irq_disable();
    GPIOA_BRR = GATE_MASK;
    cpu_dsb();
    SCB_AIRCR = SCB_AIRCR_VECTKEY | SCB_AIRCR_SYSRESETREQ;
    cpu_dsb();
    for (;;)
        GPIOA_BRR = GATE_MASK;
}
