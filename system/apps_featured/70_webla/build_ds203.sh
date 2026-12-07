#!/bin/bash
# webla.elf: logic analyzer and digital generator of the DS203 for the web
# page web/ (LA104 OS). The USB stack and the RPC of 69_webusbosc v3, the
# FPGA access of 66_logic.
set -e
cd "$(dirname "$0")"
mkdir -p build
cd build
W=../../69_webusbosc/source/v3

arm-none-eabi-gcc -Os -Wall -fno-common -mcpu=cortex-m3 -mthumb -msoft-float -fno-exceptions -ffunction-sections -fdata-sections \
  -DSTM32F1 -DDS203 -MD -D _ARM -D STM32F10X_HD -DWEBUSB_URL='"localhost:8204/"' -DWEBUSB_PRODUCT='"DS203 Logic Analyzer"' -c \
  -I../../../os_library/include/ \
  $W/webusb/webusb.c $W/webusb/opencm3.c
arm-none-eabi-g++ -Os -Wall -Werror -fno-common -mcpu=cortex-m3 -mthumb -msoft-float -fno-exceptions -fno-rtti \
  -fno-threadsafe-statics -fno-use-cxa-atexit -Wno-psabi -Wno-parentheses -Wno-unused-variable -Wno-unused-function -ffunction-sections -fdata-sections \
  -DSTM32F1 -DDS203 -MD -D _ARM -D STM32F10X_HD -c \
  -I../../../os_library/include/ \
  ../source/main.cpp ../../../apps_ds213/66_logic/source/fpga.cpp

arm-none-eabi-gcc -mcpu=cortex-m3 -mthumb -o output.elf -nostartfiles -Wl,--gc-sections -T ../source/app.lds \
  ./main.o ./fpga.o ./webusb.o ./opencm3.o -lbios_ds203 -lnosys -L../../../os_library/build

arm-none-eabi-objdump -d -S output.elf > output.asm
arm-none-eabi-size output.elf
arm-none-eabi-nm --print-size --size-sort -C output.elf | tail -8

find . -type f -name '*.o' -delete
find . -type f -name '*.d' -delete

../../../../tools/elfstrip/elfstrip output.elf webla.elf
