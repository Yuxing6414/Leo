CROSS_COMPILE ?= arm-none-eabi-
HOST_CC ?= cc
SAMPLE_PERIOD_MS ?= 2000

CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
SIZE := $(CROSS_COMPILE)size

CPU := -mcpu=cortex-m0plus -mthumb
WARN := -Wall -Wextra -Werror -Wshadow -Wstrict-prototypes
FW_FLAGS := $(CPU) -std=c11 -Os -g3 $(WARN) -ffreestanding \
            -ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
FW := build/weather
OBJECTS := build/startup.o build/board.o build/bmp280.o build/aht20.o build/bh1750.o build/main.o
CONFIG_STAMP := build/sample-period-$(SAMPLE_PERIOD_MS)

.PHONY: all test size clean
all: $(FW).elf $(FW).bin $(FW).srec

build:
	mkdir -p $@

$(CONFIG_STAMP): | build
	rm -f build/sample-period-*
	touch $@

build/main.o: $(CONFIG_STAMP)

build/%.o: %.c | build
	$(CC) $(CPPFLAGS) $(FW_FLAGS) -DSAMPLE_PERIOD_MS=$(SAMPLE_PERIOD_MS) -MMD -MP -c $< -o $@

build/startup.o: startup.S | build
	$(CC) $(CPPFLAGS) $(CPU) -g3 -c $< -o $@

$(FW).elf: $(OBJECTS) kl05z.ld
	$(CC) $(CPU) -nostdlib -T kl05z.ld -Wl,--gc-sections,-z,noexecstack,-Map=$(FW).map $(OBJECTS) -lgcc -o $@

$(FW).bin: $(FW).elf
	$(OBJCOPY) -O binary $< $@

$(FW).srec: $(FW).elf
	$(OBJCOPY) -O srec $< $@

size: $(FW).elf
	$(SIZE) $<

build/test_bmp280: test_bmp280.c bmp280.c bmp280.h board.h | build
	$(HOST_CC) -std=c11 -O2 -g $(WARN) test_bmp280.c bmp280.c -o $@

build/test_aht20: test_aht20.c aht20.c aht20.h board.h | build
	$(HOST_CC) -std=c11 -O2 -g $(WARN) test_aht20.c aht20.c -o $@

build/test_bh1750: test_bh1750.c bh1750.c bh1750.h board.h | build
	$(HOST_CC) -std=c11 -O2 -g $(WARN) test_bh1750.c bh1750.c -o $@

test: build/test_bmp280 build/test_aht20 build/test_bh1750
	./build/test_bmp280
	./build/test_aht20
	./build/test_bh1750

clean:
	rm -rf build

-include $(OBJECTS:.o=.d)
