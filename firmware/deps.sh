#!/bin/sh
# Télécharge les sources ST + LVGL dans deps/ (utilisé en local et par GitHub Actions).
# Versions figées sur celles de STM32CubeF7 (le BSP F746G-Discovery v1 n'est pas compatible
# avec les dernières versions des composants).
set -e
mkdir -p deps && cd deps
# c <dépôt> <dossier> <commit ou tag>
c(){
  [ -d "$2/.git" ] && return 0
  mkdir -p "$2" && ( cd "$2" && git init -q && git remote add origin "https://github.com/$1" \
    && git fetch -q --depth 1 origin "$3" && git checkout -q FETCH_HEAD )
}
c STMicroelectronics/stm32f7xx_hal_driver hal                              e87904585ac637409e7697a1992d3ff7a7c13586
c STMicroelectronics/cmsis_device_f7      cmsis_device                     52e4aad017cd5daa760cb5803f96dfa77a0d6d85
c STMicroelectronics/cmsis_core           cmsis_core                       1f0cb46299afcb71934d25ce1763915d407c2a5b
c STMicroelectronics/32f746gdiscovery-bsp Drivers/BSP/STM32746G-Discovery  b639a332a6cbe6884b3d8701d8ca90595c512388
c STMicroelectronics/stm32-bsp-common     Drivers/BSP/Components/Common    1e18c5afdf1f5971a35c8e2f88b6a21e5568ed92
c STMicroelectronics/stm32-ft5336         Drivers/BSP/Components/ft5336    8edacf0e2195deceec0c1644ebaadc05fea62b93
c STMicroelectronics/stm32-rk043fn48h     Drivers/BSP/Components/rk043fn48h 448cfae87110a37df9e490c48f3e21d12196b5c9
c STMicroelectronics/stm32-n25q128a       Drivers/BSP/Components/n25q128a  f32cd948ad5581a352be1fb61658c5582842e92c
c STMicroelectronics/stm32-w25q128j       Drivers/BSP/Components/w25q128j  e58420b762161b8baa26d7bc1406ad4a79e9375b
c STMicroelectronics/stm32-wm8994         Drivers/BSP/Components/wm8994    1397ade55a3086351c94ffa357024df833a94635
c STMicroelectronics/stm32_mw_fatfs      fatfs                            a88a1840c045c38d9c4131350a74c2356064a092
c STMicroelectronics/stm32-mw-lwip         lwip                             a2e5da492b892682577f1fa95557f324375982eb
c STMicroelectronics/stm32-lan8742        Drivers/BSP/Components/lan8742   9f365d062b3cfae33859acd50e5df932e815b76a
c STMicroelectronics/stm32_mw_usb_host  usbhost                          d013fac0f8b97e8316a79ef946a7dbab4ef4431d
c lieff/minimp3                            minimp3                          48e3a085f0e1a99446b34614e1e7f17f09dc2e82
c lvgl/lvgl                               lvgl                             v9.2.2
if [ ! -d Utilities/Fonts ]; then
  git clone -q --depth 1 --filter=blob:none --sparse https://github.com/STMicroelectronics/STM32CubeF7 cubeutil
  (cd cubeutil && git sparse-checkout set Utilities/Fonts)
  mv cubeutil/Utilities Utilities && rm -rf cubeutil
fi
echo "deps OK"
