#!/bin/sh
# Télécharge les sources ST pour la STM32F4DISCOVERY dans deps/ (HAL, CMSIS, USB Device).
set -e
mkdir -p deps && cd deps
# c <dépôt> <dossier> <commit ou tag>
c(){
  [ -d "$2/.git" ] && return 0
  mkdir -p "$2" && ( cd "$2" && git init -q && git remote add origin "https://github.com/$1" \
    && git fetch -q --depth 1 origin "$3" && git checkout -q FETCH_HEAD )
}
c STMicroelectronics/stm32f4xx_hal_driver hal          v1.8.3
c STMicroelectronics/cmsis_device_f4      cmsis_device v2.6.10
c STMicroelectronics/cmsis_core           cmsis_core   1f0cb46299afcb71934d25ce1763915d407c2a5b
c STMicroelectronics/stm32_mw_usb_device  usbdev       v2.11.3
echo "deps OK"
