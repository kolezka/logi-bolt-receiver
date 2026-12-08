#include "marker.h"
#include <string.h>

bool has_test_marker(const uint8_t *data, size_t length)
{
    // Legacy advertising encodes a service UUID least significant byte first.
    static const uint8_t uuid[] = {0x4b,0x39,0x5f,0xf3,0x32,0xb2,0x77,0x9c,
                                   0xa4,0x47,0xb9,0xec,0x41,0x00,0x6f,0xbf};
    bool found = false;
    if (!data || length > 31) return false;
    while (length) {
        uint8_t n = *data++;
        length--;
        if (!n || n > length) return false;
        if (n == 1 + sizeof(uuid) && data[0] == 0x07 &&
            !memcmp(data + 1, uuid, sizeof(uuid))) found = true;
        data += n;
        length -= n;
    }
    return found;
}
