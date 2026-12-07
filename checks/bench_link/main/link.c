#include <string.h>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "bench_fixture.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_ROLE_CENTRAL || CONFIG_BT_NIMBLE_ROLE_PERIPHERAL || CONFIG_BT_NIMBLE_SECURITY_ENABLE || CONFIG_BT_NIMBLE_NVS_PERSIST
#error "Bench central only; no pairing or bond storage"
#endif
static const uint8_t peer[6] = BENCH_ADDRESS, fixture[16] = BENCH_SERVICE, value[12] = BENCH_VALUE;
static const ble_uuid128_t characteristic = {.u.type=BLE_UUID_TYPE_128, .value=BENCH_CHARACTERISTIC};
static bool started, attempted, matched;
static uint8_t own_type;
static const char *tag = "bench_link";

static bool is_fixture(const struct ble_gap_disc_desc *d)
{
    if (d->event_type != BLE_HCI_ADV_RPT_EVTYPE_ADV_IND || d->addr.type != BLE_ADDR_PUBLIC || memcmp(d->addr.val, peer, sizeof(peer))) return false;
    struct ble_hs_adv_fields f = {0};
    if (ble_hs_adv_parse_fields(&f, d->data, d->length_data)) return false;
    return f.uuids128_is_complete && f.num_uuids128 == 1 && !memcmp(f.uuids128[0].value, fixture, sizeof(fixture));
}

static int read_value(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *ctx)
{
    (void)ctx;
    if (!err->status && attr && attr->om) {
        uint8_t got[sizeof(value)];
        if (OS_MBUF_PKTLEN(attr->om) == sizeof(got) && os_mbuf_copydata(attr->om, 0, sizeof(got), got) == 0 && !memcmp(got, value, sizeof(got))) {
            matched = true;
            ESP_LOGI(tag, "fixture value matched");
        } else ESP_LOGE(tag, "fixture value mismatch");
    } else if (err->status != BLE_HS_EDONE) ESP_LOGE(tag, "fixture read error %u", err->status);
    // One read, one connection. No writes or automatic retries.
    int rc = ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
    if (rc && rc != BLE_HS_EALREADY && rc != BLE_HS_ENOTCONN) ESP_LOGE(tag, "termination error %d", rc);
    return BLE_HS_EDONE;
}

static int on_gap(struct ble_gap_event *e, void *arg)
{
    (void)arg;
    switch (e->type) {
    case BLE_GAP_EVENT_DISC:
        if (!attempted && is_fixture(&e->disc)) {
            attempted = true;
            ble_addr_t target = e->disc.addr;
            int rc = ble_gap_disc_cancel();
            if (!rc) rc = ble_gap_connect(own_type, &target, 5500, NULL, on_gap, NULL);
            if (rc) ESP_LOGE(tag, "connect start error %d", rc);
            else ESP_LOGI(tag, "one fixture connection requested");
        }
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (!attempted && !e->disc_complete.reason) ESP_LOGI(tag, "finished without a fixture");
        else if (!attempted) ESP_LOGE(tag, "scan end error %d", e->disc_complete.reason);
        break;
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status) { ESP_LOGE(tag, "connect error %d", e->connect.status); break; }
        ESP_LOGI(tag, "link established");
        if (ble_gattc_read_by_uuid(e->connect.conn_handle, 1, 0xffff, &characteristic.u, read_value, NULL)) {
            ESP_LOGE(tag, "read start failed"); ble_gap_terminate(e->connect.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(tag, "disconnected: fixture=%s", matched ? "matched" : "unverified");
        break;
    }
    return 0;
}

static void sync_host(void)
{
    if (started) return;
    started = true;
    struct ble_gap_disc_params params = {.passive=1};
    int rc = ble_hs_util_ensure_addr(0);
    if (!rc) rc = ble_hs_id_infer_auto(0, &own_type);
    if (!rc) rc = ble_gap_disc(own_type, 12000, &params, on_gap, NULL);
    if (rc) ESP_LOGE(tag, "scan start error %d", rc);
    else ESP_LOGI(tag, "fixture scan started");
}
static void reset_host(int reason) { ESP_LOGE(tag, "host reset %d; discard run", reason); }
static void host_task(void *ctx) { (void)ctx; nimble_port_run(); nimble_port_freertos_deinit(); }
void app_main(void)
{
    ESP_ERROR_CHECK(nvs_flash_init()); ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.reset_cb=reset_host; ble_hs_cfg.sync_cb=sync_host;
    nimble_port_freertos_init(host_task);
}
