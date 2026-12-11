.DEFAULT_GOAL := build

PIO ?= $(if $(shell command -v uvx 2>/dev/null),uvx --python 3.12 --from platformio==6.2.0 pio,pio)
PIO_ENV ?= esp32-s3-devkitc-1-n16r8
PORT ?=
CMAKE ?= cmake
CTEST ?= ctest
CMAKE_ARGS ?=
TEST_BUILD_DIR ?= .pio/host-tests

ifeq ($(shell uname -s),Darwin)
SDKROOT ?= $(shell xcrun --sdk macosx --show-sdk-path 2>/dev/null)
HOST_SDK_ARG := $(if $(strip $(SDKROOT)),-DCMAKE_OSX_SYSROOT="$(SDKROOT)")
endif

.PHONY: build upload monitor devices menuconfig clean test check help

build:
	$(PIO) run -e "$(PIO_ENV)"

upload:
	$(PIO) run -e "$(PIO_ENV)" -t upload $(if $(strip $(PORT)),--upload-port "$(PORT)")

monitor:
	$(PIO) device monitor -e "$(PIO_ENV)" $(if $(strip $(PORT)),--port "$(PORT)")

devices:
	$(PIO) device list

menuconfig:
	$(PIO) run -e "$(PIO_ENV)" -t menuconfig

clean:
	$(PIO) run -e "$(PIO_ENV)" -t clean

test:
	$(CMAKE) -S tests -B "$(TEST_BUILD_DIR)" -DCMAKE_BUILD_TYPE=Release $(HOST_SDK_ARG) $(CMAKE_ARGS)
	$(CMAKE) --build "$(TEST_BUILD_DIR)" --config Release
	cd "$(TEST_BUILD_DIR)" && $(CTEST) -C Release --output-on-failure

check: build test

help:
	@printf '%s\n' \
		'make                     Build firmware (same as make build)' \
		'make check               Build firmware and run host tests' \
		'make test                Run GB and GBA host tests' \
		'make upload [PORT=...]   Build and flash the board' \
		'make monitor [PORT=...]  Open the serial monitor' \
		'make devices             List serial devices' \
		'make menuconfig          Open ESP-IDF configuration' \
		'make clean               Clean firmware build artifacts' \
		'' \
		'Overrides: PIO, PIO_ENV, PORT, CMAKE, CTEST, CMAKE_ARGS, TEST_BUILD_DIR'
