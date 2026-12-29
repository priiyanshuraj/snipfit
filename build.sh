#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
case "$SNIP_BOARD" in
  mini) prefix=; target="-m32" ;;
  plus) prefix=; target="-m64" ;;
  m4) prefix=arm-none-eabi-; target="-mcpu=cortex-m4 -mthumb" ;;
  *) exit 2 ;;
esac
cxx="$prefix"g++
flags="$target -std=c++17 -Os -ffunction-sections -fdata-sections -ffreestanding -fno-pie -fno-exceptions -fno-rtti -fno-unwind-tables -fno-asynchronous-unwind-tables"
"$cxx" $flags -c demo.cpp -o demo.o
"$cxx" $flags -c lookup.cpp -o lookup.o
"$prefix"ar rcs liblookup.a lookup.o
"$cxx" $target -nostdlib -static -Wl,--gc-sections,--build-id=none,-Map=demo.map,--cref,-T,demo.ld demo.o liblookup.a -o demo.elf
"$prefix"objcopy -O binary demo.elf demo.bin
