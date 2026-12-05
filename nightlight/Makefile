TARGET    := nightlight
BUILD_DIR := build
PREFIX    ?= arm-none-eabi-
CC        := $(PREFIX)gcc
SIZE      := $(PREFIX)size
OPT       ?= -O0

FREERTOS  := Middlewares/Third_Party/FreeRTOS/Source

C_SOURCES := \
  $(wildcard Core/Src/*.c) \
  $(wildcard Drivers/STM32F4xx_HAL_Driver/Src/*.c) \
  $(FREERTOS)/tasks.c \
  $(FREERTOS)/queue.c \
  $(FREERTOS)/list.c \
  $(FREERTOS)/portable/GCC/ARM_CM4F/port.c
ASM_SOURCES := Core/Startup/startup_stm32f446retx.s

INCLUDES := \
  -ICore/Inc \
  -IDrivers/STM32F4xx_HAL_Driver/Inc \
  -IDrivers/STM32F4xx_HAL_Driver/Inc/Legacy \
  -IDrivers/CMSIS/Device/ST/STM32F4xx/Include \
  -IDrivers/CMSIS/Include \
  -I$(FREERTOS)/include \
  -I$(FREERTOS)/portable/GCC/ARM_CM4F

MCU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS    := -DDEBUG -DUSE_HAL_DRIVER -DSTM32F446xx
CFLAGS  := $(MCU) $(DEFS) $(INCLUDES) $(OPT) -std=gnu11 -g3 -Wall \
           -ffunction-sections -fdata-sections --specs=nano.specs -MMD -MP
LDFLAGS := $(MCU) -TSTM32F446RETX_FLASH.ld --specs=nosys.specs --specs=nano.specs \
           -Wl,-Map=$(BUILD_DIR)/$(TARGET).map -Wl,--gc-sections -static \
           -Wl,--start-group -lc -lm -Wl,--end-group

OBJECTS := $(addprefix $(BUILD_DIR)/,$(C_SOURCES:.c=.o) $(ASM_SOURCES:.s=.o))

.PHONY: all flash clean
all: $(BUILD_DIR)/$(TARGET).elf

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	$(SIZE) $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(MCU) -x assembler-with-cpp -c $< -o $@

flash: $(BUILD_DIR)/$(TARGET).elf
	openocd -f interface/stlink.cfg -f target/stm32f4x.cfg \
	        -c "program $< verify reset exit"

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJECTS:.o=.d)
