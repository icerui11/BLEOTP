/* SPDX-License-Identifier: Apache-2.0 */
#ifndef MBEDTLS_CONFIG_H_
#define MBEDTLS_CONFIG_H_

/* Minimal mbedTLS config to support HMAC-SHA1 via mbedtls_md API */

#define MBEDTLS_PLATFORM_C
#define MBEDTLS_MD_C
#define MBEDTLS_SHA1_C

/* Optional, but safe */
#define MBEDTLS_HAVE_TIME

#include "mbedtls/check_config.h"

#endif /* MBEDTLS_CONFIG_H_ */
