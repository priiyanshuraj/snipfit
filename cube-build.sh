#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Build ST's upstream Nucleo GPIO example with GCC, HAL and CMSIS.
set -euo pipefail
cube=$(realpath "$1")
opt=$2
output=$3
prj="$cube/Projects/STM32F401RE-Nucleo/Examples/GPIO/GPIO_IOToggle"
cmsis="$cube/Drivers/CMSIS"
hal="$cube/Drivers/STM32F4xx_HAL_Driver"
bsp="$cube/Drivers/BSP/STM32F4xx-Nucleo"
mkdir -p "$output"
ld=$(find "$prj" -type f -iname '*.ld' | head -1)
startup=$(find "$cmsis/Device/ST/STM32F4xx" -iname startup_stm32f401xe.s | grep -i '/gcc/' | head -1)
test -s "$ld" && test -s "$startup"
common=(-mcpu=cortex-m4 -mthumb -mfloat-abi=soft "$opt" -ffunction-sections -fdata-sections -DSTM32F401xE -DUSE_HAL_DRIVER -I"$prj/Inc" -I"$cmsis/Include" -I"$cmsis/Device/ST/STM32F4xx/Include" -I"$hal/Inc" -I"$bsp")
sources=("$prj"/Src/*.c "$startup" "$bsp/stm32f4xx_nucleo.c")
for name in hal hal_cortex hal_dma hal_flash hal_flash_ex hal_gpio hal_pwr hal_pwr_ex hal_rcc hal_rcc_ex hal_uart; do
  sources+=("$hal/Src/stm32f4xx_$name.c")
done
arm-none-eabi-gcc "${common[@]}" "${sources[@]}" -T"$ld" --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections,-Map="$output/board.map" -o "$output/board.elf"
arm-none-eabi-objcopy -O binary "$output/board.elf" "$output/board.bin"
