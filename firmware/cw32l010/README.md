# kitritiled firmware for CW32L010F8U6

Bare-metal C firmware (no vendor SDK) for the Wuhan Xinyuan CW32L010F8U6
(Cortex-M0+, QFN-20). It replaces the PIC12LF1571 + 74LVC1G123 monostable of
the tritiled v3.0 "selectable runtime" design with a single MCU that makes the
short GATE pulse itself and sleeps in DeepSleep between pulses.

Behaviour is a straight port of
`tritiled/software/tritiled30/src/tritiled_v30_selectable_runtime.c`.

References used below:

- **RM**: CW32L010 Reference Manual, Rev 1.0 (English, 610 pages)
- **DS**: CW32L010 datasheet (Chinese), Rev 1.0

## Files

| File | Purpose |
|------|---------|
| `main.c` | Application: clocks, GPIO, LPTIM, config mode, run mode, flash storage, pulse code |
| `startup.c` | Vector table (RM 5.4) and reset handler (.data/.ramfunc copy, .bss clear) |
| `cw32l010_regs.h` | The few registers used, each block citing its RM section |
| `board.h` | Pin map and `gate_force_low()` |
| `config.h` | Tunables: `PULSE_NS`, `F_LSI_HZ`, `HSI_DIV`, `N_CYCLES`, `N_PULSES`, ... |
| `cw32l010.ld` | Linker script: 64 KB flash minus the last 512 B page, 4 KB SRAM |
| `Makefile` | `make` / `make clean` (also `make kitritiled_cw32l010.lst` for a disassembly) |

## Pin map (QFN-20)

| Pin | Port | Function |
|-----|------|----------|
| 1 | PB07/NRST | Reset (left as NRST) |
| 2 | PA00 | BUTTON to GND. Internal pull-up, falling-edge interrupt. Only enabled in config mode, analog (pull-up off) in run mode |
| 7 | PA02 | GATE to AO3400A, push-pull output, driven low from the first instructions of `Reset_Handler`. 1M external pull-down holds it off while the pin is hi-Z (during reset it is in analog, hi-Z state, RM 8.3.7) |
| 14 | PA07 | SWDIO (left as SWD) |
| 15 | PA08 | SWCLK (left as SWD) |
| 3, 10-13 | PA01, PA03-PA06 | unused, analog mode |
| 8, 9, 16-20 | PB00-PB06 | unused, analog mode |
| 4, 5, 6 | VSS, Vcore, VDD | supply (Vcore needs 100-470 nF) |

## Building

Needs `arm-none-eabi-gcc` (tested with Ubuntu's 13.2.1) and make:

```
make            # kitritiled_cw32l010.elf / .hex / .bin
make clean
```

Builds with `-Wall -Wextra -Wshadow -Wundef` and no warnings. Current size:
about 1.7 KB flash, 132 B static RAM (120 B of it is the SRAM-resident pulse
code and ISR), the rest of the 4 KB is stack.

Options can be overridden on the command line, for example:

```
make clean all CFLAGS_EXTRA="-DPULSE_NS=200 -DF_LSI_HZ=32950"
```

## Flashing (SWD)

SWD is on the header: SWDIO (PA07), SWCLK (PA08), NRST, GND, VDD.

**Always connect under reset.** In run mode the chip spends nearly all of its
time in DeepSleep, where the debug link drops, so a normal "attach" usually
fails. With NRST on the header the probe can hold the part in reset, connect,
halt and then program.

pyOCD with any CMSIS-DAP probe (or J-Link) needs the CW32L010 device pack:

```
pyocd pack find cw32l010
pyocd pack install <the pack name it reports>
pyocd list --targets | grep -i cw32          # find the exact target name
pyocd flash -t <target> -M under-reset kitritiled_cw32l010.hex
```

J-Link: if your J-Link software knows the CW32L010, use J-Flash / JLinkExe with
"connect under reset" and load the `.hex`. If not, use pyOCD with the J-Link
as the probe (`pyocd flash -u <serial> ...`).

OpenOCD: mainline OpenOCD has (as far as I know) no flash driver for the CW32
family, so it can debug but probably not program this part. Prefer pyOCD.

Fallback: the factory ISP bootloader on UART1 (PA07/PA08, RM 2.6) with the
vendor's ISP tool.

Note on reset flags: flashing ends with a debugger/NRST/SYSRESETREQ reset,
which is *not* a power-on reset, so the board starts straight in run mode with
the stored level (level 1 on a blank chip). Power-cycle the board (remove the
cell for a few seconds) to get into config mode.

## Behaviour

Levels (level 1 is the dimmest; blink count for level n is n):

| Level | PIC period | Rate (Hz) | LPTIM ticks @ 32768 Hz | Actual rate (Hz) |
|------:|-----------:|----------:|-----------------------:|-----------------:|
| 1  | 732 | 42.35 | 774 | 42.34 |
| 2  | 553 | 56.06 | 585 | 56.01 |
| 3  | 392 | 79.08 | 414 | 79.15 |
| 4  | 248 | 125.0 | 262 | 125.07 |
| 5  | 118 | 262.7 | 125 | 262.14 |
| 6  | 86  | 360.5 | 91  | 360.09 |
| 7  | 67  | 462.7 | 71  | 461.52 |
| 8  | 55  | 563.6 | 58  | 564.97 |
| 9  | 47  | 659.6 | 50  | 655.36 |
| 10 | 41  | 756.1 | 43  | 762.05 |

ticks = round(F_LSI x P / 31000) = round(F_LSI / rate). The LPTIM in
continuous mode counts 0..ARR (ARR + 1 ticks per period), so ARR = ticks - 1.

**Power-on reset** (SYSCTRL_RESETFLAG.POR set, RM 4.7.17): config mode, same
flow as the PIC:

1. Start at level 1, cycle counter = 3.
2. Pulse at the current level ("preview") and DeepSleep for up to 4 s.
3. Button falling edge: keep previewing for 64 ms (debounce, button interrupt
   masked), discard any latched edges, then if the button is *still pressed*
   advance the level (10 wraps to 1) and reset the cycle counter to 3.
4. 4 s with no press: stop pulsing, wait 512 ms, then blink the level number.
   Each blink is 15 pulses back to back (at least 10 us apart), blinks are
   512 ms apart. Decrement the cycle counter.
5. Repeat from 2 until the cycle counter reaches 0, then store the level in
   flash and go to run mode.

As on the PIC, a press during the blink-out is latched and acted on as soon as
the next preview starts.

**Any other reset**: read the level from flash (blank or invalid record means
level 1) and go to run mode.

**Run mode**: button pin back to analog. LPTIM (clocked from LSI) interrupts
once per period; the ISR, which runs from SRAM, fires one GATE pulse and the
core goes straight back to DeepSleep through SLEEPONEXIT. No thread-mode code
runs any more.

## Design notes

### Clocks and DeepSleep

- SYSCLK = HCLK = PCLK = HSI = HSIOSC (48 MHz) / `HSI_DIV`, default 1, so
  48 MHz with 1 flash wait state (RM 4.5.2 switching procedure, RM 7.4 wait
  states, RM 4.7.4 DIV encoding). HSIOSC trim is left as the boot ROM set it.
- LSI enabled with the factory trim word from 0x001007C2 (RM 4.4.2, 4.7.5),
  WAITCYCLE = 6 cycles, waits for SYSCTRL_LSI.STABLE.
- DeepSleep: `SCB->SCR.SLEEPDEEP = 1` and `WFI` (RM 3.3.1, 3.5). HSIOSC stops
  automatically, LSI and the LPTIM keep running (RM 3.3, Table 3-1). LPTIM
  (IRQ19) and GPIOA (IRQ5) can wake the core from DeepSleep (RM 3.3.2
  Table 3-3).
- `SYSCTRL_CR2.WAKEUPCLK` stays 0: after wake-up the core resumes on the same
  clock source (HSI, 48 MHz) once HSIOSC is stable (RM 4.3.2; DS 7.3.6 gives
  5.5 us typ / 6.5 us max wake-up and says the SYSCLK source is kept). So
  there is no clock re-configuration per pulse.
- The IWDT is never started (it only runs after a write of 0xCCCC to
  IWDT_KR, RM chapter 15). No other peripheral clocks are enabled except
  GPIOA/B, FLASH (configuration clock) and LPTIM.
- Flash erase/program is done only once, at the end of config mode, and
  FLASH_CR1.MODE is back to 0 before the next DeepSleep (RM 3.3.1 caution).

### GATE pulse and its resolution

The pulse is generated by a single inline-asm block running from SRAM with
interrupts masked:

```
str  mask, [GPIOA, #0x5C]   @ BSRR: GATE high
nop  x (PULSE_CYCLES - 2)
str  mask, [GPIOA, #0x58]   @ BRR:  GATE low
```

SRAM has zero wait states at any clock (RM 2.3), a Cortex-M0+ STR takes 2
cycles and a NOP 1 cycle, so the two GPIO writes are exactly
`PULSE_CYCLES` HCLK cycles apart.

- `PULSE_CYCLES = round(PULSE_NS x F_CPU)`, minimum 2.
- Resolution: 1 HCLK cycle = **20.83 ns at 48 MHz** (41.67 ns with
  `HSI_DIV=2`, 24 MHz).
- Default `PULSE_NS = 160` gives 8 cycles = **166.7 ns**. Shortest possible
  pulse: 41.7 ns.
- Interrupts are masked (PRIMASK) across the two stores, so nothing can
  preempt between "high" and "low". The fault handlers also drive GATE low
  before resetting.

Both the LPTIM ISR and the pulse function are placed in `.ramfunc` (copied to
SRAM by the reset handler), so the whole wake-to-pulse path has no flash wait
states.

### Tuning

- **Pulse width**: `PULSE_NS` in `config.h` (or `CFLAGS_EXTRA=-DPULSE_NS=...`).
  It is rounded to whole CPU cycles; check the result with
  `make kitritiled_cw32l010.lst` (count the NOPs in `LPTIM_IRQHandler`) and
  with a scope on the gate. The peak inductor current is about
  V x t / L = 3 V x 167 ns / 1 mH = 0.5 mA.
- **LSI frequency**: the LPTIM reload values are computed from `F_LSI_HZ`
  (default 32768; the manual's nominal is 32.8 kHz, factory trimmed to +-1 %
  at 25 C and +-3 % over -40..85 C, DS table 7-19). Measure the real rate
  (e.g. the LED pulse rate on a scope: rate = F_LSI / ticks) and set
  `F_LSI_HZ` to the measured value. Alternatively define `LSI_TRIM_OVERRIDE`
  in `config.h` to write your own 10-bit trim into SYSCTRL_LSI.TRIM (each step
  lowers LSI by about 0.16 %, RM 4.7.5).
- **Core clock**: `HSI_DIV` (1 = 48 MHz default, 2 = 24 MHz with 0 flash wait
  states). At 48 MHz the ISR finishes in about half the time; per the DS run
  current table (2.7 mA at 48 MHz vs 2.1 mA at 24 MHz, peripherals off) the
  charge per wake-up is lower at 48 MHz.

### Flash storage

The level is a 32-bit record `0x4C56_xxyy` (yy = level index, xx = its
complement) at 0x0000FE00, the start of the last 512-byte page (page 127).
The linker script keeps that page out of the FLASH region. Saving follows
RM 7.5.1 (page erase) and 7.5.2 (program): MODE = erase, unlock LOCK15
(pages 120-127) in FLASH_PAGELOCK with key 0x5A5A, write anywhere in the page,
wait for BUSY = 0, MODE = program, write the word, wait, relock, MODE = read.
The write is skipped if the stored record is already identical.

## Things I could not verify from the manual (check on hardware)

1. **LPTIM ARR write while enabled**: the firmware sets EN = 1 first, then
   writes ARR and polls ARROK (bounded wait), then CNTSTART, mirroring the
   STM32-style LPTIM this block resembles. RM 12.3.2/12.3.7 do not say
   whether ARR may also be written while EN = 0.
2. **LPTIM period = ARR + 1**: inferred from RM 12.3.4 ("counter overflows and
   starts to count up in the next cycle"). If the measured rate is off by one
   tick, change `ARR = ticks - 1` in `lptim_start()`.
3. **One pulse per period**: the ISR clears ARRM through LPTIM_ICR and reads
   LPTIM_ISR back before returning. If the flag clear needed an LSI clock edge
   to take effect, the ISR could re-enter and double-pulse. Check with a scope
   that there is exactly one gate pulse per period.
4. **Reading the factory LSI trim at 0x001007C2**: RM 4.4.2 and 4.7.5 say to
   read it from there, while RM 7.3 says the 2 KB boot area is not
   user-accessible. If that read faults (the board would reset-loop), define
   `LSI_TRIM_OVERRIDE` to skip it.
5. **HSIOSC trim**: assumed to be loaded by the boot ROM (the chip runs from
   HSI out of reset and RM 4.3.4 forbids changing HSIOSC parameters while it
   runs), so only the divider is changed. Check the 48 MHz with MCO if rates
   or pulse width look off.
6. **GPIO write timing**: the pulse width formula assumes the GPIO block (on
   AHB) accepts stores with no extra wait states. If it adds w wait states
   the pulse grows to PULSE_CYCLES + w cycles. Measure on the gate.
7. **Flash erase/program at 48 MHz**: the manual gives no HCLK requirement
   for erase/program timing. If saving fails, the stored level falls back to
   level 1 on the next non-POR reset.
8. **Reset flag semantics**: config mode is entered when RESETFLAG.POR is set
   (POR or BOR). The flags are cleared right after reading. A brown-out on a
   sagging cell therefore also enters config mode (and re-saves the level
   chosen there), which is the same as the PIC's !nPOR behaviour.
9. **DeepSleep current**: DS table 7-10 gives 0.3 uA (all oscillators off);
   LSI adds about 1 uA (DS table 7-19). Each wake-up costs roughly 5.5 us of
   HSIOSC start-up plus under 1 us of 48 MHz execution, very roughly a few nC,
   so at the brightest levels the wake-ups likely dominate the MCU's share of
   the budget. This is an estimate only; measure the average current at
   levels 1 and 10.
10. **NOP encoding**: the assembler emits `mov r8, r8` (0x46C0) for `nop`;
    this is a 1-cycle instruction on the Cortex-M0+, same as the hint NOP.
