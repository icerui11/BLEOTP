/* SPDX-License-Identifier: Apache-2.0 */

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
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

static struct bt_conn *default_conn;
static uint16_t rx_handle = 0;
static uint16_t tx_handle = 0;
static uint16_t tx_ccc_handle = 0;

static uint8_t secret_buf[SECRET_BYTE_LEN];

static int base32_value(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '2' && c <= '7') return 26 + (c - '2');
    return -1;
}

static size_t base32_decode(const char *in, uint8_t *out, size_t out_max)
{
    uint32_t buffer = 0;
    int bits_left = 0;
    size_t out_index = 0;
    for (size_t i = 0; in[i] != '\0'; i++) {
        char c = toupper((unsigned char)in[i]);
        if (c == '=' || c == ' ' || c == '\n' || c == '\r') continue;
        int v = base32_value(c);
        if (v < 0) continue;
        buffer = (buffer << 5) | (uint32_t)v;
        bits_left += 5;
        if (bits_left >= 8) {
            bits_left -= 8;
            if (out_index < out_max) out[out_index++] = (uint8_t)((buffer >> bits_left) & 0xFF);
        }
    }
    return out_index;
}

static int compute_hmac_sha1(const uint8_t *key, size_t key_len, const uint8_t *msg, size_t msg_len, uint8_t *out20)
{
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
    if (!info) return -1;
    return (mbedtls_md_hmac(info, key, key_len, msg, msg_len, out20) == 0) ? 0 : -1;
}

static uint32_t totp_generate(const uint8_t *secret, size_t secret_len, uint64_t unix_time_seconds)
{
    uint64_t counter = unix_time_seconds / TOTP_TIME_STEP_SECONDS;
    uint8_t msg[8];
    for (int i = 7; i >= 0; i--) {
        msg[i] = counter & 0xFF;
        counter >>= 8;
    }
    uint8_t hmac[20];
    if (compute_hmac_sha1(secret, secret_len, msg, sizeof(msg), hmac) != 0) return 0;
    
    uint8_t offset = hmac[19] & 0x0F;
    uint32_t bin = ((hmac[offset] & 0x7F) << 24) | (hmac[offset + 1] << 16) | (hmac[offset + 2] << 8) | (hmac[offset + 3]);
    uint32_t mod = 1;
    for(int i=0; i<DEFAULT_DIGITS; i++) mod *= 10;
    return bin % mod;
}

static void verify_otp(const char *received_otp)
{
    uint32_t code = (uint32_t)strtoul(received_otp, NULL, 10);
    uint64_t now = k_uptime_get() / 1000;
    
    /* Check previous, current, next window */
    bool valid = false;
    for (int i = -1; i <= 1; i++) {
        uint32_t expected = totp_generate(secret_buf, SECRET_BYTE_LEN, now + (i * TOTP_TIME_STEP_SECONDS));
        if (expected == code) {
            valid = true;
            break;
        }
    }
    
    printk("Received OTP: %s -> %s\n", received_otp, valid ? "ACCEPT" : "REJECT");
}

static uint8_t notify_func(struct bt_conn *conn, struct bt_gatt_subscribe_params *params,
			   const void *data, uint16_t length)
{
	if (!data) {
		printk("Unsubscribed\n");
		params->value_handle = 0U;
		return BT_GATT_ITER_STOP;
	}

    char str[32];
    if (length >= sizeof(str)) length = sizeof(str) - 1;
    memcpy(str, data, length);
    str[length] = '\0';
    
    /* Remove newlines */
    char *p = strchr(str, '\n');
    if (p) *p = 0;
    
    verify_otp(str);

	return BT_GATT_ITER_CONTINUE;
}

static struct bt_gatt_subscribe_params subscribe_params;

static void subscribe_to_tx(void)
{
    subscribe_params.value_handle = tx_handle;
    subscribe_params.ccc_handle = tx_ccc_handle;
    subscribe_params.value = BT_GATT_CCC_NOTIFY;
    subscribe_params.notify = notify_func;
    
    int err = bt_gatt_subscribe(default_conn, &subscribe_params);
    if (err) {
        printk("Subscribe failed (err %d)\n", err);
    } else {
        printk("Subscribed to TX notifications\n");
    }
}

static void send_time_sync(void)
{
    if (rx_handle == 0) return;
    
    /* Simulate a base time (e.g. 1700000000) + uptime */
    /* For testing, we just send uptime if the generator treats it as relative, 
       but the generator code expects absolute unix time (ms or s).
       Let's send a fake absolute time for consistency. */
    uint64_t now_ms = 1735689600000ULL + k_uptime_get(); /* 2025-01-01 roughly */
    
    char str[32];
    snprintf(str, sizeof(str), "%llu", now_ms);
    
    int err = bt_gatt_write_without_response(default_conn, rx_handle, str, strlen(str), false);
    if (err) {
        printk("Time sync write failed (err %d)\n", err);
    } else {
        printk("Sent time sync: %s\n", str);
    }
}

static uint8_t discover_func(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			     struct bt_gatt_discover_params *params)
{
	if (!attr) {
		printk("Discover complete\n");
		(void)memset(params, 0, sizeof(*params));
        
        /* After discovery, proceed */
        if (rx_handle && tx_handle && tx_ccc_handle) {
            send_time_sync();
            subscribe_to_tx();
        } else {
            printk("Failed to discover necessary handles\n");
        }
		return BT_GATT_ITER_STOP;
	}

	printk("[ATTRIBUTE] handle %u\n", attr->handle);

    if (params->type == BT_GATT_DISCOVER_PRIMARY) {
        /* Service discovered */
        printk("Service discovered\n");
        params->uuid = NULL;
        params->start_handle = attr->handle + 1;
        params->type = BT_GATT_DISCOVER_CHARACTERISTIC;
        
        int err = bt_gatt_discover(conn, params);
        if (err) printk("Discover failed (err %d)\n", err);
        return BT_GATT_ITER_STOP;
    } else if (params->type == BT_GATT_DISCOVER_CHARACTERISTIC) {
        struct bt_gatt_chrc *chrc = (struct bt_gatt_chrc *)attr->user_data;
        
        if (!bt_uuid_cmp(chrc->uuid, &otp_tx_uuid.uuid)) {
            printk("TX Char found, handle %u\n", attr->handle);
            tx_handle = attr->handle + 1; /* Value handle */
            
            /* Discover CCCD for this char */
            params->uuid = NULL;
            params->start_handle = tx_handle + 1;
            params->type = BT_GATT_DISCOVER_DESCRIPTOR;
            int err = bt_gatt_discover(conn, params);
            if (err) printk("Discover CCCD failed (err %d)\n", err);
            return BT_GATT_ITER_STOP;
            
        } else if (!bt_uuid_cmp(chrc->uuid, &otp_rx_uuid.uuid)) {
            printk("RX Char found, handle %u\n", attr->handle);
            rx_handle = attr->handle + 1; /* Value handle */
        }
    } else if (params->type == BT_GATT_DISCOVER_DESCRIPTOR) {
        /* Assuming this is the CCCD for TX */
        tx_ccc_handle = attr->handle;
        printk("TX CCCD found, handle %u\n", tx_ccc_handle);
        
        /* Continue looking for other characteristics if missing RX */
        if (rx_handle == 0) {
             params->uuid = NULL;
             params->start_handle = attr->handle + 1;
             params->type = BT_GATT_DISCOVER_CHARACTERISTIC;
             int err = bt_gatt_discover(conn, params);
             if (err) printk("Continue discover failed (err %d)\n", err);
             return BT_GATT_ITER_STOP;
        }
    }

	return BT_GATT_ITER_CONTINUE;
}

static struct bt_gatt_discover_params discover_params;

static void connected(struct bt_conn *conn, uint8_t conn_err)
{
	if (conn_err) {
		printk("Failed to connect (err %u)\n", conn_err);
        if (default_conn == conn) {
            bt_conn_unref(default_conn);
            default_conn = NULL;
            bt_le_scan_start(BT_LE_SCAN_ACTIVE, NULL);
        }
		return;
	}

	printk("Connected\n");
    if (conn == default_conn) {
        /* Start Discovery */
        discover_params.uuid = &otp_svc_uuid.uuid;
        discover_params.func = discover_func;
        discover_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
        discover_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
        discover_params.type = BT_GATT_DISCOVER_PRIMARY;
        
        int err = bt_gatt_discover(default_conn, &discover_params);
        if (err) {
            printk("Discover failed(err %d)\n", err);
        }
    }
}

static void disconnected(struct bt_conn *conn, uint8_t reason)
{
	printk("Disconnected (reason 0x%02x)\n", reason);
	if (default_conn) {
		bt_conn_unref(default_conn);
		default_conn = NULL;
        
        /* Restart scanning */
        printk("Restarting scan...\n");
        bt_le_scan_start(BT_LE_SCAN_ACTIVE, NULL);
	}
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};

static bool data_cb(struct bt_data *data, void *user_data)
{
	bool *found = user_data;
    
    /* Check for Complete Local Name "Espruino-TOTP" */
    if (data->type == BT_DATA_NAME_COMPLETE) {
        if (data->data_len == 13 && memcmp(data->data, "Espruino-TOTP", 13) == 0) {
            *found = true;
            return false; /* Stop parsing */
        }
    }
    
    /* Check for 128-bit UUID */
    if (data->type == BT_DATA_UUID128_ALL || data->type == BT_DATA_UUID128_SOME) {
        if (data->data_len == 16) {
            struct bt_uuid_128 uuid;
            uuid.uuid.type = BT_UUID_TYPE_128;
            memcpy(uuid.val, data->data, 16);
            
            if (!bt_uuid_cmp(&uuid.uuid, &otp_svc_uuid.uuid)) {
                *found = true;
                return false; /* Stop parsing */
            }
        }
    }
    
    return true; /* Continue parsing */
}

static void device_found(const bt_addr_le_t *addr, int8_t rssi, uint8_t type,
			 struct net_buf_simple *ad)
{
	if (default_conn) return;

	/* Check if connectable */
    if (type != BT_GAP_ADV_TYPE_ADV_IND && type != BT_GAP_ADV_TYPE_ADV_DIRECT_IND) {
        return;
    }
    
    bool found = false;
    bt_data_parse(ad, data_cb, &found);
    
    if (!found) return;
    
    int err = bt_le_scan_stop();
    if (err) return;

	err = bt_conn_le_create(addr, BT_CONN_LE_CREATE_CONN,
				BT_LE_CONN_PARAM_DEFAULT, &default_conn);
	if (err) {
		printk("Create conn to %s failed (%u)\n", "device", err);
		bt_le_scan_start(BT_LE_SCAN_ACTIVE, NULL);
	} else {
        printk("Connecting to Espruino-TOTP...\n");
    }
}

int main(void)
{
    printk("Zephyr OTP Verifier (Central)\n");
    
    size_t len = base32_decode(OTP_BASE32_SECRET, secret_buf, sizeof(secret_buf));
    if (len != SECRET_BYTE_LEN) printk("Secret decode error\n");

	int err = bt_enable(NULL);
	if (err) {
		printk("Bluetooth init failed (err %d)\n", err);
		return 0;
	}

	printk("Bluetooth initialized\n");

	err = bt_le_scan_start(BT_LE_SCAN_ACTIVE, device_found);
	if (err) {
		printk("Scanning failed to start (err %d)\n", err);
		return 0;
	}

	printk("Scanning started...\n");
	return 0;
}