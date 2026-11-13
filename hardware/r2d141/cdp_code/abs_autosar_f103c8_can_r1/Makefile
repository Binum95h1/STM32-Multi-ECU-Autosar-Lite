PROJECT := abs_autosar_reg_f103
CC := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE := arm-none-eabi-size
CPU := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
EXTRA_CFLAGS ?=
CFLAGS := $(CPU) -std=c11 -O0 -g3 -ffreestanding -fdata-sections -ffunction-sections -Wall -Wextra -Werror -Wformat=2 -Wdate-time -fstack-usage -MMD -MP $(EXTRA_CFLAGS)
INCLUDES := -IBase -IConfig -IServices -IBsw -IMcal -IEcuAbstraction -IRte -ISwc -IApp
LDFLAGS := $(CPU) -T linker.ld -Wl,--gc-sections -Wl,-Map=$(PROJECT).map -nostartfiles -specs=nosys.specs -specs=nano.specs
SRCS := $(wildcard App/*.c Swc/*.c Rte/*.c Mcal/*.c EcuAbstraction/*.c Services/*.c Bsw/*.c)
OBJS := $(SRCS:.c=.o) startup_stm32f103c8tx.o
DEPS := $(OBJS:.o=.d)
.PHONY: all size clean
all: $(PROJECT).elf $(PROJECT).bin
%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@
startup_stm32f103c8tx.o: startup_stm32f103c8tx.s
	$(CC) $(CFLAGS) -c $< -o $@
$(PROJECT).elf: $(OBJS) linker.ld
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@
$(PROJECT).bin: $(PROJECT).elf
	$(OBJCOPY) -O binary $< $@
size: $(PROJECT).elf
	$(SIZE) $<
ifeq ($(OS),Windows_NT)
clean:
	-cmd /C del /Q $(subst /,\,$(OBJS) $(DEPS) $(PROJECT).elf $(PROJECT).bin $(PROJECT).map) 2>NUL
else
clean:
	rm -f $(OBJS) $(DEPS) $(PROJECT).elf $(PROJECT).bin $(PROJECT).map
endif
-include $(DEPS)
