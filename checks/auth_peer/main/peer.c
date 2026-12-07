#include <stdint.h>
#include <string.h>
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "peer_fixture.h"

#if !CONFIG_IDF_TARGET_ESP32C6 || CONFIG_BT_NIMBLE_ROLE_CENTRAL || !CONFIG_BT_NIMBLE_SM_SC || CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error "Require C6 peripheral with authenticated SC-only pairing and storage"
#endif
void ble_store_config_init(void);
static const ble_uuid128_t service={.u.type=BLE_UUID_TYPE_128,.value=BENCH_SERVICE};
static const ble_uuid128_t attribute={.u.type=BLE_UUID_TYPE_128,.value=BENCH_CHARACTERISTIC};
static const uint8_t central[]=BENCH_CENTRAL, value[]=BENCH_VALUE;
static bool started, resume, asked, served;
static QueueHandle_t pending;
static bool expected(const ble_addr_t *a) { return a->type==BLE_ADDR_PUBLIC && !memcmp(a->val,central,6); }
static bool identified(uint16_t h, struct ble_gap_conn_desc *d) { return !ble_gap_conn_find(h,d) && expected(&d->peer_id_addr); }
static int read_fixture(uint16_t h,uint16_t attr,struct ble_gatt_access_ctxt *c,void *arg) {
    struct ble_gap_conn_desc d;
    if (served || c->op!=BLE_GATT_ACCESS_OP_READ_CHR || !identified(h,&d) || !d.sec_state.authenticated || !d.sec_state.encrypted || d.sec_state.key_size!=16 || (resume ? !d.sec_state.bonded : !asked)) return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    if (os_mbuf_append(c->om,value,sizeof(value))) return BLE_ATT_ERR_INSUFFICIENT_RES;
    served=true; ESP_LOGI("auth_peer","one protected read"); return 0;
}
static const struct ble_gatt_svc_def services[]={
    {.type=BLE_GATT_SVC_TYPE_PRIMARY,.uuid=&service.u,.characteristics=(struct ble_gatt_chr_def[]){
        {.uuid=&attribute.u,.access_cb=read_fixture,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_READ_ENC|BLE_GATT_CHR_F_READ_AUTHEN,.min_key_size=16},{0}}},{0}};
static int event(struct ble_gap_event *e,void *arg) {
    struct ble_gap_conn_desc d;
    if (e->type==BLE_GAP_EVENT_CONNECT && !e->connect.status && !identified(e->connect.conn_handle,&d)) ble_gap_terminate(e->connect.conn_handle,BLE_ERR_REM_USER_CONN_TERM);
    if (e->type==BLE_GAP_EVENT_REPEAT_PAIRING) return BLE_GAP_REPEAT_PAIRING_IGNORE;
    if (e->type==BLE_GAP_EVENT_PASSKEY_ACTION) {
        uint16_t h=e->passkey.conn_handle;
        if (resume || asked || e->passkey.params.action!=BLE_SM_IOACT_INPUT || !identified(h,&d)) { ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM); return 0; }
        asked=true;
        if (xQueueSend(pending,&h,0)!=pdTRUE) ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM);
    }
    if (e->type==BLE_GAP_EVENT_DISCONNECT) ESP_LOGI("auth_peer","closed: read=%s",served?"yes":"no");
    return 0;
}
static void input_task(void *arg) {
    uint16_t h; xQueueReceive(pending,&h,portMAX_DELAY);
    uint8_t b; uint32_t n=0; bool ok=true;
    while (usb_serial_jtag_read_bytes(&b,1,0)==1) {}
    ESP_LOGI("auth_peer","awaiting wired input");
    for (int i=0;i<7;i++) {
        if (usb_serial_jtag_read_bytes(&b,1,pdMS_TO_TICKS(3000))!=1 || (i==6 ? b!='\n' : (b<'0'||b>'9'))) { ok=false; break; }
        if (i<6) n=n*10+b-'0';
    }
    struct ble_gap_conn_desc d;
    if (identified(h,&d)) {
        struct ble_sm_io io={.action=BLE_SM_IOACT_INPUT,.passkey=n};
        if (!ok || ble_sm_inject_io(h,&io)) ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM);
    }
    vTaskDelete(NULL);
}
static void sync_peer(void) {
    if (started) return;
    started=true;
    ble_addr_t peers[2]; int count=0;
    if (ble_store_util_bonded_peers(peers,&count,2) || count>1 || (count==1 && !expected(&peers[0]))) { ESP_LOGE("auth_peer","unexpected store"); return; }
    resume=count==1;
    struct ble_hs_adv_fields f={.flags=BLE_HS_ADV_F_DISC_GEN|BLE_HS_ADV_F_BREDR_UNSUP,.uuids128=&service,.num_uuids128=1,.uuids128_is_complete=1};
    struct ble_gap_adv_params p={.conn_mode=BLE_GAP_CONN_MODE_UND,.disc_mode=BLE_GAP_DISC_MODE_GEN};
    if (ble_hs_util_ensure_addr(0) || ble_gap_adv_set_fields(&f) || ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC,NULL,40000,&p,event,NULL)) { ESP_LOGE("auth_peer","advertisement setup failed"); return; }
    ESP_LOGI("auth_peer","advertising: %s",resume?"stored bond":"fresh");
}
static void host_task(void *arg) { nimble_port_run(); nimble_port_freertos_deinit(); }
void app_main(void) {
    usb_serial_jtag_driver_config_t config=USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    if (!usb_serial_jtag_is_driver_installed()) ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
    ESP_ERROR_CHECK(nvs_flash_init()); ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sm_io_cap=BLE_HS_IO_KEYBOARD_ONLY; ble_hs_cfg.sm_mitm=1; ble_hs_cfg.sm_bonding=1;
    ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sync_cb=sync_peer; ble_store_config_init(); ble_svc_gap_init(); ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(services)); ESP_ERROR_CHECK(ble_gatts_add_svcs(services));
    pending=xQueueCreate(1,sizeof(uint16_t)); if (!pending || xTaskCreate(input_task,"wired",4096,NULL,4,NULL)!=pdPASS) abort();
    nimble_port_freertos_init(host_task);
}
