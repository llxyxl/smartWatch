.DEFAULT_GOAL := all

TARGET     := smartWatch
BUILD_DIR  := makeFileBuild
OBJ_DIR    := $(BUILD_DIR)/obj
ELF        := $(BUILD_DIR)/$(TARGET).elf
HEX        := $(BUILD_DIR)/$(TARGET).hex
BIN        := $(BUILD_DIR)/$(TARGET).bin
LDSCRIPT   ?= STM32F103xx_FLASH.ld
PROGRAMMER ?= STM32_Programmer_CLI
OPENOCD    ?= openocd

ifeq ($(shell echo $$__MAKE_SHELL_PROBE__),$$__MAKE_SHELL_PROBE__)
  SHELL_IS_CMD := 1
  SHELL_NAME   := cmd.exe
  MKDIR        := mkdir
  RMDIR        := rmdir /S /Q
else
  SHELL_IS_CMD := 0
  SHELL_NAME   := sh
  MKDIR        := mkdir -p
  RMDIR        := rm -rf
endif

TOOLCHAIN ?= arm-none-eabi-
CC        := $(TOOLCHAIN)gcc
OBJCOPY   := $(TOOLCHAIN)objcopy
SIZE      := $(TOOLCHAIN)size

ifneq ($(wildcard Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c),)
  CUBE_ROOT ?= .
  CUBE_MODE := in-tree (Drivers/ + Middlewares/)
else
  CUBE_REPO := $(firstword $(wildcard \
      C:/Users/*/STM32Cube/Repository/STM32Cube_FW_F1_V1.8.7 \
      C:/ST/STM32Cube/Repository/STM32Cube_FW_F1_V1.8.7 \
      $(HOME)/STM32Cube/Repository/STM32Cube_FW_F1_V1.8.7))
  ifneq ($(wildcard $(CUBE_REPO)/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c),)
    CUBE_ROOT ?= $(CUBE_REPO)
    CUBE_MODE := STM32Cube repository ($(CUBE_REPO))
  else
    CUBE_ROOT ?=
    CUBE_MODE := not found
  endif
endif

ifeq ($(strip $(CUBE_ROOT)),)
$(error HAL/CMSIS/FreeRTOS sources not found. Copy Drivers/ and Middlewares/ into the project (tools/vendor-cube.ps1), or pass CUBE_ROOT=D:/STM32Cube/Repository/STM32Cube_FW_F1_V1.8.7)
endif

HAL_DIR  := $(CUBE_ROOT)/Drivers/STM32F1xx_HAL_Driver
CMSIS_D  := $(CUBE_ROOT)/Drivers/CMSIS
RTOS_DIR := $(CUBE_ROOT)/Middlewares/Third_Party/FreeRTOS/Source

APP_SRC := $(wildcard Core/Src/*.c) $(wildcard Core/others/*.c)

HAL_NAMES := stm32f1xx_hal.c stm32f1xx_hal_cortex.c stm32f1xx_hal_dma.c \
             stm32f1xx_hal_exti.c stm32f1xx_hal_flash.c stm32f1xx_hal_flash_ex.c \
             stm32f1xx_hal_gpio.c stm32f1xx_hal_gpio_ex.c stm32f1xx_hal_i2c.c \
             stm32f1xx_hal_iwdg.c stm32f1xx_hal_pwr.c stm32f1xx_hal_rcc.c \
             stm32f1xx_hal_rcc_ex.c stm32f1xx_hal_tim.c stm32f1xx_hal_tim_ex.c \
             stm32f1xx_hal_uart.c
HAL_SRC := $(addprefix $(HAL_DIR)/Src/,$(HAL_NAMES))

RTOS_CORE := croutine.c event_groups.c list.c queue.c stream_buffer.c tasks.c timers.c
RTOS_SRC  := $(addprefix $(RTOS_DIR)/,$(RTOS_CORE)) \
             $(RTOS_DIR)/CMSIS_RTOS_V2/cmsis_os2.c \
             $(RTOS_DIR)/portable/GCC/ARM_CM3/port.c \
             $(RTOS_DIR)/portable/MemMang/heap_4.c

C_SRC   := $(APP_SRC) $(HAL_SRC) $(RTOS_SRC)
ASM_SRC := startup_stm32f103xb.s

DUPES := $(filter-out $(sort $(notdir $(C_SRC))),$(notdir $(C_SRC)))
ifneq ($(strip $(DUPES)),)
$(error duplicate source file names after flattening the object directory: $(DUPES))
endif

OBJ     := $(addprefix $(OBJ_DIR)/,$(notdir $(C_SRC:.c=.o)))
ASM_OBJ := $(addprefix $(OBJ_DIR)/,$(notdir $(ASM_SRC:.s=.o)))
DEPS    := $(OBJ:.o=.d) $(ASM_OBJ:.o=.d)

MCU        := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft
C_DEFS     := -DUSE_HAL_DRIVER -DSTM32F103xB
C_INCLUDES := \
  -ICore/Inc \
  -ICore/others \
  -I$(HAL_DIR)/Inc \
  -I$(HAL_DIR)/Inc/Legacy \
  -I$(CMSIS_D)/Device/ST/STM32F1xx/Include \
  -I$(CMSIS_D)/Include \
  -I$(RTOS_DIR)/include \
  -I$(RTOS_DIR)/CMSIS_RTOS_V2 \
  -I$(RTOS_DIR)/portable/GCC/ARM_CM3

OPT ?= -Og -g3

ifeq ($(DEBUG),0)
OPT := -Os -g3
endif

CFLAGS := $(MCU) $(C_DEFS) $(C_INCLUDES) $(OPT) \
          -Wall -Wextra -Wno-unused-parameter \
          -ffunction-sections -fdata-sections -fno-common \
          -fno-strict-aliasing -std=gnu11 \
          -MMD -MP

ifeq ($(STACK_USAGE),1)
CFLAGS += -fstack-usage
endif

LIBS := -lc -lm

LDFLAGS := $(MCU) -T$(LDSCRIPT) \
           -specs=nano.specs -specs=nosys.specs \
           -Wl,-Map=$(BUILD_DIR)/$(TARGET).map,--cref \
           -Wl,--gc-sections \
           -Wl,--print-memory-usage \
           $(LIBS)

ifeq ($(V),1)
  Q :=
else
  Q := @
endif

.PHONY: all size clean flash flash-openocd info help

all: $(ELF) $(HEX) $(BIN)
	$(Q)echo "  image: $(ELF) + .hex + .bin"

$(ELF): $(OBJ) $(ASM_OBJ) $(LDSCRIPT) | $(OBJ_DIR)
	$(Q)$(CC) $(OBJ) $(ASM_OBJ) $(LDFLAGS) -o $@

$(HEX): $(ELF)
	$(Q)$(OBJCOPY) -O ihex $< $@

$(BIN): $(ELF)
	$(Q)$(OBJCOPY) -O binary -S $< $@

$(OBJ_DIR):
	$(Q)$(MKDIR) $(BUILD_DIR)
	$(Q)$(MKDIR) $(OBJ_DIR)

define C_RULE
$(OBJ_DIR)/$(notdir $(1:.c=.o)): $(1) | $(OBJ_DIR)
	$$(Q)$$(CC) -c $$(CFLAGS) -o $$@ $$<
endef
$(foreach s,$(C_SRC),$(eval $(call C_RULE,$(s))))

$(OBJ_DIR)/$(notdir $(ASM_SRC:.s=.o)): $(ASM_SRC) | $(OBJ_DIR)
	$(Q)$(CC) -c $(MCU) $(OPT) -x assembler-with-cpp -o $@ $<

size: $(ELF)
	@$(SIZE) $<
	@echo "  regions: FLASH 63488 B (62 KB app + 2 KB time_store), RAM 20480 B"

clean:
	-$(Q)$(RMDIR) $(BUILD_DIR)
	@echo "  clean: $(BUILD_DIR)/ removed"

flash: $(HEX)
	$(PROGRAMMER) -c port=SWD mode=UR -w $< -v -rst

flash-openocd: $(ELF)
	$(OPENOCD) -f interface/stlink.cfg -f target/stm32f1x.cfg \
	  -c "program $< verify reset exit"

info:
	@echo "TARGET       = $(TARGET)"
	@echo "CUBE_ROOT    = $(CUBE_ROOT)"
	@echo "CUBE_MODE    = $(CUBE_MODE)"
	@echo "TOOLCHAIN    = $(TOOLCHAIN)"
	@echo "LDSCRIPT     = $(LDSCRIPT)"
	@echo "DEBUG        = $(if $(DEBUG),$(DEBUG),1)"
	@echo "OPT          = $(OPT)"
	@echo "SHELL        = $(SHELL_NAME)"
	@echo "app sources  = $(words $(APP_SRC))"
	@echo "HAL sources  = $(words $(HAL_SRC))"
	@echo "RTOS sources = $(words $(RTOS_SRC))"
	@echo "objects      = $(words $(OBJ)) .o + 1 .s"

help:
	@echo "make                build elf + hex + bin (prints the FLASH/RAM table)"
	@echo "make size           print text / data / bss"
	@echo "make flash          SWD download with STM32_Programmer_CLI"
	@echo "make flash-openocd  SWD download with OpenOCD"
	@echo "make info           show resolved paths and source counts"
	@echo "make clean          remove build/"
	@echo "variables: CUBE_ROOT=... OPT=\"-O2 -g3\" DEBUG=0 STACK_USAGE=1 V=1"

-include $(DEPS)
