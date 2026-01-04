# OTP Generator (TOTP)

This sample generates a random Base32 TOTP secret using `sys_csrand_get` and prints
rolling 6‑digit TOTP codes every second (30‑second step). The Base32 string omits
padding for convenience.

Supported targets include `native_posix` and TI CC2652 LaunchPad.

## Build and Run with Docker (native 64‑bit)

Use Zephyr's official build image and the modern native simulator (`native_sim/native/64`).
Run these from your Zephyr workspace root (the directory that contains both
`zephyr/` and `modules/`). Build artifacts go to a separate directory.

1) Pull the build image

```bash
docker pull ghcr.io/zephyrproject-rtos/zephyr-build:latest
```

2) Build and run (west, native_sim 64‑bit)


Run from top zephyr directory (the one containing: bootloader         build-otp-verifier modules            tools              zephyr)

```bash
SECRET_BASE32=JBSWY3DPEHPK3PXP

docker run --rm \
  -e SECRET_BASE32="$SECRET_BASE32" \
  -v "$PWD":/workdir \
  -w /workdir \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  sh -c "cd /workdir/zephyr && west build -p -b native_sim/native/64 -d build-otp-generator /workdir/zephyr/samples/basic/otp/generator -- -DAPP_OTP_BASE32_SECRET=\"$SECRET_BASE32\" | cat"
```

3) Run the binary manually (alternative to `-t run`)

```bash
docker run --rm \
  -v "$PWD":/workdir \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  /workdir/zephyr/build-otp-generator/zephyr/zephyr.exe
```

You should see output like:

```
OTP Generator (TOTP)
Secret (Base32, no padding): <base32>
TOTP 123456 (valid 30s)
```

### Optional: Use a Fixed Base32 Secret

You can build the generator with a constant Base32 secret (no padding) by
defining `OTP_BASE32_SECRET` at configure time. This makes it easy to match the
verifier.

```bash
SECRET_BASE32=ABSWY3DPEHPK3PXP

docker run --rm \
  -e SECRET_BASE32="$SECRET_BASE32" \
  -v "$PWD":/work \
  -w /work \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  bash -lc "set -e; west build --pristine auto -b native_sim/native/64 -d build-otp-generator zephyr/samples/basic/otp/generator -- -DAPP_OTP_BASE32_SECRET=\"$SECRET_BASE32\"; west build -d build-otp-generator -t run"
```

SECRET_BASE32=ABSWY3DPEHPK3PXP

docker run --rm \
  -e SECRET_BASE32="$SECRET_BASE32" \
  -v "$PWD":/workdir \
  -w /workdir \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  sh -c "cd /workdir/zephyr && west build -p -b native_sim/native/64 -d build-otp-verifier /workdir/zephyr/samples/basic/otp/generator | cat"

When `OTP_BASE32_SECRET` is set, the app decodes and uses it; otherwise it
generates a new random secret and prints it.

## Notes
- If your environment still uses the legacy `native_posix_64`, select an older
  Zephyr release where that board exists; otherwise prefer `native_sim/native/64`.
- The container uses the host clock, so TOTP timing aligns with other local processes.
