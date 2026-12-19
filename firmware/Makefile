# STM32 Studio — firmware 32F746GDISCOVERY
.DEFAULT_GOAL := all
# make            -> build/stm32studio-fw.bin (+ .elf .hex)
# Prérequis : arm-none-eabi-gcc, sources dans deps/ (./deps.sh)
TARGET  = stm32studio-fw
BUILD   = build
D       = deps
CC      = arm-none-eabi-gcc
OBJCOPY = arm-none-eabi-objcopy
SIZE    = arm-none-eabi-size

CPU   = -mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard
# SPLIT=1 (par défaut depuis le firmware 4.9) : firmware réparti, LVGL, médias et studio exécutés depuis la flash QSPI,
#   2 fichiers : stm32studio-fw.bin (flash interne) + stm32studio-qspi.bin (installé par la carte depuis la microSD)
# SPLIT=0 : un seul fichier .bin, tout en flash interne (768 Ko : ne contient plus toute l'appli geo)
SPLIT ?= 1
DEFS  = -DSTM32F746xx -DUSE_HAL_DRIVER -DLV_CONF_INCLUDE_SIMPLE -DSTUDIO_FW -DFW_SPLIT=$(SPLIT) -DUSE_HAL_HCD_IN_NAK_AUTO_ACTIVATE_DISABLE=1
LDS   = $(if $(filter 1,$(SPLIT)),src/STM32F746NGHx_SPLIT.ld,src/STM32F746NGHx_FLASH.ld)
INC   = -Isrc -I$(D)/hal/Inc -I$(D)/cmsis_device/Include -I$(D)/cmsis_core/CMSIS/Core/Include \
        -I$(D)/Drivers/BSP/STM32746G-Discovery -I$(D)/lvgl -I$(D)/fatfs/src -I$(D)/lwip/src/include -I$(D)/lwip/system -I$(D)/Drivers/BSP/Components/lan8742 -I$(D)/minimp3 -I$(D)/usbhost/Core/Inc -I$(D)/usbhost/Class/MSC/Inc
CFLAGS = $(CPU) $(DEFS) $(INC) -O2 -g -ffunction-sections -fdata-sections -Wall -std=gnu11 -MMD -MP
# appli geo optimisée en taille : la flash interne est presque pleine
$(BUILD)/src/geo.o $(BUILD)/src/geo_calc.o $(BUILD)/src/geo_sym.o $(BUILD)/src/geo_phy.o $(BUILD)/src/geo_fp.o $(BUILD)/src/geo_blk.o: CFLAGS += -Os
LDFLAGS = $(CPU) -T$(LDS) -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map \
          -specs=nano.specs -specs=nosys.specs -Wl,--print-memory-usage -lm

BSP = $(D)/Drivers/BSP/STM32746G-Discovery
SRC  = $(wildcard src/*.c)
SRC += $(filter-out %_template.c,$(wildcard $(D)/hal/Src/*.c))
SRC += $(BSP)/stm32746g_discovery.c $(BSP)/stm32746g_discovery_lcd.c $(BSP)/stm32746g_discovery_sdram.c \
       $(BSP)/stm32746g_discovery_ts.c $(BSP)/stm32746g_discovery_audio.c $(BSP)/stm32746g_discovery_sd.c
SRC += $(D)/fatfs/src/ff.c $(D)/fatfs/src/option/ccsbcs.c
SRC += $(wildcard $(D)/lwip/src/core/*.c) $(wildcard $(D)/lwip/src/core/ipv4/*.c) $(D)/lwip/src/netif/ethernet.c $(D)/lwip/src/apps/sntp/sntp.c
SRC += $(D)/Drivers/BSP/Components/lan8742/lan8742.c
SRC += $(filter-out %_template.c,$(wildcard $(D)/usbhost/Core/Src/*.c)) $(wildcard $(D)/usbhost/Class/MSC/Src/*.c)
SRC += $(D)/Drivers/BSP/Components/ft5336/ft5336.c $(D)/Drivers/BSP/Components/wm8994/wm8994.c
SRC += $(shell find $(D)/lvgl/src -name '*.c')
ASM  = src/startup_stm32f746xx.s
# page du studio servie par la carte (dernière version trouvée dans ../studio)
STUDIO_HTML ?= $(shell ls -v ../studio/stm32studio-pc*.html 2>/dev/null | tail -1)
SRC += $(BUILD)/studio_html.c

OBJ = $(patsubst %.c,$(BUILD)/%.o,$(SRC)) $(patsubst %.s,$(BUILD)/%.o,$(ASM)) $(BUILD)/qspi_micron.o $(BUILD)/qspi_winbond.o

# pilote QSPI de ST compilé deux fois : Micron N25Q128A (cartes jusqu'à B-02) et Winbond W25Q128J (C-03)
QSPI_SRC = $(BSP)/stm32746g_discovery_qspi.c
QSPI_W = -DUSE_STM32746G_DISCO_REVC03 -DQSPIHandle=QSPIHandleW -DBSP_QSPI_Init=BSPW_QSPI_Init -DBSP_QSPI_DeInit=BSPW_QSPI_DeInit \
  -DBSP_QSPI_Read=BSPW_QSPI_Read -DBSP_QSPI_Write=BSPW_QSPI_Write -DBSP_QSPI_Erase_Block=BSPW_QSPI_Erase_Block \
  -DBSP_QSPI_Erase_Chip=BSPW_QSPI_Erase_Chip -DBSP_QSPI_GetStatus=BSPW_QSPI_GetStatus -DBSP_QSPI_GetInfo=BSPW_QSPI_GetInfo \
  -DBSP_QSPI_EnableMemoryMappedMode=BSPW_QSPI_EnableMemoryMappedMode -DBSP_QSPI_MspInit=BSPW_QSPI_MspInit -DBSP_QSPI_MspDeInit=BSPW_QSPI_MspDeInit
$(BUILD)/qspi_micron.o: $(QSPI_SRC)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/qspi_winbond.o: $(QSPI_SRC)
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) $(QSPI_W) -c $< -o $@

all: $(BUILD)/$(TARGET).bin $(if $(filter 1,$(SPLIT)),$(BUILD)/stm32studio-qspi.bin) $(BUILD)/$(TARGET).hex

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
# édition de liens, puis tools/fw2pack.py écrit l'en-tête (taille + CRC) de la partie QSPI
# dans les deux flashs : les deux fichiers d'un même build se reconnaissent.
$(BUILD)/$(TARGET).elf: $(OBJ) tools/fw2pack.py $(LDS)
	$(CC) $(OBJ) $(LDFLAGS) -o $(BUILD)/raw.elf
	$(if $(filter 1,$(SPLIT)),python3 tools/fw2pack.py $(OBJCOPY) $(BUILD)/raw.elf $@,cp $(BUILD)/raw.elf $@)
	$(SIZE) $@
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary -R .fw2hdr -R .qspi $< $@
$(BUILD)/stm32studio-qspi.bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary -j .fw2hdr -j .qspi $< $@
$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@
clean:
	rm -rf $(BUILD)
.PHONY: all clean
-include $(OBJ:.o=.d)
