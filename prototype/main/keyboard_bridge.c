#include "keyboard_bridge.h"

bool kb_flush(kb_bridge *bridge) {
    static const uint8_t neutral[KB_USB_BYTES] = {0};
    if (bridge->release_pending) {
        if (!bridge->send(bridge->ctx, neutral)) return false;
        bridge->release_pending = false;
    }
    return true;
}

bool kb_disconnect(kb_bridge *bridge) {
    bridge->release_pending = true;
    return kb_flush(bridge);
}

kb_result kb_on_boot(kb_bridge *bridge, const uint8_t *input, size_t size) {
    if (!input || size != KB_BOOT_BYTES || input[1] != 0) return KB_INVALID;
    uint8_t frame[KB_USB_BYTES] = {input[0]};
    bool unmapped = false;
    for (size_t i = 2; i < size; i++) {
        unsigned usage = input[i], bit;
        if (!usage) continue;
        if (usage < 4) return KB_INVALID; /* ErrorRollOver, POSTFail or ErrorUndefined. */
        if (usage <= 0x73) bit = usage - 4;
        else if (usage >= 0x87 && usage <= 0x8b) bit = 112 + usage - 0x87;
        else if (usage >= 0x90 && usage <= 0x92) bit = 117 + usage - 0x90;
        else { unmapped = true; continue; }
        frame[1 + bit / 8] |= (uint8_t)(1u << (bit % 8));
    }
    if (!kb_flush(bridge) || !bridge->send(bridge->ctx, frame)) return KB_BUSY;
    return unmapped ? KB_SENT_WITH_UNMAPPED_KEYS : KB_SENT;
}
