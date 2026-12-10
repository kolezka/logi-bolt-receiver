#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "bench_fixture.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_SM_SC || CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error "Require authenticated SC-only pairing with persistent storage"
#endif
void ble_store_config_init(void);
static const uint8_t peer[] = BENCH_ADDRESS, service[] = BENCH_SERVICE, token[] = BENCH_VALUE;
static const ble_uuid128_t attr = {.u.type=BLE_UUID_TYPE_128, .value=BENCH_CHARACTERISTIC};
static const char *tag="auth_link";
static bool started, attempted, resume, prompted, read_started, matched;
static uint8_t own;

static bool selected(const struct ble_gap_disc_desc *d) {
    struct ble_hs_adv_fields f = {0};
    return d->event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND && d->addr.type == BLE_ADDR_PUBLIC &&
        !memcmp(d->addr.val, peer, 6) && !ble_hs_adv_parse_fields(&f, d->data, d->length_data) &&
        f.uuids128_is_complete && f.num_uuids128 == 1 && !memcmp(f.uuids128[0].value, service, 16);
}
static bool belongs(const ble_addr_t *addr) {
    return addr->type == BLE_ADDR_PUBLIC && !memcmp(addr->val, peer, 6);
}
static void stop(uint16_t h) {
    int rc = ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM);
    if (rc && rc != BLE_HS_ENOTCONN && rc != BLE_HS_EALREADY) ESP_LOGE(tag,"terminate: %d",rc);
}
static int value_read(uint16_t h, const struct ble_gatt_error *error, struct ble_gatt_attr *a, void *arg) {
    uint8_t value[sizeof(token)];
    matched = !error->status && a && a->om && OS_MBUF_PKTLEN(a->om)==sizeof(value) &&
        !os_mbuf_copydata(a->om,0,sizeof(value),value) && !memcmp(value,token,sizeof(value));
    ESP_LOGI(tag,"protected value: %s", matched ? "matched" : "failed");
    stop(h);
    return BLE_HS_EDONE;
}
static int event(struct ble_gap_event *e, void *arg) {
    struct ble_gap_conn_desc d;
    switch (e->type) {
    case BLE_GAP_EVENT_DISC:
        if (!attempted && selected(&e->disc)) {
            attempted=true;
            ble_addr_t target=e->disc.addr;
            if (ble_gap_disc_cancel() || ble_gap_connect(own,&target,5500,NULL,event,NULL)) ESP_LOGE(tag,"connect start failed");
        }
        break;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (!attempted) ESP_LOGI(tag,"fixture not selected; reason=%d",e->disc_complete.reason);
        break;
    case BLE_GAP_EVENT_CONNECT: {
        uint16_t h=e->connect.conn_handle;
        if (e->connect.status) { ESP_LOGE(tag,"connect: %d",e->connect.status); break; }
        if (ble_gap_conn_find(h,&d) || !belongs(&d.peer_id_addr) || ble_gap_security_initiate(h)) stop(h);
        break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        uint16_t h=e->passkey.conn_handle;
        if (resume || prompted || e->passkey.params.action!=BLE_SM_IOACT_DISP || ble_gap_conn_find(h,&d) || !belongs(&d.peer_id_addr)) { stop(h); break; }
        prompted=true;
        uint32_t r;
        do { r=esp_random(); } while (r >= UINT32_C(4294000000));
        struct ble_sm_io io={.action=BLE_SM_IOACT_DISP, .passkey=r%1000000u};
        // Local COM is the trusted display; never capture or publish this stream.
        printf("Local pairing display: %06lu\n", (unsigned long)io.passkey);
        fflush(stdout);
        if (ble_sm_inject_io(h,&io)) stop(h);
        break;
    }
    case BLE_GAP_EVENT_ENC_CHANGE: {
        uint16_t h=e->enc_change.conn_handle;
        if (e->enc_change.status || ble_gap_conn_find(h,&d) || !belongs(&d.peer_id_addr) ||
            !d.sec_state.encrypted || !d.sec_state.authenticated || d.sec_state.key_size!=16 ||
            (resume && !d.sec_state.bonded) || (!resume && !prompted) || read_started) { stop(h); break; }
        read_started=true;
        if (ble_gattc_read_by_uuid(h,1,0xffff,&attr.u,value_read,NULL)) stop(h);
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(tag,"closed; value=%s", matched ? "matched" : "unverified");
        break;
    }
    return 0;
}
static void sync_host(void) {
    if (started) return;
    started=true;
    ble_addr_t stored[2]; int count=0;
    if (ble_store_util_bonded_peers(stored,&count,2) || count>1 || (count==1 && !belongs(&stored[0]))) {
        ESP_LOGE(tag,"unexpected bond store; leaving it unchanged"); return;
    }
    resume=count==1;
    struct ble_gap_disc_params params={.passive=1};
    if (ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&own) || ble_gap_disc(own,12000,&params,event,NULL)) {
        ESP_LOGE(tag,"scan setup failed"); return;
    }
    ESP_LOGI(tag,"fixture scan: %s", resume ? "stored bond" : "fresh");
}
static void host_task(void *ctx) { nimble_port_run(); nimble_port_freertos_deinit(); }
void app_main(void) {
    ESP_ERROR_CHECK(nvs_flash_init()); ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY; ble_hs_cfg.sm_mitm=1; ble_hs_cfg.sm_bonding=1;
    ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sync_cb=sync_host;
    ble_store_config_init(); nimble_port_freertos_init(host_task);
}
