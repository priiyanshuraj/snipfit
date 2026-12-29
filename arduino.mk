# SPDX-License-Identifier: Apache-2.0
# Match the Uno AVR size build. Compile only the board sources used by the sketches.
CORE = core/cores/arduino
FLAGS = -mmcu=atmega328p -Os -flto -ffunction-sections -fdata-sections
CPP = -DF_CPU=16000000UL -DARDUINO=10819 -DARDUINO_ARCH_AVR -DARDUINO_AVR_UNO -I$(CORE) -Icore/variants/standard -Icore/libraries/SPI/src -Icore/libraries/Wire/src -Icore/libraries/Wire/src/utility -Ifirmata -Iservo/src
LIBS := $(if $(wildcard firmata/Firmata.h),core/libraries/Wire/src/*.cpp core/libraries/Wire/src/utility/*.c firmata/*.cpp servo/src/avr/*.cpp,core/libraries/SPI/src/*.cpp)
SOURCES := $(wildcard $(CORE)/*.c $(CORE)/*.cpp $(LIBS)) sketch.cpp
OBJECTS := $(addsuffix .o,$(SOURCES))
all: app.elf
app.elf: $(OBJECTS)
	avr-gcc $(FLAGS) -Wl,--gc-sections -o $@ $^ -lm
%.cpp.o: %.cpp
	avr-gcc $(FLAGS) $(CPP) -std=gnu++11 -fno-exceptions -fno-threadsafe-statics -fpermissive -c $< -o $@
%.c.o: %.c
	avr-gcc $(FLAGS) $(CPP) -std=gnu11 -fno-fat-lto-objects -c $< -o $@
