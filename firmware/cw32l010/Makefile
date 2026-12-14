# kitritiled firmware for CW32L010F8U6 (Cortex-M0+), bare metal, no SDK.
#
#   make            build kitritiled_cw32l010.elf / .hex / .bin
#   make clean
#
# Extra defines, e.g.: make CFLAGS_EXTRA="-DPULSE_NS=200 -DF_LSI_HZ=32800"

TARGET  := kitritiled_cw32l010
PREFIX  ?= arm-none-eabi-
CC      := $(PREFIX)gcc
OBJCOPY := $(PREFIX)objcopy
OBJDUMP := $(PREFIX)objdump
SIZE    := $(PREFIX)size

SRCS    := startup.c main.c
OBJS    := $(SRCS:.c=.o)
LDSCRIPT := cw32l010.ld

CPUFLAGS := -mcpu=cortex-m0plus -mthumb
# inline asm in main.c is written in unified syntax
ASMSYNTAX := -masm-syntax-unified
CFLAGS  := $(CPUFLAGS) $(ASMSYNTAX) -Os -g -std=c11 -ffreestanding \
           -ffunction-sections -fdata-sections \
           -Wall -Wextra -Wshadow -Wundef \
           $(CFLAGS_EXTRA)
LDFLAGS := $(CPUFLAGS) -nostdlib -nostartfiles -T $(LDSCRIPT) \
           -Wl,--gc-sections -Wl,-Map=$(TARGET).map -Wl,--print-memory-usage
LDLIBS  := -lgcc

.PHONY: all clean

all: $(TARGET).elf $(TARGET).hex $(TARGET).bin

%.o: %.c cw32l010_regs.h board.h config.h Makefile
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) $(LDSCRIPT)
	$(CC) $(LDFLAGS) $(OBJS) $(LDLIBS) -o $@
	$(SIZE) $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

# Disassembly listing, handy to check the pulse sequence.
$(TARGET).lst: $(TARGET).elf
	$(OBJDUMP) -d -S $< > $@

clean:
	rm -f $(OBJS) $(TARGET).elf $(TARGET).hex $(TARGET).bin $(TARGET).map $(TARGET).lst
