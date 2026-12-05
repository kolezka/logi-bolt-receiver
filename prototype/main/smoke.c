#include "keyboard_bridge.h"
#include <stdlib.h>
#include <string.h>
#include "esp_log.h"

static bool copy_frame(void *ctx, const uint8_t frame[KB_USB_BYTES]) {
    memcpy(ctx, frame, KB_USB_BYTES);
    return true;
}

void app_main(void) {
    uint8_t captured[KB_USB_BYTES] = {0};
    const uint8_t shift[KB_BOOT_BYTES] = {2};
    const uint8_t neutral[KB_USB_BYTES] = {0};
    kb_bridge bridge = {.send = copy_frame, .ctx = captured};
    if (kb_on_boot(&bridge, shift, sizeof shift) != KB_SENT || captured[0] != 2 ||
        !kb_disconnect(&bridge) || memcmp(captured, neutral, sizeof neutral) != 0) abort();
    ESP_LOGI("keyboard", "In-memory press and disconnect passed; no radio or USB transport");
}
