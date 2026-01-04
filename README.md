# zephyr-ble-otp

This repository contains Zephyr RTOS applications for a Time-based One-Time Password (TOTP) system, consisting of a Generator (Peripheral) and a Verifier (Central).

## Repository Structure

```
zephyr-ble-otp/
├── Makefile            # Root build orchestration
├── otp-app/            # Application Source Code
│   ├── generator/      # OTP Generator (Peripheral) Firmware
│   └── verifier/       # OTP Verifier (Central) Firmware
├── zephyr/             # Zephyr RTOS Core (Submodule)
├── modules/            # Zephyr Modules (Managed by west)
└── tools/              # Zephyr Tools (Managed by west)
```

**Note:** `modules/`, `tools/`, and `bootloader/` are excluded from git. They are managed by the `west` meta-tool.

## Prerequisites

1.  **Docker:** Used for the build environment (compilation).
2.  **nrfutil:** Used for flashing and recovering devices (host side).
    *   Download: [Nordic Semiconductor](https://www.nordicsemi.com/Products/Development-tools/nrf-util)

## Getting Started

1.  **Clone the repository:**
    ```bash
    git clone https://github.com/<your-username>/zephyr-ble-otp.git
    cd zephyr-ble-otp
    ```

2.  **Initialize the Workspace:**
    This command runs `west update` inside the Docker container to download all necessary Zephyr modules and tools.
    ```bash
    make init
    ```

## Usage

You can perform all operations from the root directory using the `Makefile`.

### Building
Builds are performed inside a standard Zephyr Docker container (`zephyrprojectrtos/zephyr-build:latest`).

*   **Build Generator:**
    ```bash
    make build-gen
    ```
*   **Build Verifier:**
    ```bash
    make build-ver
    ```

### Flashing
Flashing is performed on your host machine using `nrfutil`. Ensure your nRF52840 DK is connected via USB.

*   **Flash Generator:**
    ```bash
    make flash-gen
    ```
*   **Flash Verifier:**
    ```bash
    make flash-ver
    ```

### Troubleshooting

*   **Device Locked / Flashing Failed:**
    If you see errors about "readback protection" or "access port protected", the device needs to be recovered.
    ```bash
    make recover
    ```

*   **Clean Build:**
    To remove build artifacts:
    ```bash
    make clean
    ```
