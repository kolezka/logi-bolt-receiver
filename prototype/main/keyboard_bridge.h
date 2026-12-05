#ifndef KEYBOARD_BRIDGE_H
#define KEYBOARD_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { KB_USB_BYTES = 16, KB_BOOT_BYTES = 8 };
/* True means the transport accepted and copied the frame before returning. */
typedef bool (*kb_send)(void *ctx, const uint8_t frame[KB_USB_BYTES]);

typedef struct {
    kb_send send;
    void *ctx;
    bool release_pending;
} kb_bridge;

typedef enum { KB_SENT, KB_BUSY, KB_INVALID, KB_SENT_WITH_UNMAPPED_KEYS } kb_result;

/* Single serialized caller. Only use with explicitly negotiated boot input. */
kb_result kb_on_boot(kb_bridge *bridge, const uint8_t *input, size_t size);
/* Cancel old-source input on disconnect. Retry kb_flush on USB readiness. */
bool kb_disconnect(kb_bridge *bridge);
bool kb_flush(kb_bridge *bridge);

#endif
