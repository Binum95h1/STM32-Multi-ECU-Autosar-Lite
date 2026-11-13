.DEFAULT_GOAL := all
PROJECT := main_node_autosar_lite_f103

CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
SIZE := $(CROSS_COMPILE)size

CFLAGS := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft -std=c11 -O0 -g3 \
          -ffreestanding -fdata-sections -ffunction-sections \
          -Wall -Wextra -Werror -Wformat=2 -Wdate-time -fstack-usage -MMD -MP
CFLAGS += $(EXTRA_CFLAGS)

INCLUDES := -IBase -IConfig -IServices -IBsw -IMcal \
            -IEcuAbstraction -IRte -ISwc -IApp

LDFLAGS := -T linker.ld \
           -Wl,--gc-sections \
           -Wl,-Map=$(PROJECT).map \
           -nostartfiles \
           -specs=nosys.specs \
           -specs=nano.specs

SRCS := App/main.c \
        tests/loopback_probe.c \
        Bsw/EcuM.c \
        Bsw/BswM.c \
        Bsw/CanIf.c \
        Bsw/CanIf_PBcfg.c \
        Bsw/PduR.c \
        Bsw/PduR_PBcfg.c \
        Services/OsIf.c \
        Services/Det.c \
        Services/SchM.c \
        Services/PeerMonitor.c \
        Services/SystemHealth.c \
        Mcal/Adc.c \
        Mcal/I2c.c \
        Mcal/Mcu.c \
        Mcal/Uart.c \
        Mcal/Dio.c \
        Mcal/Can.c \
        Mcal/Can_PBcfg.c \
        EcuAbstraction/LcdIf.c \
        EcuAbstraction/ComIf.c \
        Rte/Rte_Main.c \
        Swc/MainNodeS.c \
        Swc/MainNodeS_Data.c

OBJS := $(SRCS:.c=.o) startup_stm32f103c8tx.o

all: $(PROJECT).elf $(PROJECT).bin

size: $(PROJECT).elf
	$(SIZE) $<

-include $(OBJS:.o=.d)

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

startup_stm32f103c8tx.o: startup_stm32f103c8tx.s
	$(CC) $(CFLAGS) -c $< -o $@

$(PROJECT).elf: $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@

$(PROJECT).bin: $(PROJECT).elf
	$(OBJCOPY) -O binary $< $@

clean:
	rm -f $(OBJS) $(OBJS:.o=.d) $(PROJECT).elf $(PROJECT).bin $(PROJECT).map main_node_autosar_lite_f407.elf main_node_autosar_lite_f407.bin

.PHONY: all clean size
