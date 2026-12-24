#https://developer.arm.com/open-source/gnu-toolchain/gnu-rm/downloads


mkdir -p build
cd build

arm-none-eabi-g++ -Os -ffunction-sections -Werror -fno-common -mcpu=cortex-m3 -mthumb -msoft-float -fno-exceptions -fno-rtti -fno-threadsafe-statics -Wno-psabi -MD -D DS203 -D _ARM -D STM32F10X_HD -c \
  ../source/main.cpp \
  ../source/MainWnd.cpp \
  ../source/OscWeb.cpp \
  ../source/ToolBar.cpp \
  ../source/Shapes.cpp \
  ../source/Settings.cpp \
  ../source/SettingsStore.cpp \
  ../source/Oscilloscope/Controls/GraphOsc.cpp \
  ../source/Oscilloscope/Core/CoreOscilloscope.cpp \
  ../source/Oscilloscope/Core/FpgaBus.cpp \
  ../source/Oscilloscope/Core/Roll.cpp \
  ../source/Oscilloscope/Controls/Phosphor.cpp \
  ../source/Oscilloscope/Core/AutoSet.cpp \
  ../source/Oscilloscope/Meas/MeasCore.cpp \
  ../source/Oscilloscope/Meas/MenuMeas.cpp \
  ../source/Oscilloscope/Tools/MenuTools.cpp \
  ../source/Oscilloscope/Tools/Fft.cpp \
  ../source/Oscilloscope/Math/MathCh.cpp \
  ../source/Oscilloscope/Math/MenuMath.cpp \
  ../source/Oscilloscope/Mask/Mask.cpp \
  ../source/Oscilloscope/Mask/MenuMask.cpp \
  ../source/Oscilloscope/Disp/MenuDisp.cpp \
  ../source/Oscilloscope/Input/MenuInput.cpp \
  ../source/Oscilloscope/Marker/MenuMarker.cpp \
  ../source/Oscilloscope/Decode/DecoderCore.cpp \
  ../source/Oscilloscope/Decode/MenuDecode.cpp \
  ../source/Oscilloscope/Decode/DecodeBand.cpp \
  ../source/Oscilloscope/Decode/HwCounter.cpp \
  ../source/Oscilloscope/Decode/FpgaCounter.cpp \
  ../source/Oscilloscope/Decode/QuadCounter.cpp \
  ../source/Generator/Core/CoreGenerator.cpp \
  ../source/Generator/Edit/MenuGenEdit.cpp \
  ../source/Generator/Main/MenuGenMain.cpp \
  ../source/Generator/Modulation/MenuGenModulation.cpp \
  ../source/Generator/Pid/CorePid.cpp \
  ../source/Generator/Pid/MenuPid.cpp \
  ../source/Framework/MyUtils.cpp \
  ../source/Framework/Lcd.cpp \
  ../../../os_host/source/framework/Wnd.cpp \
  ../../../os_host/source/framework/Utils.cpp \
  ../../../os_host/source/framework/Serialize.cpp \
  ../../../os_host/source/gui/Controls.cpp \
  ../source/Framework/Sampler.cpp \
  -I../../../os_library/include/ \
  -I../source/ || exit 1

# unused functions are left out: the flash region (144 KB) is nearly full
arm-none-eabi-gcc -Os -Wl,--gc-sections -fPIC -mcpu=cortex-m3 -mthumb -o output.elf -nostartfiles -T ../source/app_ds203.lds \
  ./main.o \
  ./MainWnd.o \
  ./OscWeb.o \
  ./ToolBar.o \
  ./Wnd.o \
  ./Utils.o \
  ./Shapes.o \
  ./GraphOsc.o ./CoreOscilloscope.o ./FpgaBus.o ./Roll.o ./Phosphor.o ./AutoSet.o ./MeasCore.o ./MenuMeas.o ./MenuTools.o ./Fft.o ./MathCh.o ./MenuMath.o ./Mask.o ./MenuMask.o ./MenuDisp.o ./MenuInput.o \
  ./MenuMarker.o \
  ./DecoderCore.o ./MenuDecode.o ./DecodeBand.o ./HwCounter.o ./FpgaCounter.o ./QuadCounter.o \
  ./CoreGenerator.o ./MenuGenEdit.o ./MenuGenMain.o ./MenuGenModulation.o ./CorePid.o ./MenuPid.o ./MyUtils.o ./Lcd.o \
  ./Sampler.o ./Settings.o ./SettingsStore.o ./Controls.o ./Serialize.o \
  -lbios_ds203 -L../../../os_library/build -lm || exit 1

arm-none-eabi-objdump -d -S output.elf > output.asm
arm-none-eabi-readelf -all output.elf > output.txt

find . -type f -name '*.o' -delete
find . -type f -name '*.d' -delete

../../../../tools/elfstrip/elfstrip output.elf miniosc.elf

nm --print-size --size-sort -gC output.elf | grep " B " > symbols_ram.txt
nm --print-size --size-sort -gC output.elf | grep " T " > symbols_rom.txt
nm --print-size --size-sort -gC output.elf > symbols_all.txt
#cat symbols_all.txt | grep _address
#objdump -s -j .dynamic output.elf
