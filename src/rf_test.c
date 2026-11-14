/*
 * RF Test — BLE radio validation with structured RESULT| output.
 *
 * Tests: BLE identity, scan (RX chain), NUS echo throughput/PER.
 * Host-side ble_mfg_suite.py connects and drives throughput/PER/bond via GATT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/dt-bindings/gpio/nordic-nrf-gpio.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/shell/shell.h>
#include <hal/nrf_ficr.h>

LOG_MODULE_REGISTER(rf_test, CONFIG_LOG_DEFAULT_LEVEL);

/* ---- NUS UUIDs for throughput/PER testing ---- */

#define BT_UUID_NUS_SERVICE \
    BT_UUID_128_ENCODE(0x6e400001, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)
#define BT_UUID_NUS_RX \
    BT_UUID_128_ENCODE(0x6e400002, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)
#define BT_UUID_NUS_TX \
    BT_UUID_128_ENCODE(0x6e400003, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e)

static struct bt_uuid_128 nus_svc_uuid = BT_UUID_INIT_128(BT_UUID_NUS_SERVICE);
static struct bt_uuid_128 nus_rx_uuid = BT_UUID_INIT_128(BT_UUID_NUS_RX);
static struct bt_uuid_128 nus_tx_uuid = BT_UUID_INIT_128(BT_UUID_NUS_TX);

static struct bt_conn *current_conn;
static bool nus_notify_enabled;

/* ---- NUS RX callback (host writes here for PER/throughput tests) ---- */

static ssize_t nus_rx_write(struct bt_conn *conn,
                            const struct bt_gatt_attr *attr,
                            const void *buf, uint16_t len,
                            uint16_t offset, uint8_t flags)
{
    if (nus_notify_enabled && current_conn) {
        const struct bt_gatt_attr *tx_attr =
            bt_gatt_find_by_uuid(NULL, 0, &nus_tx_uuid.uuid);
        if (tx_attr) {
            for (int retry = 0; retry < 5; retry++) {
                int err = bt_gatt_notify(current_conn, tx_attr, buf, len);
                if (err == 0) break;
                k_msleep(2);
            }
        }
    }
    return len;
}

static void nus_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
    nus_notify_enabled = (value == BT_GATT_CCC_NOTIFY);
}

BT_GATT_SERVICE_DEFINE(nus_svc,
    BT_GATT_PRIMARY_SERVICE(&nus_svc_uuid),
    BT_GATT_CHARACTERISTIC(&nus_rx_uuid.uuid,
        BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
        BT_GATT_PERM_WRITE, NULL, nus_rx_write, NULL),
    BT_GATT_CHARACTERISTIC(&nus_tx_uuid.uuid,
        BT_GATT_CHRC_NOTIFY,
        BT_GATT_PERM_NONE, NULL, NULL, NULL),
    BT_GATT_CCC(nus_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

/* ---- Connection callbacks ---- */

static void connected_cb(struct bt_conn *conn, uint8_t err)
{
    if (err) {
        LOG_ERR("Connect failed (0x%02x)", err);
        return;
    }
    LOG_INF("Connected");
    current_conn = bt_conn_ref(conn);
}

static const struct bt_data rf_ad[] = {
    BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
            sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static void disconnected_cb(struct bt_conn *conn, uint8_t reason)
{
    LOG_INF("Disconnected (0x%02x)", reason);
    if (current_conn) {
        bt_conn_unref(current_conn);
        current_conn = NULL;
    }
    nus_notify_enabled = false;
    bt_le_adv_start(BT_LE_ADV_CONN, rf_ad, ARRAY_SIZE(rf_ad), NULL, 0);
}

BT_CONN_CB_DEFINE(conn_cbs) = {
    .connected = connected_cb,
    .disconnected = disconnected_cb,
};

/* ---- Pairing (Just Works for bond cycle test) ---- */

static void auth_pairing_confirm(struct bt_conn *conn)
{
    bt_conn_auth_pairing_confirm(conn);
}

static void auth_pairing_complete(struct bt_conn *conn, bool bonded)
{
    LOG_INF("Pairing %s (bonded=%d)", bonded ? "complete" : "failed", bonded);
}

static struct bt_conn_auth_cb auth_cb = {
    .pairing_confirm = auth_pairing_confirm,
};

static struct bt_conn_auth_info_cb auth_info_cb = {
    .pairing_complete = auth_pairing_complete,
};

/* ---- BLE init ---- */

int rf_ble_init(void)
{
    int err = bt_enable(NULL);
    if (err && err != -EALREADY) {
        return err;
    }

    bt_conn_auth_cb_register(&auth_cb);
    bt_conn_auth_info_cb_register(&auth_info_cb);

    bt_addr_le_t addrs[CONFIG_BT_ID_MAX];
    size_t count = CONFIG_BT_ID_MAX;
    bt_id_get(addrs, &count);
    if (count == 0U) {
        int id = bt_id_create(NULL, NULL);
        if (id < 0) {
            bt_addr_le_t ficr_addr;
            uint32_t did0 = NRF_FICR_S->INFO.DEVICEID[0];
            uint32_t did1 = NRF_FICR_S->INFO.DEVICEID[1];
            ficr_addr.type = BT_ADDR_LE_RANDOM;
            ficr_addr.a.val[0] = (uint8_t)(did0);
            ficr_addr.a.val[1] = (uint8_t)(did0 >> 8);
            ficr_addr.a.val[2] = (uint8_t)(did0 >> 16);
            ficr_addr.a.val[3] = (uint8_t)(did1);
            ficr_addr.a.val[4] = (uint8_t)(did1 >> 8);
            ficr_addr.a.val[5] = (uint8_t)(did1 >> 16) | 0xC0;
            id = bt_id_create(&ficr_addr, NULL);
        }
    }

    return 0;
}

/* ---- RF test: BLE identity ---- */

static int rf_test_ble_identity(const struct shell *sh)
{
    int64_t start = k_uptime_get();

    uint32_t did0 = NRF_FICR_S->INFO.DEVICEID[0];
    uint32_t did1 = NRF_FICR_S->INFO.DEVICEID[1];

    bt_addr_le_t addrs[CONFIG_BT_ID_MAX];
    size_t count = CONFIG_BT_ID_MAX;
    bt_id_get(addrs, &count);

    int64_t dur = k_uptime_get() - start;
    if (count > 0) {
        char addr_str[BT_ADDR_LE_STR_LEN];
        bt_addr_le_to_str(&addrs[0], addr_str, sizeof(addr_str));
        int id_fields = (count > 0) + (did0 != 0 || did1 != 0);
        shell_print(sh, "RESULT|rf_ble_id|P|%d|1|3|fields|%lld|addr=%s_device=%08X%08X",
                    id_fields, dur, addr_str, did1, did0);
        return 0;
    }
    shell_print(sh, "RESULT|rf_ble_id|F|0|1|3|fields|%lld|no_identity", dur);
    return -1;
}

/* ---- RF test: BLE scan ---- */

static volatile int rf_scan_count;
static volatile int8_t rf_scan_best_rssi;

static void rf_scan_cb(const bt_addr_le_t *addr, int8_t rssi,
                       uint8_t type, struct net_buf_simple *ad)
{
    rf_scan_count++;
    if (rssi > rf_scan_best_rssi) {
        rf_scan_best_rssi = rssi;
    }
}

static int rf_test_ble_scan(const struct shell *sh, int duration_ms)
{
    int64_t start = k_uptime_get();

    bt_le_adv_stop();

    rf_scan_count = 0;
    rf_scan_best_rssi = -128;

    struct bt_le_scan_param scan_param = {
        .type = BT_LE_SCAN_TYPE_PASSIVE,
        .options = BT_LE_SCAN_OPT_NONE,
        .interval = BT_GAP_SCAN_FAST_INTERVAL,
        .window = BT_GAP_SCAN_FAST_WINDOW,
    };

    int err = bt_le_scan_start(&scan_param, rf_scan_cb);
    if (err) {
        shell_print(sh, "RESULT|rf_ble_scan|F|0|1|999||%lld|scan_start_failed_%d",
                    k_uptime_get() - start, err);
        return -1;
    }

    k_msleep(duration_ms);
    bt_le_scan_stop();
    int64_t dur = k_uptime_get() - start;

    bt_le_adv_start(BT_LE_ADV_CONN, rf_ad, ARRAY_SIZE(rf_ad), NULL, 0);

    const char *v = (rf_scan_count >= 1) ? "P" : "F";
    shell_print(sh, "RESULT|rf_ble_scan|%s|%d|1|999|devices|%lld|best_rssi=%d",
                v, rf_scan_count, dur, rf_scan_best_rssi);
    return (rf_scan_count >= 1) ? 0 : -1;
}

/* ---- Shell command: rf_test [all|ble] ---- */

static int cmd_rf_test(const struct shell *sh, size_t argc, char **argv)
{
    int pass = 0, fail = 0;
    int64_t total_start = k_uptime_get();

    shell_print(sh, "RF_TEST_START");

    if (rf_test_ble_identity(sh) == 0) pass++; else fail++;
    if (rf_test_ble_scan(sh, 3000) == 0) pass++; else fail++;

    int64_t total_dur = k_uptime_get() - total_start;
    shell_print(sh, "RF_TEST_END|%dP|%dF|%lldms", pass, fail, total_dur);
    return fail > 0 ? 1 : 0;
}

SHELL_CMD_REGISTER(rf_test, NULL, "BLE RF validation", cmd_rf_test);
