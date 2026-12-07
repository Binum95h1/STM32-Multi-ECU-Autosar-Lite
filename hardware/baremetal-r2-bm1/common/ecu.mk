# Shared build rules for the bare-metal baseline ECUs.
# Compiler flags are identical to the AUTOSAR-lite projects (R2D142) so that
# Flash/SRAM numbers are directly comparable. OPT can be overridden (-O0/-Os).
CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE := $(CROSS)size
OPT ?= -O0 -g3
COMMON := ../common
CPU := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
CFLAGS := $(CPU) -std=c11 $(OPT) -ffreestanding -fdata-sections -ffunction-sections \
          -Wall -Wextra -Werror -Wformat=2 -Wdate-time -fstack-usage -MMD -MP \
          -I. -I$(COMMON) -DBM_ROLE_CHAR="'$(ROLE_CHAR)'" $(EXTRA_CFLAGS)
LDFLAGS := $(CPU) -T $(COMMON)/linker.ld -Wl,--gc-sections -Wl,-Map=$(PROJECT).map \
           -nostartfiles -specs=nosys.specs -specs=nano.specs
# Objects go to a per-ECU obj/ directory: the shared common/ sources are compiled
# separately for every ECU (BM_ROLE_CHAR differs), never reused across ECUs.
OBJDIR := obj
OBJS := $(addprefix $(OBJDIR)/,$(notdir $(SRCS:.c=.o))) $(OBJDIR)/startup.o
vpath %.c . $(COMMON)
.PHONY: all clean size
all: $(PROJECT).elf $(PROJECT).bin
-include $(OBJS:.o=.d)
$(OBJDIR):
	mkdir -p $@
$(OBJDIR)/%.o: %.c | $(OBJDIR)
	$(CC) $(CFLAGS) -c $< -o $@
$(OBJDIR)/startup.o: $(COMMON)/startup_stm32f103c8tx.s | $(OBJDIR)
	$(CC) $(CPU) -c $< -o $@
$(PROJECT).elf: $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $@
$(PROJECT).bin: $(PROJECT).elf
	$(OBJCOPY) -O binary $< $@
size: $(PROJECT).elf
	$(SIZE) $<
clean:
	rm -rf $(OBJDIR) $(PROJECT).elf $(PROJECT).bin $(PROJECT).map
