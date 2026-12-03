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
MACHINE := -mthumb -mcpu=cortex-m3 -mfloat-abi=soft
DEVICE_DEFINES := -DSTM32F10X_MD
VENDOR_INCLUDES := ../vendor/Firmware/Libraries/CMSIS/CM3/CoreSupport \
                   ../vendor/Firmware/Libraries/CMSIS/CM3/DeviceSupport/ST/STM32F10x
CMSIS_CORE_SRC := ../vendor/Firmware/Libraries/CMSIS/CM3/CoreSupport/core_cm3.c
SYSTEM_SRC := ../vendor/Firmware/Libraries/CMSIS/CM3/DeviceSupport/ST/STM32F10x/system_stm32f10x.c
CPPFLAGS += -I. -I../inc -I$(KERNEL) $(addprefix -isystem ,$(VENDOR_INCLUDES)) $(DEVICE_DEFINES)
CFLAGS += -std=c11 -g -O2 -ffreestanding -ffunction-sections -fdata-sections \
          -fno-unwind-tables -fno-asynchronous-unwind-tables
APP_WARN := -Wall -Wextra -Werror -Wmissing-prototypes -Wstrict-prototypes
LDFLAGS += -nostartfiles -Wl,--gc-sections,-z,noexecstack -Wl,-Map,$(BUILD)/srtos.map
# Use the toolchain C runtime with the device reset handler.
CRT_INIT := $(shell "$(CC)" $(MACHINE) -print-file-name=crti.o)
CRT_FINI := $(shell "$(CC)" $(MACHINE) -print-file-name=crtn.o)
LDLIBS += -lc -lgcc

# Link each startup, platform, application, and scheduler object once.
APP_OBJECTS := $(addprefix $(BUILD)/,main.o stm32f10x_it.o systick.o app_demo.o srtos.o)
OBJECTS := $(BUILD)/startup.o $(APP_OBJECTS) $(BUILD)/system.o $(BUILD)/core_cm3.o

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
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(ASFLAGS) -MD -MP -c "$<" -o "$@"

$(addprefix $(BUILD)/,srtos.o): $(BUILD)/%.o: $(KERNEL)/%.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MD -MP -c "$<" -o "$@"

$(BUILD)/app_demo.o: $(APP)/demo.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MD -MP -c "$<" -o "$@"

$(BUILD)/%.o: ../src/%.c Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) $(APP_WARN) -MD -MP -c "$<" -o "$@"

$(BUILD)/system.o: $(SYSTEM_SRC) Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) -MD -MP -c "$<" -o "$@"

$(BUILD)/core_cm3.o: $(CMSIS_CORE_SRC) Makefile | $(BUILD)
	"$(CC)" $(MACHINE) $(CPPFLAGS) $(CFLAGS) -MD -MP -c "$<" -o "$@"

-include $(OBJECTS:.o=.d)
