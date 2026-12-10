#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "mbedtls/platform_util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_SM_SC || CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error Require authenticated Secure Connections and a persistent store
#endif

void ble_store_config_init(void);
static const char *tag = "mx_resume";
static ble_addr_t peer;
static const ble_uuid16_t hid = BLE_UUID16_INIT(0x1812);
static unsigned services;
static bool rejected;

static void stop(uint16_t handle, const char *reason) {
    rejected = true;
    ESP_LOGW(tag, "%s", reason);
    ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
}

static bool same_peer(const ble_addr_t *addr) {
    // Resolved identities may be reported as PUBLIC_ID or RANDOM_ID.
    return addr->type <= 3 && peer.type <= 3 && (addr->type & 1) == (peer.type & 1) &&
           memcmp(addr->val, peer.val, sizeof(peer.val)) == 0;
}

static int service(uint16_t handle, const struct ble_gatt_error *err,
                   const struct ble_gatt_svc *svc, void *arg) {
    if (!err->status && svc) { services++; return 0; }
    if (!rejected && err->status == BLE_HS_EDONE && services == 1) {
        ESP_LOGI(tag, "PASS saved pairing restored; HID service confirmed");
        ble_gap_terminate(handle, BLE_ERR_REM_USER_CONN_TERM);
    } else { stop(handle, "unique HID service not confirmed"); }
    return 0;
}

static int event(struct ble_gap_event *ev, void *arg) {
    struct ble_gap_conn_desc desc;
    switch (ev->type) {
    case BLE_GAP_EVENT_CONNECT: {
        if (ev->connect.status) { ESP_LOGW(tag, "connect ended status=%d", ev->connect.status); break; }
        uint16_t h = ev->connect.conn_handle;
        if (ble_gap_conn_find(h, &desc) || !same_peer(&desc.peer_id_addr)) {
            stop(h, "peer identity not confirmed"); break;
        }
        struct ble_store_key_sec lookup = {.peer_addr = peer};
        struct ble_store_value_sec sec = {0};
        int rc = ble_store_read_peer_sec(&lookup, &sec);
        if (!rc && sec.ltk_present && sec.authenticated && sec.sc && sec.key_size == 16) {
            // Encryption-only API: a missing key must never start new pairing.
            rc = ble_gap_encryption_initiate(h, sec.key_size, sec.ltk, sec.ediv, sec.rand_num, sec.authenticated);
        } else { rc = -1; }
        mbedtls_platform_zeroize(&sec, sizeof(sec));
        if (rc) { stop(h, "stored security unavailable or encryption not started"); }
        break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        stop(ev->repeat_pairing.conn_handle, "repeat pairing refused"); return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        stop(ev->passkey.conn_handle, "new passkey request refused"); break;
    case BLE_GAP_EVENT_ENC_CHANGE: {
        uint16_t h = ev->enc_change.conn_handle;
        if (rejected || ev->enc_change.status || ble_gap_conn_find(h, &desc) || !same_peer(&desc.peer_id_addr) ||
            !desc.sec_state.encrypted || !desc.sec_state.authenticated || !desc.sec_state.bonded || desc.sec_state.key_size != 16) {
            stop(h, "authenticated bonded link not confirmed"); break;
        }
        if (ble_gattc_disc_svc_by_uuid(h, &hid.u, service, NULL)) { stop(h, "HID discovery could not start"); }
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT: ESP_LOGI(tag, "disconnected"); break;
    }
    return 0;
}

static void ready(void) {
    static bool ran;
    if (ran) { return; }
    ran = true;
    ble_addr_t peers[2]; int n = 0; uint8_t own;
    if (ble_store_util_bonded_peers(peers, &n, 2) || n != 1) {
        ESP_LOGW(tag, "expected exactly one saved pairing; stopped"); return;
    }
    peer = peers[0];
    if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0, &own) ||
        ble_gap_connect(own, &peer, 90000, NULL, event, NULL)) {
        ESP_LOGW(tag, "reconnect could not start"); return;
    }
    ESP_LOGI(tag, "READY waiting for saved keyboard");
}
static void host_task(void *arg) { nimble_port_run(); nimble_port_freertos_deinit(); }
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init()); ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sm_mitm = 1; ble_hs_cfg.sm_bonding = 0;
    ble_hs_cfg.sync_cb = ready; ble_store_config_init(); nimble_port_freertos_init(host_task);
}
