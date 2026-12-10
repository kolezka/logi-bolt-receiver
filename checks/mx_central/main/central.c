#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "host/ble_hs.h"
#include "host/ble_sm.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_SM_SC || CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error Require authenticated Secure Connections on the S3
#endif
void ble_store_config_init(void);
static const char *tag="mx_central";
static const ble_uuid16_t hid=BLE_UUID16_INIT(0x1812);
static uint8_t own, map[512];
static uint16_t start,end,map_handle,used;
static unsigned maps,services,reports;
static bool tried,prompted,secured,boot_in;
static int64_t expires;
static void finish(uint16_t h,const char *why){ ESP_LOGI(tag,"%s",why); ble_gap_terminate(h,BLE_ERR_REM_USER_CONN_TERM); }
static int got_map(uint16_t h,const struct ble_gatt_error *e,struct ble_gatt_attr *a,void *ctx){
    if(e->status==BLE_HS_EDONE && used){
        ESP_LOGI(tag,"HID descriptor bytes=%u report characteristics=%u boot input=%u",used,reports,boot_in);
        // Descriptor metadata only, never input reports or key material.
        for(unsigned i=0;i<used;i+=16) ESP_LOG_BUFFER_HEX_LEVEL("report_map",map+i,used-i<16?used-i:16,ESP_LOG_INFO);
        finish(h,"descriptor complete"); return 0;
    }
    if(e->status || !a || !a->om || a->offset!=used || OS_MBUF_PKTLEN(a->om)>sizeof(map)-used){finish(h,"invalid or incomplete descriptor"); return BLE_HS_EDONE;}
    unsigned n=OS_MBUF_PKTLEN(a->om); if(os_mbuf_copydata(a->om,0,n,map+used)){finish(h,"descriptor copy failed");return BLE_HS_EDONE;} used+=n;return 0;
}
static int chr(uint16_t h,const struct ble_gatt_error *e,const struct ble_gatt_chr *c,void *ctx){
    if(!e->status && c){unsigned u=ble_uuid_u16(&c->uuid.u); if(u==0x2a4b){maps++;map_handle=c->val_handle;} if(u==0x2a4d)reports++; if(u==0x2a22)boot_in=true;return 0;}
    if (e->status != BLE_HS_EDONE || maps != 1 || ble_gattc_read_long(h,map_handle,0,got_map,NULL)) {
        finish(h,"report map unavailable");
    }
    return 0;
}
static int svc(uint16_t h,const struct ble_gatt_error *e,const struct ble_gatt_svc *s,void *ctx){
    if(!e->status && s){services++;start=s->start_handle;end=s->end_handle;return 0;}
    if (e->status != BLE_HS_EDONE || services != 1 || ble_gattc_disc_all_chrs(h,start,end,chr,NULL)) {
        finish(h,"unique HID service unavailable");
    }
    return 0;
}
static int event(struct ble_gap_event *e,void *ctx){
    switch(e->type){
    case BLE_GAP_EVENT_DISC:{struct ble_hs_adv_fields f={0};static const char name[]="MX Keys Mini";
        if(tried || ble_hs_adv_parse_fields(&f,e->disc.data,e->disc.length_data) || !f.name || !f.name_is_complete || f.name_len!=sizeof(name)-1 || memcmp(name,f.name,sizeof(name)-1))break;
        tried=true;ble_addr_t addr=e->disc.addr;if(ble_gap_disc_cancel() || ble_gap_connect(own,&addr,7000,NULL,event,NULL))ESP_LOGE(tag,"connection not started");break;}
    case BLE_GAP_EVENT_DISC_COMPLETE: if(!tried)ESP_LOGI(tag,"name not seen; no connection");break;
    case BLE_GAP_EVENT_CONNECT: if(e->connect.status){ESP_LOGI(tag,"connect result=%d",e->connect.status);break;} if(ble_gap_security_initiate(e->connect.conn_handle))finish(e->connect.conn_handle,"security not started");break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_PASSKEY_ACTION:{uint16_t h=e->passkey.conn_handle;
        if(prompted || e->passkey.params.action!=BLE_SM_IOACT_DISP || esp_timer_get_time()>expires){finish(h,"refusing unexpected authentication method");break;}
        uint32_t n; do {n=esp_random();}while(n>=4294000000U);struct ble_sm_io io={.action=BLE_SM_IOACT_DISP,.passkey=n%1000000};prompted=true;
        printf("Wired pairing display: %06lu\n",(unsigned long)io.passkey);fflush(stdout);if(ble_sm_inject_io(h,&io))finish(h,"passkey action failed");break;}
    case BLE_GAP_EVENT_ENC_CHANGE:{uint16_t h=e->enc_change.conn_handle;struct ble_gap_conn_desc d;
        if(e->enc_change.status || !prompted || ble_gap_conn_find(h,&d) || !d.sec_state.encrypted || !d.sec_state.authenticated || d.sec_state.key_size!=16){finish(h,"authentication not confirmed");break;}
        if(!secured){secured=true; ESP_LOGI(tag,"authenticated encrypted link");if(ble_gattc_disc_svc_by_uuid(h,&hid.u,svc,NULL))finish(h,"service search failed");}break;}
    case BLE_GAP_EVENT_DISCONNECT:ESP_LOGI(tag,"disconnected reason=%d",e->disconnect.reason);break;
    }return 0;
}
static void ready(void){static bool ran;if(ran)return;ran=true;ble_addr_t bonds[2];int n=0;
    if(ble_store_util_bonded_peers(bonds,&n,2) || n){ESP_LOGW(tag,"not a fresh store; no pairing or erase");return;}
    struct ble_gap_disc_params params={.passive=0,.filter_duplicates=0};expires=esp_timer_get_time()+120000000LL;
    if(ble_hs_util_ensure_addr(0) || ble_hs_id_infer_auto(0,&own) || ble_gap_disc(own,90000,&params,event,NULL)){ESP_LOGE(tag,"scan failed");return;} ESP_LOGI(tag,"fresh pairing window started");
}
static void host_task(void *ctx){nimble_port_run();nimble_port_freertos_deinit();}
void app_main(void){ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(nimble_port_init());ble_hs_cfg.sm_io_cap=BLE_HS_IO_DISPLAY_ONLY;ble_hs_cfg.sm_mitm=1;ble_hs_cfg.sm_bonding=1;ble_hs_cfg.sm_our_key_dist=ble_hs_cfg.sm_their_key_dist=BLE_SM_PAIR_KEY_DIST_ENC|BLE_SM_PAIR_KEY_DIST_ID;ble_hs_cfg.sync_cb=ready;ble_store_config_init();nimble_port_freertos_init(host_task);}
