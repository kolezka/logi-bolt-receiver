#include <stdbool.h>
#include <stdlib.h>
#include "esp_log.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "sdkconfig.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || !CONFIG_BT_NIMBLE_ROLE_CENTRAL || !CONFIG_BT_NIMBLE_SECURITY_ENABLE || !CONFIG_BT_NIMBLE_SM_SC
#error "This probe requires ESP32-S3 with central and LE Secure Connections enabled"
#endif
#if CONFIG_BT_NIMBLE_SM_SC_ONLY != 1 || CONFIG_BT_NIMBLE_SM_LVL != 4 || CONFIG_BT_NIMBLE_SM_LEGACY || CONFIG_BT_NIMBLE_SM_SC_DEBUG_KEYS
#error "This probe requires SC-only level 4, with legacy pairing and debug keys disabled"
#endif

// These are necessary link properties, not proof of peer identity or of a Bolt bond.
static bool has_link_properties(const volatile struct ble_gap_sec_state *s) {
    return s->encrypted && s->authenticated && s->bonded && s->key_size == 16;
}

void app_main(void) {
    if (!ble_hs_cfg.sm_sc || !ble_hs_cfg.sm_sc_only || ble_hs_cfg.sm_sec_lvl != 4) abort();
    struct ble_gap_sec_state good = {.encrypted = 1, .authenticated = 1, .bonded = 1, .key_size = 16};
    if (!has_link_properties(&good)) abort();
    struct ble_gap_sec_state probe = good;
    probe.encrypted = 0;
    if (has_link_properties(&probe)) abort();
    probe = good;
    probe.authenticated = 0;
    if (has_link_properties(&probe)) abort();
    probe = good;
    probe.bonded = 0;
    if (has_link_properties(&probe)) abort();
    probe = good;
    probe.key_size = 15;
    if (has_link_properties(&probe)) abort();
    ESP_LOGI("profile", "SC-only configuration and synthetic link checks passed; radio not started");
}
