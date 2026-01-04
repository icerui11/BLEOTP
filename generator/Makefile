# Makefile for OTP Generator
BOARD ?= nrf52840dk/nrf52840
BUILD_DIR ?= build

# Docker Config
DOCKER_IMG := zephyrprojectrtos/zephyr-build:latest
# Mount the entire zephyr-apps repo to preserve relative paths to the zephyr submodule
REPO_ROOT := $(shell git rev-parse --show-toplevel)
WORK_DIR := /workdir

.PHONY: all build clean flash

all: build

build:
	@echo "Building Generator for $(BOARD)..."
	docker run --rm \
		-v "$(REPO_ROOT):$(WORK_DIR)" \
		-w $(WORK_DIR)/generator \
		-e ZEPHYR_BASE=$(WORK_DIR)/zephyr \
		$(DOCKER_IMG) \
		/bin/bash -c "cmake -B $(BUILD_DIR) -GNinja -DBOARD=$(BOARD) . && ninja -C $(BUILD_DIR)"

clean:
	rm -rf $(BUILD_DIR)

flash:
	nrfutil device program --firmware $(BUILD_DIR)/zephyr/zephyr.hex --options chip_erase_mode=ERASE_RANGES_TOUCHED_BY_FIRMWARE,verify=VERIFY_READ,reset=RESET_SYSTEM

flask: flash
