PROJECT_NAME=bootloader

# Target
MCU=atmega328p
# Settings
FREQ=16000000UL
BAUD=9600
# Compilation flags
FLAGS=-Os -flto -Wall -std=c11 -Wl,-section-start=.text=0x7800 -DF_CPU=${FREQ} -DBAUD=${BAUD}
# Project layout 
BUILD_DIR=_build/
SRC_DIR=src/
# Toolchain
CC=avr-gcc
SIZE=avr-size
AVRDUDE=avrdude

all: build show_output_info

burn: build show_output_info flush

build:
	mkdir -p ${BUILD_DIR}

	${CC} -mmcu=${MCU} ${FLAGS} main.c \
		 -o ${BUILD_DIR}/${PROJECT_NAME}.elf

flush:
	${AVRDUDE} -c usbasp -p ${MCU} -U flash:w:_build/${PROJECT_NAME}.elf:e

format:
	clang-format -i *.c

show_output_info:
	${SIZE} ${BUILD_DIR}/${PROJECT_NAME}.elf

clean:
	rm -rf ${BUILD_DIR}

