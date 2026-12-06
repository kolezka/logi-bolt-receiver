#include <string.h>
#include "esp_check.h"
#include "esp_log.h"
#include "tinyusb.h"
#include "class/hid/hid_device.h"

#if !CONFIG_IDF_TARGET_ESP32S3 || CFG_TUD_HID != 1 || CONFIG_BT_ENABLED
#error "The passive probe requires ESP32-S3, one HID interface and Bluetooth disabled"
#endif

static const uint8_t keyboard_report_map[] = {
#include "reference_report.inc"
};
_Static_assert(sizeof(keyboard_report_map) == 67, "unexpected reference keyboard descriptor size");

static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN, 0, 100),
    TUD_HID_DESCRIPTOR(0, 4, HID_ITF_PROTOCOL_NONE, sizeof(keyboard_report_map), 0x81, 16, 1),
};
static const char *strings[] = {
    "\x09\x04", "Receiver research", "Passive S3 HID probe", "LAB-PROBE", "Keyboard descriptor only",
};

const uint8_t *tud_hid_descriptor_report_cb(uint8_t instance)
{
    return instance == 0 ? keyboard_report_map : NULL;
}

uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                               uint8_t *buffer, uint16_t requested)
{
    if (instance != 0 || id != 0 || type != HID_REPORT_TYPE_INPUT) return 0;
    uint16_t length = requested < 16 ? requested : 16;
    memset(buffer, 0, length);
    return length;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t id, hid_report_type_t type,
                           const uint8_t *buffer, uint16_t length)
{
    // The host can set keyboard LEDs, but the probe has no output hardware.
    (void)instance; (void)id; (void)type; (void)buffer; (void)length;
}

void app_main(void)
{
    const tinyusb_config_t usb = {
        .device_descriptor = NULL,
        .configuration_descriptor = configuration,
        .string_descriptor = strings,
        .string_descriptor_count = sizeof(strings) / sizeof(strings[0]),
        .external_phy = false,
    };
    ESP_ERROR_CHECK(tinyusb_driver_install(&usb));
    ESP_LOGI("passive_hid", "USB stack ready; no interrupt input producer");
}
