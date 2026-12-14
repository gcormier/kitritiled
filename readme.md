<a href="https://www.tindie.com/stores/gcormier/"><img src="https://d2ss6ovg47m0r5.cloudfront.net/badges/tindie-mediums.png" alt="I sell on Tindie" width="150" height="78"></a>

# kitritiled
This is a copy of Ted Yapo's tritiled project from https://github.com/tedyapo/tritiled. It is based on the V3.1 design.
I did my best to reproduce the schematic, and optimize it for automated assembly as opposed to hand-assembly. As a result, it uses some slightly different parts, such as 0402 components when possible.

<img  src="image.png" width=30% />

## CW32L010 variant (branch `cw32l010-no123`)
This branch replaces the PIC12LF1571 and the 74LVC1G123 one-shot with a single CW32L010F8U6 (QFN-20, 3x3 mm, 0.4 mm pitch). The MCU sleeps in DeepSleep with its low power timer (LPTIM) running from the internal 32 kHz oscillator, wakes on each LPTIM period, drives the MOSFET gate high for a few cycles (about 167 ns by default), and goes back to sleep. Q1, R2, C3 and the '123 are gone.

| Signal | CW32L010 pin | Notes |
|---|---|---|
| GATE | PA02 (7) | to Q2 gate, R3 1M pull-down keeps it off during reset |
| BTN | PA00 (2) | SW1 to GND, internal pull-up |
| NRST | PB07/NRST (1) | J1 pin 1 |
| SWDIO | PA07 (14) | J1 pin 4 |
| SWCLK | PA08 (15) | J1 pin 5 |
| VCORE | 5 | C4 100n to GND |
| VDD | 6 | C5 100n to GND |

The programming port J1 keeps the same 5 pad, 1.27 mm footprint and position: 1 NRST, 2 3V0, 3 GND, 4 SWDIO, 5 SWCLK.

Battery holder: LAILAN LAIL-CR2032-MO-03 (LCSC C55318149), a THT clip that fits inside the 22.8 mm outline. It sits on the back side, so it is hand soldered after the single sided SMT assembly. Footprint `pcb/BAT_LAIL-CR2032-MO-03.kicad_mod` was drawn from the datasheet; check it against a real part before ordering.

Firmware is in `firmware/cw32l010` (bare metal, arm-none-eabi-gcc, `make`). Usage is the same as the PIC version. See `firmware/cw32l010/README.md` for flashing (SWD with connect under reset, pyOCD) and the list of things that still need to be verified on hardware.

Not yet verified on hardware: the firmware, the battery life (one MCU wake per LED pulse instead of a hardware one-shot), and the autorouted layout.

## Firmware
kitritiled.hex is the firmware to flash. I lost track of the changes I made to the original firmware by Ted - if you use his v30 runtime selectable, it almost works, except the button doesn't seem to trigger the interrupt. It's been a few years since I looked at it, so I pulled the firmware off one of my v1 devices and
that's all I have unfortunately. `modes.h` is also changed slightly from his.

## Flashing
I use MPLAB IPE to flash the firmware with a MPLAB PICkit 5.

## Usage
The device has 10 power levels, and starts on the dimmest setting (level 1).

When you first insert the battery, you have a 10 second window during which you can configure the power level.

This is done by pushing the button on the device. Each push steps up one level in brightness. Once you hit the brightest level (10), it will start back at the dimmest.

When you are done, leave it alone. It will blink the LED to indicate the power level. eg 1 blink for level 1 (dimmest), 2 blinks for level 2, etc., up to 10 blinks for level 10 (brightest).

It will do this three times, at which point it will then lock in at that power level and the button will no longer work.

If you want to change the power level, you need to remove the battery, and wait for the light to go out completely before repeating the above process.