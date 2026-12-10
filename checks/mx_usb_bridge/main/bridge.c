#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "host/ble_sm.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "mbedtls/platform_util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "nvs_flash.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "tinyusb.h"
#include "class/hid/hid_device.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_SM_SC || CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS || !CONFIG_BT_NIMBLE_NVS_PERSIST
#error Require authenticated Secure Connections and a persistent store
#endif
#if CFG_TUD_HID != 1 || CONFIG_FREERTOS_HZ != 1000
#error Require one HID interface and a 1 ms tick
#endif

void ble_store_config_init(void);
static const char *tag = "mx_bridge";

/* ---------- USB side: standard boot keyboard, 8-byte reports without report ID ---------- */
static const uint8_t report_map[] = {TUD_HID_REPORT_DESC_KEYBOARD()};
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN, TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_HID_DESCRIPTOR(0, 4, HID_ITF_PROTOCOL_KEYBOARD, sizeof(report_map), 0x81, 8, 1),
};
static const char *strings[] = {"\x09\x04", "Receiver research", "S3 BLE keyboard bridge", "LAB-BRIDGE", "Keyboard"};
typedef struct { uint8_t r[8]; int64_t t_rx; } usb_item;
static QueueHandle_t usb_queue;

/* Diagnostics readable by the host with a feature GET_REPORT (ID 0), so tests need no UART.
 * Holds counters and the last stage only, never key data. */
enum { ST_BOOT = 1, ST_WAIT, ST_CONNECTED, ST_ENCRYPTED, ST_HID_FOUND, ST_SUBSCRIBED, ST_STOPPED };
static volatile struct {
    uint8_t version, stage, last_reason, fatal;
    uint16_t connects, enc_ok, notifies, bad_len, usb_sent, usb_failed, usb_unmounted, disconnects;
    uint8_t last_len, reserved[3];
} diag = {.version = 1, .stage = ST_BOOT};

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance) { return instance == 0 ? report_map : NULL; }
uint16_t tud_hid_get_report_cb(uint8_t i, uint8_t id, hid_report_type_t t, uint8_t *b, uint16_t n) {
    if (i != 0 || t != HID_REPORT_TYPE_FEATURE) { return 0; }
    uint16_t len = n < sizeof(diag) ? n : sizeof(diag);
    memcpy(b, (const void *)&diag, len);
    return len;
}
void tud_hid_set_report_cb(uint8_t i, uint8_t id, hid_report_type_t t, const uint8_t *b, uint16_t n) {}

static void push(const uint8_t r[8], int64_t t_rx) {
    usb_item it = {.t_rx = t_rx};
    memcpy(it.r, r, 8);
    if (xQueueSend(usb_queue, &it, 0) != pdTRUE) { ESP_LOGW(tag, "USB queue full; report dropped"); }
}

static void usb_task(void *arg) {
    usb_item it;
    for (;;) {
        xQueueReceive(usb_queue, &it, portMAX_DELAY);
        if (!tud_mounted()) { diag.usb_unmounted++; ESP_LOGW(tag, "USB not mounted; report dropped"); continue; }
        if (tud_suspended()) { tud_remote_wakeup(); }
        int waited = 0;
        while (!tud_hid_ready() && waited < 50) { vTaskDelay(1); waited++; }
        bool ok = tud_hid_report(0, it.r, 8);
        if (ok) { diag.usb_sent++; } else { diag.usb_failed++; }
        int keys = 0;
        for (int i = 2; i < 8; i++) { keys += it.r[i] != 0; }
        // Key codes are not logged: they are what the user typed.
        ESP_LOGI(tag, "USB %s mod=%02x keys=%d ble_to_usb_us=%lld", ok ? "sent" : "FAILED", it.r[0], keys,
                 esp_timer_get_time() - it.t_rx);
    }
}

/* ---------- BLE side: reconnect with the saved bond, subscribe to input report ID 1 ---------- */
static ble_addr_t peer;
static const ble_uuid16_t hid_uuid = BLE_UUID16_INIT(0x1812);
static bool fatal, pairing, prompted, tried;
static uint16_t svc_end, kb_val, kb_cccd;
enum { MAX_CHRS = 24 };
static struct { uint16_t def, val, end, cccd, ref; } chrs[MAX_CHRS];
static int nchr, cur;

/* Stop reason codes, mirrored in diag.last_reason. */
enum { R_PEER = 1, R_SEC, R_REPEAT, R_PASSKEY, R_ENC, R_DISC_START, R_NO_HID, R_MULTI_HID, R_CHR, R_DSC,
       R_NO_REPORT, R_CCCD_START, R_CCCD };
static void stop_code(uint16_t h, const char *reason, bool permanent, uint8_t code) {
    diag.last_reason = code;
    if (permanent) { diag.fatal = 1; diag.stage = ST_STOPPED; }
    fatal |= permanent;
    ESP_LOGW(tag, "%s", reason);
    ble_gap_terminate(h, BLE_ERR_REM_USER_CONN_TERM);
}

#define stop(h, reason, permanent) stop_code((h), (reason), (permanent), REASON_OF(reason))
static uint8_t reason_code(const char *r) {
    static const struct { const char *text; uint8_t code; } map[] = {
        {"peer identity not confirmed", R_PEER}, {"stored security unavailable or encryption not started", R_SEC},
        {"repeat pairing refused", R_REPEAT}, {"new passkey request refused", R_PASSKEY},
        {"authenticated bonded link not confirmed", R_ENC}, {"HID discovery could not start", R_DISC_START},
        {"HID service not found", R_NO_HID}, {"more than one HID service", R_MULTI_HID},
        {"characteristic discovery failed", R_CHR}, {"characteristic discovery could not start", R_CHR},
        {"descriptor discovery failed", R_DSC}, {"descriptor discovery could not start", R_DSC},
        {"keyboard input report (ID 1) not found", R_NO_REPORT}, {"CCCD write could not start", R_CCCD_START},
        {"input report subscription failed", R_CCCD},
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) { if (!strcmp(map[i].text, r)) { return map[i].code; } }
    return 0xff;
}
#define REASON_OF(r) reason_code(r)

static bool same_peer(const ble_addr_t *a) {
    return a->type <= 3 && peer.type <= 3 && (a->type & 1) == (peer.type & 1) && memcmp(a->val, peer.val, 6) == 0;
}

static void next_report(uint16_t h);
static uint8_t ref_id[MAX_CHRS], ref_type[MAX_CHRS];
static uint16_t chr_uuid[MAX_CHRS], proto_mode, report_map_handle, map_bytes;

static int cccd_written(uint16_t h, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) {
    if (err->status) { stop(h, "input report subscription failed", false); return 0; }
    ESP_LOGI(tag, "subscribed handle=%u uuid=%04x id=%u type=%u", chrs[cur].val, chr_uuid[cur], ref_id[cur], ref_type[cur]);
    cur++; next_report(h);
    return 0;
}

/* Host steps a HID-over-GATT host normally performs: MTU exchange, Report Map read,
 * Protocol Mode = Report. Some keyboards send nothing until they see them. */
static void finish(uint16_t h) {
    if (proto_mode) {
        static const uint8_t report_mode = 1;
        int rc = ble_gattc_write_no_rsp_flat(h, proto_mode, &report_mode, 1);
        ESP_LOGI(tag, "protocol mode set to report rc=%d", rc);
    } else {
        ESP_LOGI(tag, "no protocol mode characteristic");
    }
    if (!kb_val) { ESP_LOGW(tag, "keyboard input report (ID 1) not identified; logging all notifications"); }
    diag.stage = ST_SUBSCRIBED;
    ESP_LOGI(tag, "SUBSCRIBED keyboard input report handle=%u; bridge active", kb_val);
}

static int map_read(uint16_t h, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) {
    if (!err->status && attr) { map_bytes += OS_MBUF_PKTLEN(attr->om); return 0; }
    ESP_LOGI(tag, "report map read status=%d bytes=%u", err->status == BLE_HS_EDONE ? 0 : err->status, map_bytes);
    finish(h);
    return 0;
}

static int mtu_done(uint16_t h, const struct ble_gatt_error *err, uint16_t mtu, void *arg) {
    ESP_LOGI(tag, "MTU exchange status=%d mtu=%u", err->status, mtu);
    map_bytes = 0;
    if (!report_map_handle || ble_gattc_read_long(h, report_map_handle, 0, map_read, NULL)) { finish(h); }
    return 0;
}

static int ref_read(uint16_t h, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) {
    uint8_t ref[2] = {0};
    if (!err->status && attr && OS_MBUF_PKTLEN(attr->om) == 2 && !os_mbuf_copydata(attr->om, 0, 2, ref)) {
        ref_id[cur] = ref[0]; ref_type[cur] = ref[1];
    }
    if (ref_id[cur] == 1 && ref_type[cur] == 1) { kb_val = chrs[cur].val; kb_cccd = chrs[cur].cccd; diag.stage = ST_HID_FOUND; }
    // Subscribe every notifying input report, so the log shows where the keyboard really sends.
    static const uint8_t on[2] = {1, 0};
    if (chrs[cur].cccd && ref_type[cur] == 1) {
        if (ble_gattc_write_flat(h, chrs[cur].cccd, on, 2, cccd_written, NULL)) { stop(h, "CCCD write could not start", false); }
        return 0;
    }
    cur++; next_report(h);
    return 0;
}

static int dsc_found(uint16_t h, const struct ble_gatt_error *err, uint16_t chr_val, const struct ble_gatt_dsc *d, void *arg) {
    if (!err->status && d) {
        if (ble_uuid_cmp(&d->uuid.u, BLE_UUID16_DECLARE(0x2902)) == 0) { chrs[cur].cccd = d->handle; }
        if (ble_uuid_cmp(&d->uuid.u, BLE_UUID16_DECLARE(0x2908)) == 0) { chrs[cur].ref = d->handle; }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) { stop(h, "descriptor discovery failed", false); return 0; }
    if (chr_uuid[cur] == 0x2A4D && chrs[cur].ref && ble_gattc_read(h, chrs[cur].ref, ref_read, NULL) == 0) { return 0; }
    if (chr_uuid[cur] != 0x2A4D && chrs[cur].cccd) {
        // Boot keyboard input and other notifying characteristics: subscribe for diagnosis.
        static const uint8_t on[2] = {1, 0};
        if (ble_gattc_write_flat(h, chrs[cur].cccd, on, 2, cccd_written, NULL) == 0) { return 0; }
    }
    cur++; next_report(h);
    return 0;
}

static void next_report(uint16_t h) {
    if (cur >= nchr) {
        if (ble_gattc_exchange_mtu(h, mtu_done, NULL)) { mtu_done(h, &(struct ble_gatt_error){.status = -1}, 0, NULL); }
        return;
    }
    ref_id[cur] = ref_type[cur] = 0;
    if (chrs[cur].end <= chrs[cur].val) { cur++; next_report(h); return; }
    if (ble_gattc_disc_all_dscs(h, chrs[cur].val, chrs[cur].end, dsc_found, NULL)) { stop(h, "descriptor discovery could not start", false); }
}

static int chr_found(uint16_t h, const struct ble_gatt_error *err, const struct ble_gatt_chr *c, void *arg) {
    if (!err->status && c) {
        if (nchr > 0) { chrs[nchr - 1].end = c->def_handle - 1; }
        uint16_t u = c->uuid.u.type == BLE_UUID_TYPE_16 ? c->uuid.u16.value : 0;
        if (u == 0x2A4E) { proto_mode = c->val_handle; }
        if (u == 0x2A4B) { report_map_handle = c->val_handle; }
        if (nchr < MAX_CHRS) {
            bool notify = (c->properties & BLE_GATT_CHR_PROP_NOTIFY) != 0;
            chrs[nchr] = (typeof(chrs[0])){.def = c->def_handle, .val = notify ? c->val_handle : 0};
            chr_uuid[nchr] = u;
            nchr++;
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) { stop(h, "characteristic discovery failed", false); return 0; }
    if (nchr > 0) { chrs[nchr - 1].end = svc_end; }
    int keep = 0;  // keep only notifying characteristics
    for (int i = 0; i < nchr; i++) { if (chrs[i].val) { chr_uuid[keep] = chr_uuid[i]; chrs[keep++] = chrs[i]; } }
    nchr = keep; cur = 0;
    next_report(h);
    return 0;
}

static int svc_found(uint16_t h, const struct ble_gatt_error *err, const struct ble_gatt_svc *s, void *arg) {
    if (!err->status && s) {
        if (svc_end) { stop(h, "more than one HID service", true); return BLE_HS_EDONE; }
        svc_end = s->end_handle;
        nchr = 0;
        if (ble_gattc_disc_all_chrs(h, s->start_handle, s->end_handle, chr_found, NULL)) { stop(h, "characteristic discovery could not start", false); }
        return 0;
    }
    if (err->status == BLE_HS_EDONE && !svc_end) { stop(h, "HID service not found", true); }
    return 0;
}

static void start_connect(void);

static int event(struct ble_gap_event *ev, void *arg) {
    struct ble_gap_conn_desc desc;
    // Every link event except scan results, to see what the keyboard asks of us.
    if (ev->type != BLE_GAP_EVENT_DISC && ev->type != BLE_GAP_EVENT_NOTIFY_RX) { ESP_LOGI(tag, "gap event %d", ev->type); }
    if (ev->type == BLE_GAP_EVENT_SUBSCRIBE) {
        ESP_LOGI(tag, "keyboard subscribed to our handle=%u notify=%d", ev->subscribe.attr_handle, ev->subscribe.cur_notify);
    }
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        struct ble_hs_adv_fields f = {0};
        static const char name[] = "MX Keys Mini";
        if (!pairing || tried || ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) || !f.name ||
            f.name_len != sizeof(name) - 1 || memcmp(name, f.name, sizeof(name) - 1)) { break; }
        tried = true;
        uint8_t own; ble_addr_t addr = ev->disc.addr;
        ESP_LOGI(tag, "keyboard in pairing mode found; connecting");
        if (ble_gap_disc_cancel() || ble_hs_id_infer_auto(0, &own) || ble_gap_connect(own, &addr, 10000, NULL, event, NULL)) {
            ESP_LOGW(tag, "pairing connection not started"); tried = false;
        }
        break;
    }
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (pairing && !tried) { ESP_LOGW(tag, "keyboard not found in pairing mode; reset to retry"); }
        break;
    case BLE_GAP_EVENT_CONNECT: {
        if (pairing) {
            if (ev->connect.status) { ESP_LOGW(tag, "pairing connect failed status=%d; reset to retry", ev->connect.status); break; }
            diag.connects++; diag.stage = ST_CONNECTED;
            if (ble_gap_security_initiate(ev->connect.conn_handle)) { stop(ev->connect.conn_handle, "pairing not started", true); }
            break;
        }
        if (ev->connect.status) { start_connect(); break; }
        uint16_t h = ev->connect.conn_handle;
        diag.connects++; diag.stage = ST_CONNECTED;
        if (ble_gap_conn_find(h, &desc) || !same_peer(&desc.peer_id_addr)) { stop(h, "peer identity not confirmed", true); break; }
        struct ble_store_key_sec lookup = {.peer_addr = peer};
        struct ble_store_value_sec sec = {0};
        int rc = ble_store_read_peer_sec(&lookup, &sec);
        if (!rc && sec.ltk_present && sec.authenticated && sec.sc && sec.key_size == 16) {
            // Encryption-only API: a missing key must never start new pairing.
            rc = ble_gap_encryption_initiate(h, sec.key_size, sec.ltk, sec.ediv, sec.rand_num, sec.authenticated);
        } else { rc = -1; }
        mbedtls_platform_zeroize(&sec, sizeof(sec));
        if (rc) { stop(h, "stored security unavailable or encryption not started", true); }
        break;
    }
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        stop(ev->repeat_pairing.conn_handle, "repeat pairing refused", true); return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_PASSKEY_ACTION: {
        uint16_t h = ev->passkey.conn_handle;
        if (!pairing || prompted || ev->passkey.params.action != BLE_SM_IOACT_DISP) {
            stop(h, "new passkey request refused", true); break;
        }
        uint32_t n; do { n = esp_random(); } while (n >= 4294000000U);
        struct ble_sm_io io = {.action = BLE_SM_IOACT_DISP, .passkey = n % 1000000};
        prompted = true;
        // Shown only on the wired UART: the user types it on the keyboard, then Enter.
        printf("PAIRING PASSKEY: %06lu\n", (unsigned long)io.passkey); fflush(stdout);
        int irc = ble_sm_inject_io(h, &io);
        if (irc) { ESP_LOGW(tag, "inject rc=%d", irc); stop(h, "passkey action failed", true); }
        break;
    }
    case BLE_GAP_EVENT_ENC_CHANGE: {
        uint16_t h = ev->enc_change.conn_handle;
        if (ev->enc_change.status || ble_gap_conn_find(h, &desc) ||
            (pairing ? !prompted : !same_peer(&desc.peer_id_addr)) ||
            !desc.sec_state.encrypted || !desc.sec_state.authenticated || desc.sec_state.key_size != 16 ||
            (!pairing && !desc.sec_state.bonded)) {
            stop(h, "authenticated bonded link not confirmed", true); break;
        }
        if (pairing) { peer = desc.peer_id_addr; pairing = false; ESP_LOGI(tag, "PAIRED new authenticated bond"); }
        diag.enc_ok++; diag.stage = ST_ENCRYPTED;
        ESP_LOGI(tag, "ENCRYPTED authenticated link");
        svc_end = kb_val = kb_cccd = proto_mode = report_map_handle = 0;
        if (ble_gattc_disc_svc_by_uuid(h, &hid_uuid.u, svc_found, NULL)) { stop(h, "HID discovery could not start", false); }
        break;
    }
    case BLE_GAP_EVENT_NOTIFY_RX: {
        int64_t t = esp_timer_get_time();
        diag.notifies++;
        diag.last_len = (uint8_t)OS_MBUF_PKTLEN(ev->notify_rx.om);
        // Handle and length only; the payload is what the user typed.
        ESP_LOGI(tag, "NOTIFY handle=%u len=%u%s", ev->notify_rx.attr_handle, diag.last_len,
                 ev->notify_rx.attr_handle == kb_val ? " (keyboard report)" : "");
        if (!kb_val || ev->notify_rx.attr_handle != kb_val) { break; }
        uint8_t in[7];
        if (OS_MBUF_PKTLEN(ev->notify_rx.om) != 7 || os_mbuf_copydata(ev->notify_rx.om, 0, 7, in)) {
            diag.bad_len++;
            ESP_LOGW(tag, "unexpected keyboard report length %d", OS_MBUF_PKTLEN(ev->notify_rx.om)); break;
        }
        // BLE report 1: modifiers + six key bytes, no reserved byte. USB boot report adds it.
        uint8_t out[8] = {in[0], 0, in[1], in[2], in[3], in[4], in[5], in[6]};
        push(out, t);
        break;
    }
    case BLE_GAP_EVENT_DISCONNECT: {
        static const uint8_t released[8] = {0};
        ESP_LOGI(tag, "disconnected reason=%d", ev->disconnect.reason);
        diag.disconnects++;
        if (!fatal) { diag.stage = ST_WAIT; }
        kb_val = 0;
        push(released, esp_timer_get_time());  // never leave a key held on the host
        if (pairing) { ESP_LOGW(tag, "pairing did not complete; reset to retry"); }
        else if (fatal) { ESP_LOGW(tag, "stopped after a security failure; reset to retry"); }
        else { start_connect(); }
        break;
    }
    }
    return 0;
}

static void start_connect(void) {
    uint8_t own;
    if (ble_hs_id_infer_auto(0, &own) || ble_gap_connect(own, &peer, BLE_HS_FOREVER, NULL, event, NULL)) {
        ESP_LOGW(tag, "reconnect could not start");
    }
}

static void ready(void) {
    static bool ran;
    if (ran) { return; }
    ran = true;
    ble_addr_t peers[2]; int n = 0;
    if (ble_hs_util_ensure_addr(0)) { ESP_LOGW(tag, "no usable address"); return; }
    if (ble_store_util_bonded_peers(peers, &n, 2) || n > 1) { ESP_LOGW(tag, "unexpected saved pairings; stopped"); return; }
    if (n == 0) {
        // Fresh store: pair once with a displayed passkey, then bridge in the same connection.
        struct ble_gap_disc_params params = {.passive = 0, .filter_duplicates = 0};
        uint8_t own;
        pairing = true;
        if (ble_hs_id_infer_auto(0, &own) || ble_gap_disc(own, 180000, &params, event, NULL)) { ESP_LOGW(tag, "scan failed"); return; }
        ESP_LOGI(tag, "PAIRING scanning 180 s for MX Keys Mini in pairing mode");
        return;
    }
    peer = peers[0];
    start_connect();
    diag.stage = ST_WAIT;
    ESP_LOGI(tag, "READY waiting for saved keyboard");
}

static void host_task(void *arg) { nimble_port_run(); nimble_port_freertos_deinit(); }

void app_main(void) {
    usb_queue = xQueueCreate(32, sizeof(usb_item));
    const tinyusb_config_t usb = {
        .device_descriptor = NULL, .configuration_descriptor = configuration,
        .string_descriptor = strings, .string_descriptor_count = sizeof(strings) / sizeof(strings[0]),
        .external_phy = false,
    };
    ESP_ERROR_CHECK(tinyusb_driver_install(&usb));
    xTaskCreate(usb_task, "usb_out", 4096, NULL, 6, NULL);
    ESP_ERROR_CHECK(nvs_flash_init()); ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_DISPLAY_ONLY; ble_hs_cfg.sm_mitm = 1; ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    // A normal host exposes GAP and GATT services; the keyboard may query them before sending input.
    ble_svc_gap_init(); ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_svc_gap_device_name_set("S3 receiver"));
    ble_hs_cfg.sync_cb = ready; ble_store_config_init(); nimble_port_freertos_init(host_task);
}
