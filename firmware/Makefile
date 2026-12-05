# STM32 Studio — firmware 32F746GDISCOVERY
# make            -> build/stm32studio-fw.bin (+ .elf .hex)
# Prérequis : arm-none-eabi-gcc, sources dans deps/ (./deps.sh)
TARGET  = stm32studio-fw
BUILD   = build
D       = deps
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size

CPU   = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard
DEFS  = -DSTM32F746xx -DUSE_HAL_DRIVER -DLV_CONF_INCLUDE_SIMPLE -DSTUDIO_FW
INC   = -Isrc -I$(D)/hal/Inc -I$(D)/cmsis_device/Include -I$(D)/cmsis_core/CMSIS/Core/Include \
        -I$(D)/Drivers/BSP/STM32746G-Discovery -I$(D)/lvgl -I$(D)/fatfs/src -I$(D)/lwip/src/include -I$(D)/lwip/system -I$(D)/Drivers/BSP/Components/lan8742
CFLAGS = $(CPU) $(DEFS) $(INC) -O2 -g -ffunction-sections -fdata-sections -Wall -std=gnu11 -MMD -MP
LDFLAGS = $(CPU) -Tsrc/STM32F746NGHx_FLASH.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map \
          -specs=nano.specs -specs=nosys.specs -Wl,--print-memory-usage -lm

BSP = $(D)/Drivers/BSP/STM32746G-Discovery
SRC  = $(wildcard src/*.c)
SRC += $(filter-out %_template.c,$(wildcard $(D)/hal/Src/*.c))
SRC += $(BSP)/stm32746g_discovery.c $(BSP)/stm32746g_discovery_lcd.c $(BSP)/stm32746g_discovery_sdram.c \
       $(BSP)/stm32746g_discovery_ts.c $(BSP)/stm32746g_discovery_audio.c $(BSP)/stm32746g_discovery_sd.c
SRC += $(D)/fatfs/src/ff.c $(D)/fatfs/src/option/ccsbcs.c
SRC += $(wildcard $(D)/lwip/src/core/*.c) $(wildcard $(D)/lwip/src/core/ipv4/*.c) $(D)/lwip/src/netif/ethernet.c
SRC += $(D)/Drivers/BSP/Components/lan8742/lan8742.c
SRC += $(D)/Drivers/BSP/Components/ft5336/ft5336.c $(D)/Drivers/BSP/Components/wm8994/wm8994.c
SRC += $(shell find $(D)/lvgl/src -name '*.c')
ASM  = src/startup_stm32f746xx.s
# page du studio servie par la carte (dernière version trouvée dans ../studio)
STUDIO_HTML ?= $(shell ls -v ../studio/stm32studio-pc*.html 2>/dev/null | tail -1)
SRC += $(BUILD)/studio_html.c

OBJ = $(patsubst %.c,$(BUILD)/%.o,$(SRC)) $(patsubst %.s,$(BUILD)/%.o,$(ASM))

all: $(BUILD)/$(TARGET).bin $(BUILD)/$(TARGET).hex

$(BUILD)/studio_html.c: $(STUDIO_HTML) tools/html2c.py
	@mkdir -p $(BUILD)
	python3 tools/html2c.py "$(STUDIO_HTML)" $@
$(BUILD)/build/studio_html.o: $(BUILD)/studio_html.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	$(CC) $(CPU) -c $< -o $@
$(BUILD)/$(TARGET).elf: $(OBJ)
	$(CC) $(OBJ) $(LDFLAGS) -o $@
	$(SIZE) $@
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@
clean:
	rm -rf $(BUILD)
.PHONY: all clean
-include $(OBJ:.o=.d)
