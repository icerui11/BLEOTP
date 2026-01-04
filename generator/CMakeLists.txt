# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(otp_generator)

# Ensure the app dir is on the include path (for mbedtls_config.h)
zephyr_include_directories(.)

# String value
set(APP_TAG "" CACHE STRING "App tag (string)")

# Optional: allow passing a Base32 secret from CMake cache
# Usage example: west build ... -- -DAPP_OTP_BASE32_SECRET=YOURBASE32
if(DEFINED APP_OTP_BASE32_SECRET AND NOT APP_OTP_BASE32_SECRET STREQUAL "")
  # Quote as C string literal
  zephyr_compile_definitions(OTP_BASE32_SECRET=\"${APP_OTP_BASE32_SECRET}\")
endif()

# Explicitly link against mbedTLS
zephyr_link_libraries(mbedTLS)

target_sources(app PRIVATE src/main.c)
