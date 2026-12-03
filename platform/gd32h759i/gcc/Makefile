# SPDX-License-Identifier: MIT
# Makefile: Build this MCU's firmware with GNU Arm Embedded and shared demo sources.
.DEFAULT_GOAL := all

# Tool prefix can be overridden when the compiler is not on PATH.
CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
SIZE := $(CROSS_COMPILE)size

# Resolve shared source folders relative to this platform's GCC directory.
KERNEL := ../../../srtos
APP := ../../../code
BUILD := build
ELF := $(BUILD)/srtos.elf
LD_SCRIPT := linker.ld

# Select Cortex-M architecture, ABI, and device-specific headers.
MACHINE := -mthumb -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard
DEVICE_DEFINES := -DGD32H73X_75X -DGD32H73XI_75XI
VENDOR_INCLUDES := ../vendor/Firmware/CMSIS \
                   ../vendor/Firmware/CMSIS/GD/GD32H73x_75x/Include \
                   ../vendor/Firmware/GD32H73x_75x_standard_peripheral/Include \
                   ../vendor/inc
SYSTEM_SRC := ../vendor/Firmware/CMSIS/GD/GD32H73x_75x/Source/system_gd32h73x_75x.c
MISC_SRC := ../vendor/Firmware/GD32H73x_75x_standard_peripheral/Source/gd32h73x_75x_misc.c
CPPFLAGS += -I. -I../inc -I$(KERNEL) $(addprefix -I,$(VENDOR_INCLUDES)) $(DEVICE_DEFINES)
CFLAGS += -std=c11 -g -O2 -ffreestanding -ffunction-sections -fdata-sections \
          -fno-unwind-tables -fno-asynchronous-unwind-tables
APP_WARN := -Wall -Wextra -Werror -Wmissing-prototypes -Wstrict-prototypes
LDFLAGS += -nostartfiles -Wl,--gc-sections,-z,noexecstack -Wl,-Map,$(BUILD)/srtos.map
# Use the toolchain C runtime with the device reset handler.
CRT_INIT := $(shell "$(CC)" $(MACHINE) -print-file-name=crti.o)
CRT_FINI := $(shell "$(CC)" $(MACHINE) -print-file-name=crtn.o)
LDLIBS += -lc -lgcc

# Link each startup, platform, application, and scheduler object once.
APP_OBJECTS := $(addprefix $(BUILD)/,main.o gd32h73x_75x_it.o systick.o app_demo.o srtos.o)
OBJECTS := $(BUILD)/startup.o $(APP_OBJECTS) $(BUILD)/system.o $(BUILD)/misc.o

.PHONY: all
all: $(ELF)

$(ELF): $(OBJECTS) $(LD_SCRIPT) Makefile
	"$(CC)" $(MACHINE) $(LDFLAGS) -T "$(LD_SCRIPT)" -o "$@" "$(CRT_INIT)" $(OBJECTS) $(LDLIBS) "$(CRT_FINI)"
	"$(SIZE)" "$@"

$(BUILD):
ifeq ($(OS),Windows_NT)
	cmd.exe /d /c mkdir "$(subst /,\,$(BUILD))"
else
	mkdir -p "$(BUILD)"
endif

$(BUILD)/startup.o: startup.S Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(ASFLAGS) -MMD -MP -c "$<" -o "$@"

$(addprefix $(BUILD)/,srtos.o): $(BUILD)/%.o: $(KERNEL)/%.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MMD -MP -c "$<" -o "$@"

$(BUILD)/app_demo.o: $(APP)/demo.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MMD -MP -c "$<" -o "$@"

$(BUILD)/%.o: ../src/%.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MMD -MP -c "$<" -o "$@"

$(BUILD)/system.o: $(SYSTEM_SRC) Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

$(BUILD)/misc.o: $(MISC_SRC) Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c "$<" -o "$@"

-include $(OBJECTS:.o=.d)
