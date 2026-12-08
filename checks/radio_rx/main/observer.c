#include "esp_err.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "marker.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_ROLE_OBSERVER || CONFIG_BT_NIMBLE_ROLE_CENTRAL || CONFIG_BT_NIMBLE_ROLE_PERIPHERAL || CONFIG_BT_NIMBLE_ROLE_BROADCASTER || CONFIG_BT_NIMBLE_NVS_PERSIST
#error "Build for ESP32-S3 with only the observer role and no bond storage"
#endif

static bool attempted;
static bool seen;

static int on_event(struct ble_gap_event *event, void *ctx)
{
    (void)ctx;
    if (event->type == BLE_GAP_EVENT_DISC && !seen &&
        has_test_marker(event->disc.data, event->disc.length_data)) {
        seen = true;
        ESP_LOGI("radio_rx", "test marker received");
    } else if (event->type == BLE_GAP_EVENT_DISC_COMPLETE) {
        if (event->disc_complete.reason) {
            ESP_LOGE("radio_rx", "scan interrupted: %d", event->disc_complete.reason);
        } else {
            ESP_LOGI("radio_rx", "window complete: marker=%s", seen ? "seen" : "not seen");
        }
    }
    return 0;
}

static void on_sync(void)
{
    if (attempted) return;
    attempted = true;
    uint8_t addr_type;
    const struct ble_gap_disc_params params = {.passive = 1, .filter_duplicates = 0};
    int rc = ble_hs_util_ensure_addr(0);
    if (!rc) rc = ble_hs_id_infer_auto(0, &addr_type);
    if (!rc) rc = ble_gap_disc(addr_type, 30000, &params, on_event, NULL);
    if (rc) ESP_LOGE("radio_rx", "scan start failed: %d", rc);
    else ESP_LOGI("radio_rx", "passive window started: 30 seconds");
}

static void on_reset(int reason)
{
    ESP_LOGE("radio_rx", "host reset: %d; discard this run", reason);
}

static void host_task(void *ctx)
{
    (void)ctx;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

void app_main(void)
{
    // Never erase existing NVS just to run a radio test.
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.reset_cb = on_reset;
    ble_hs_cfg.sync_cb = on_sync;
    nimble_port_freertos_init(host_task);
}
