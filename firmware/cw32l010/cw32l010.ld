/*
 * cw32l010.ld - linker script for CW32L010F8U6
 *
 * Memory map from the CW32L010 Reference Manual Rev 1.0:
 *   RM 2.2.2 Table 2-1: main flash 0x00000000-0x0000FFFF (64 KB),
 *                       SRAM       0x20000000-0x20000FFF (4 KB)
 *   RM 7.3:             flash page size 512 bytes, 128 pages
 *
 * The last flash page (page 127, 0x0000FE00-0x0000FFFF) is reserved for the
 * saved brightness level and is kept out of the FLASH region so no code or
 * constant data can ever land there (the page is erased at run time).
 * Note RM 7.6.4: 0xFFF0-0xFFFF of that page is the "security runtime
 * library" control word; it only becomes active with a specific pattern
 * (0x5A,0x5A,0xA5,0xA5 at 0xFFFA-0xFFFD plus CRC). The firmware only ever
 * writes the first word of the page, so that area stays 0xFF.
 */

ENTRY(Reset_Handler)

MEMORY
{
    FLASH  (rx)  : ORIGIN = 0x00000000, LENGTH = 0xFE00   /* 64 KB - 512 */
    CONFIG (r)   : ORIGIN = 0x0000FE00, LENGTH = 0x200    /* page 127    */
    RAM    (rwx) : ORIGIN = 0x20000000, LENGTH = 4K
}

_estack     = ORIGIN(RAM) + LENGTH(RAM);
_min_stack  = 0x200;           /* checked at link time below */

/* Address of the level record, exported for main.c */
__level_page = ORIGIN(CONFIG);

SECTIONS
{
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))
    } > FLASH

    .text :
    {
        . = ALIGN(4);
        *(.text*)
        *(.rodata*)
        . = ALIGN(4);
    } > FLASH

    /* .data also carries .ramfunc: code that must run from zero-wait SRAM
     * (pulse generator and LPTIM ISR). Reset_Handler copies the whole
     * block from flash to RAM before main(). */
    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.ramfunc)
        *(.ramfunc*)
        *(.data*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT > FLASH

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;
    } > RAM

    /DISCARD/ :
    {
        *(.ARM.exidx*)
        *(.ARM.extab*)
    }
}

ASSERT(_ebss + _min_stack <= _estack, "Not enough SRAM left for the stack")
ASSERT(_sidata + (_edata - _sdata) <= ORIGIN(CONFIG), "Image overlaps the level page")
