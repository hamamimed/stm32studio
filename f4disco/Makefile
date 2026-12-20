# STM32 Studio — firmware du coprocesseur STM32F4DISCOVERY (STM32F407VG)
# make  -> build/f4disco-fw.bin (+ .elf .hex)        Prérequis : arm-none-eabi-gcc, sources dans deps/ (./deps.sh)
.DEFAULT_GOAL := all
TARGET  = f4disco-fw
BUILD   = build
D       = deps
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size
CPU   = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS  = -DSTM32F407xx -DUSE_HAL_DRIVER
INC   = -Isrc -I$(D)/hal/Inc -I$(D)/cmsis_device/Include -I$(D)/cmsis_core/CMSIS/Core/Include \
        -I$(D)/usbdev/Core/Inc -I$(D)/usbdev/Class/CDC/Inc -I../firmware/src   # expr.h, geo_blk.h (communs)
CFLAGS = $(CPU) $(DEFS) $(INC) -O2 -g -ffunction-sections -fdata-sections -Wall -std=gnu11 -MMD -MP
LDFLAGS = $(CPU) -Tsrc/link.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map -specs=nano.specs -specs=nosys.specs -Wl,--print-memory-usage -Wl,--no-warn-rwx-segments -u _printf_float -lm
HALSRC = cortex rcc rcc_ex gpio dma pwr pwr_ex flash flash_ex spi i2c i2s i2s_ex tim tim_ex adc adc_ex pcd pcd_ex exti
SRC  = $(wildcard src/*.c) $(D)/cmsis_device/Source/Templates/system_stm32f4xx.c
# fichiers communs avec le firmware de la F746 : formules (expr.c) et blocs « Formules » de l'appli geo (geo_blk.c)
SRC += ../firmware/src/expr.c ../firmware/src/geo_blk.c
SRC += $(D)/hal/Src/stm32f4xx_hal.c $(patsubst %,$(D)/hal/Src/stm32f4xx_hal_%.c,$(HALSRC)) $(D)/hal/Src/stm32f4xx_ll_usb.c
SRC += $(D)/usbdev/Core/Src/usbd_core.c $(D)/usbdev/Core/Src/usbd_ctlreq.c $(D)/usbdev/Core/Src/usbd_ioreq.c $(D)/usbdev/Class/CDC/Src/usbd_cdc.c
ASM  = $(D)/cmsis_device/Source/Templates/gcc/startup_stm32f407xx.s
OBJ  = $(patsubst %.c,$(BUILD)/%.o,$(subst ../,,$(SRC))) $(patsubst %.s,$(BUILD)/%.o,$(ASM))

all: $(BUILD)/$(TARGET).bin $(BUILD)/$(TARGET).hex
$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/firmware/src/%.o: ../firmware/src/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.s
	@mkdir -p $(dir $@)
	@$(CC) $(CPU) -c $< -o $@
$(BUILD)/$(TARGET).elf: $(OBJ) src/link.ld
	@$(CC) $(OBJ) $(LDFLAGS) -o $@
	@$(SIZE) $@
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	@$(OBJCOPY) -O binary $< $@
$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	@$(OBJCOPY) -O ihex $< $@
clean:
	rm -rf $(BUILD)
-include $(OBJ:.o=.d)
.PHONY: all clean
