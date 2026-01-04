/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#include <zephyr/random/random.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>

#include <string.h>
#include <stdint.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>

#include <mbedtls/md.h>

#define TOTP_TIME_STEP_SECONDS 15
#define DEFAULT_DIGITS 6

/* Secret: 24Q7ECWRHG6V524FLBBO63P4YHNT77IU */
#define OTP_BASE32_SECRET "24Q7ECWRHG6V524FLBBO63P4YHNT77IU"
#define SECRET_BYTE_LEN 20

/* 128-bit UUIDs (Little Endian for Zephyr macros) */
/* Service: c0de0001-5bda-4f66-b1f0-94d0e4f2a0c8 */
#define BT_UUID_OTP_SERVICE_VAL \
	BT_UUID_128_ENCODE(0xc0de0001, 0x5bda, 0x4f66, 0xb1f0, 0x94d0e4f2a0c8)

/* TX (Notify): c0de0002-5bda-4f66-b1f0-94d0e4f2a0c8 */
#define BT_UUID_OTP_TX_VAL \
	BT_UUID_128_ENCODE(0xc0de0002, 0x5bda, 0x4f66, 0xb1f0, 0x94d0e4f2a0c8)

/* RX (Write): c0de0003-5bda-4f66-b1f0-94d0e4f2a0c8 */
#define BT_UUID_OTP_RX_VAL \
	BT_UUID_128_ENCODE(0xc0de0003, 0x5bda, 0x4f66, 0xb1f0, 0x94d0e4f2a0c8)

static struct bt_uuid_128 otp_svc_uuid = BT_UUID_INIT_128(BT_UUID_OTP_SERVICE_VAL);
static struct bt_uuid_128 otp_tx_uuid = BT_UUID_INIT_128(BT_UUID_OTP_TX_VAL);
static struct bt_uuid_128 otp_rx_uuid = BT_UUID_INIT_128(BT_UUID_OTP_RX_VAL);

static uint8_t secret_buf[SECRET_BYTE_LEN];
static int64_t time_offset_sec = 0;
static bool time_synced = false;

static struct bt_conn *current_conn;
static bool notify_enabled;

static int base32_value(char c)
{
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= '2' && c <= '7') {
        return 26 + (c - '2');
    }
    return -1;
}

static size_t base32_decode(const char *in, uint8_t *out, size_t out_max)
{
    uint32_t buffer = 0;
    int bits_left = 0;
    size_t out_index = 0;

    for (size_t i = 0; in[i] != '\0'; i++) {
        char c = toupper((unsigned char)in[i]);
        if (c == '=' || c == ' ' || c == '\n' || c == '\r') {
            continue;
        }
        int v = base32_value(c);
        if (v < 0) {
            continue;
        }
        buffer = (buffer << 5) | (uint32_t)v;
        bits_left += 5;
        if (bits_left >= 8) {
            bits_left -= 8;
            if (out_index < out_max) {
                out[out_index++] = (uint8_t)((buffer >> bits_left) & 0xFF);
            }
        }
    }
    return out_index;
}

static int compute_hmac_sha1(const uint8_t *key, size_t key_len,
                       const uint8_t *msg, size_t msg_len,
                       uint8_t *out20)
{
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (info == NULL) {
        return -1;
    }
    int rc = mbedtls_md_hmac(info, key, key_len, msg, msg_len, out20);
    return rc == 0 ? 0 : -1;
}

static uint32_t dynamic_truncate(const uint8_t hmac[20])
{
	uint8_t offset = hmac[19] & 0x0F;
	uint32_t bin_code = ((hmac[offset] & 0x7F) << 24) |
			     (hmac[offset + 1] << 16) |
			     (hmac[offset + 2] << 8) |
			     (hmac[offset + 3]);
	return bin_code;
}

static uint32_t totp_generate(const uint8_t *secret, size_t secret_len,
			       uint64_t unix_time_seconds, uint32_t time_step,
			       uint32_t digits)
{
	uint64_t counter = unix_time_seconds / time_step;
	uint8_t msg[8];
	for (int i = 7; i >= 0; i--) {
		msg[i] = counter & 0xFF;
		counter >>= 8;
	}

	uint8_t hmac[20];
	if (compute_hmac_sha1(secret, secret_len, msg, sizeof(msg), hmac) != 0) {
		return 0;
	}

	uint32_t bin = dynamic_truncate(hmac);
	uint32_t mod = 1;
	for (uint32_t i = 0; i < digits; i++) {
		mod *= 10U;
	}
	return bin % mod;
}

/* Bluetooth Callbacks */

static void ccc_cfg_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	notify_enabled = (value == BT_GATT_CCC_NOTIFY);
}

static ssize_t write_rx(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			const void *buf, uint16_t len, uint16_t offset,
			uint8_t flags)
{
	char data[32];
	if (len >= sizeof(data)) {
		len = sizeof(data) - 1;
	}
	memcpy(data, buf, len);
	data[len] = '\0';

	printk("RX received: %s\n", data);

	/* Javascript sends a string number. It might be ms or s. */
    long long val = strtoll(data, NULL, 10);
    if (val > 0) {
        if (val > 1000000000000LL) {
            val /= 1000; /* Convert ms to s */
        }
        
        int64_t uptime = k_uptime_get() / 1000;
        time_offset_sec = val - uptime;
        time_synced = true;
        printk("Time synced. Offset: %lld, Current Unix: %lld\n", time_offset_sec, val);
    }

	return len;
}

BT_GATT_SERVICE_DEFINE(otp_svc,
	BT_GATT_PRIMARY_SERVICE(&otp_svc_uuid),
	BT_GATT_CHARACTERISTIC(&otp_tx_uuid.uuid,
			       BT_GATT_CHRC_NOTIFY | BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ, NULL, NULL, NULL),
	BT_GATT_CCC(ccc_cfg_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
	BT_GATT_CHARACTERISTIC(&otp_rx_uuid.uuid,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE, NULL, write_rx, NULL),
);

static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, "Espruino-TOTP", 13), 
};

static const struct bt_data sd[] = {
    BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_OTP_SERVICE_VAL),
};

static void connected(struct bt_conn *conn, uint8_t err)
{
	if (err) {
		printk("Connection failed (err 0x%02x)\n", err);
	} else {
		printk("Connected\n");
		current_conn = bt_conn_ref(conn);
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	printk("Disconnected (reason 0x%02x)\n", reason);
	if (current_conn) {
		bt_conn_unref(current_conn);
		current_conn = NULL;
	}
	notify_enabled = false;
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};

int main(void)
{
    printk("Zephyr OTP Generator (Espruino-compatible)\n");

    /* Decode secret */
    size_t len = base32_decode(OTP_BASE32_SECRET, secret_buf, sizeof(secret_buf));
    if (len != SECRET_BYTE_LEN) {
        printk("Error: Failed to decode secret correctly. Len=%zu\n", len);
    } else {
        printk("Secret decoded successfully.\n");
    }

    int err = bt_enable(NULL);
    if (err) {
        printk("Bluetooth init failed (err %d)\n", err);
        return 0;
    }

    err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), sd, ARRAY_SIZE(sd));
    if (err) {
        printk("Advertising failed to start (err %d)\n", err);
        return 0;
    }

    printk("Advertising started\n");

    uint32_t last_counter = 0;

    while (1) {
        k_sleep(K_MSEC(1000));

        if (!time_synced) {
            /* Wait for time sync */
            continue;
        }

        int64_t uptime = k_uptime_get() / 1000;
        int64_t now = uptime + time_offset_sec;

        uint64_t counter = now / TOTP_TIME_STEP_SECONDS;

        if (counter != last_counter) {
            last_counter = counter;
            uint32_t code = totp_generate(secret_buf, len, now, TOTP_TIME_STEP_SECONDS, DEFAULT_DIGITS);
            
            printk("TOTP: %06u\n", code);

            if (current_conn && notify_enabled) {
                char str[16];
                /* Format: "123456\n" */
                snprintf(str, sizeof(str), "%06u\n", code);
                
                err = bt_gatt_notify(current_conn, &otp_svc.attrs[1], str, strlen(str));
                if (err) {
                    printk("Notify failed (err %d)\n", err);
                }
            }
        }
    }
    return 0;
}