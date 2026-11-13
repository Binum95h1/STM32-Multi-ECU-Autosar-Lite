TARGET := airbag_mpu6050_beep_r2
CC := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE := arm-none-eabi-size
EXTRA_CFLAGS ?= -DAIRBAG_SENSOR_ONLY=0 -DAIRBAG_BUZZER_OUTPUT_ENABLE=0
CPU := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
CFLAGS := $(CPU) -std=c11 -O0 -g3 -ffreestanding -Wall -Wextra -Werror -Wformat=2 -Wdate-time -fstack-usage -ffunction-sections -fdata-sections -MMD -MP $(EXTRA_CFLAGS)
INCLUDES := -IApp -ISwc -IRte -IMcal -IEcuAbstraction -IServices -IConfig -IBase -IBsw
LDFLAGS := $(CPU) -T linker.ld -nostartfiles -specs=nosys.specs -specs=nano.specs -Wl,--gc-sections -Wl,-Map=$(TARGET).map
C_SOURCES := $(wildcard App/*.c Swc/*.c Rte/*.c Mcal/*.c EcuAbstraction/*.c Services/*.c Bsw/*.c)
OBJECTS := $(C_SOURCES:.c=.o) startup_stm32f103.o
DEPS := $(OBJECTS:.o=.d)
.PHONY: all size
all: $(TARGET).elf $(TARGET).bin
$(TARGET).elf: $(OBJECTS) linker.ld
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@
%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@
%.o: %.s
	$(CC) $(CPU) -c $< -o $@
size: $(TARGET).elf
	$(SIZE) $<
-include $(DEPS)
