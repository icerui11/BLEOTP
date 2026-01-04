# OTP Verifier (TOTP)

This sample decodes a configured Base32 secret and prints/verifies the current
6‑digit TOTP code every second with a ±1 step validation window.

## Build and Run with Docker (native 64‑bit)

Use Zephyr's official build image and the modern native simulator
(`native_sim/native/64`). Run these from your Zephyr workspace root (the
directory that contains both `zephyr/` and `modules/`). These commands inject a
Base32 secret at configure time so the verifier checks the same TOTP code as your
generator.

1) Pull the build image

```bash
docker pull ghcr.io/zephyrproject-rtos/zephyr-build:latest
```

2) Build and run with your Base32 secret (west)

Run from top zephyr directory (the one containing: bootloader         build-otp-verifier modules            tools              zephyr)

Pick a Base32 string (no padding). Example: `JBSWY3DPEHPK3PXP`.

```bash
SECRET_BASE32=JBSWY3DPEHPK3PXP

docker run --rm \
  -e SECRET_BASE32="$SECRET_BASE32" \
  -v "$PWD":/workdir \
  -w /workdir \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  sh -c "cd /workdir/zephyr &&  west build --p -b native_sim/native/64 -d build-otp-verifier /workdir/zephyr/samples/basic/otp/verifier -- -DAPP_OTP_BASE32_SECRET=\"$SECRET_BASE32\" | cat"
```


<!-- bash -lc "set -e; west build --pristine auto -b native_sim/native/64 -d build-otp-verifier zephyr/samples/basic/otp/verifier -- -Dcpp.extra_defs=OTP_BASE32_SECRET=\"$SECRET_BASE32\"; west build -d  -->
  


3) Run the binary manually (alternative to `-t run`)

```bash
docker run --rm \
  -v "$PWD":/workdir \
  ghcr.io/zephyrproject-rtos/zephyr-build:latest \
  /workdir/zephyr/build-otp-verifier/zephyr/zephyr.exe
```

When using the same Base32 secret as the generator, the verifier prints lines like:

```
OTP Verifier (TOTP)
Base32 Secret: JBSWY3DPEHPK3PXP
Code 123456 -> ACCEPT (valid 30s)
```

## Notes
- If your Zephyr setup uses `native_posix`/`native_posix_64`, adjust
  `-DBOARD=...` accordingly.
- The container uses the host clock, so the code window stays aligned with the generator.
