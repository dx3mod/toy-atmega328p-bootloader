PROJECT_NAME=bootloader

# Target
MCU=atmega328p
# Compilation flags
FLAGS=-Os -flto -Wall -std=c11 -Wl,-section-start=.text=0x7800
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

show_output_info:
	${SIZE} ${BUILD_DIR}/${PROJECT_NAME}.elf

clean:
	rm -rf ${BUILD_DIR}

