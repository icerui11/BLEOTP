# Root Makefile for OTP Zephyr Apps

BOARD ?= nrf52840dk/nrf52840
DOCKER_IMG := zephyrprojectrtos/zephyr-build:latest

# Host paths
REPO_ROOT := $(shell git rev-parse --show-toplevel)

# Container paths
WORK_DIR := /workdir
GEN_PATH := otp-app/generator
VER_PATH := otp-app/verifier

.PHONY: help init build-gen build-ver flash-gen flash-ver recover clean

help:
	@echo "Zephyr OTP Apps Manager"
	@echo "======================="
	@echo "Targets:"
	@echo "  make init          Initialize workspace (downloads modules/tools via west)"
	@echo "  make build-gen     Build the Generator application"
	@echo "  make build-ver     Build the Verifier application"
	@echo "  make flash-gen     Flash the Generator to the device"
	@echo "  make flash-ver     Flash the Verifier to the device"
	@echo "  make recover       Unlock/Recover a device (disable AP-Protect)"
	@echo "  make clean         Remove all build artifacts"
	@echo ""
	@echo "Options:"
	@echo "  BOARD=$(BOARD) (Default)"

# Initialize: Runs 'west update' inside Docker to fetch dependencies
init:
	@echo "Initializing workspace dependencies..."
	docker run --rm \
		-v "$(REPO_ROOT):$(WORK_DIR)" \
		-w $(WORK_DIR) \
		$(DOCKER_IMG) \
		west update

# Build Generator
build-gen:
	@echo "Building Generator for $(BOARD)..."
	docker run --rm \
		-v "$(REPO_ROOT):$(WORK_DIR)" \
		-w $(WORK_DIR)/$(GEN_PATH) \
		-e ZEPHYR_BASE=$(WORK_DIR)/zephyr \
		$(DOCKER_IMG) \
		west build -p auto -b $(BOARD) .

# Build Verifier
build-ver:
	@echo "Building Verifier for $(BOARD)..."
	docker run --rm \
		-v "$(REPO_ROOT):$(WORK_DIR)" \
		-w $(WORK_DIR)/$(VER_PATH) \
		-e ZEPHYR_BASE=$(WORK_DIR)/zephyr \
		$(DOCKER_IMG) \
		west build -p auto -b $(BOARD) .

# Flash Generator (Host side)
flash-gen:
	@echo "Flashing Generator..."
	nrfutil device program --firmware $(GEN_PATH)/build/zephyr/zephyr.hex --options chip_erase_mode=ERASE_RANGES_TOUCHED_BY_FIRMWARE,verify=VERIFY_READ,reset=RESET_SYSTEM

# Flash Verifier (Host side)
flash-ver:
	@echo "Flashing Verifier..."
	nrfutil device program --firmware $(VER_PATH)/build/zephyr/zephyr.hex --options chip_erase_mode=ERASE_RANGES_TOUCHED_BY_FIRMWARE,verify=VERIFY_READ,reset=RESET_SYSTEM

# Recover Device (Host side)
recover:
	@echo "Recovering device..."
	nrfutil device recover

# Clean
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(GEN_PATH)/build $(VER_PATH)/build
