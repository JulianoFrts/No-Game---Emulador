#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Empty S2C 3046, observed in the official 681 capture. Only use while
 * custom names have no server-side storage: the client clears its list. */
static inline size_t WardrobeNamesEmpty(uint8_t *out, size_t capacity) {
    static const uint8_t frame[10] = {0xe2,0xb7,0x0a,0x00,0xe6,0x0b,0,0,0,0};
    if (!out || capacity < sizeof(frame)) return 0;
    memcpy(out,frame,sizeof(frame));
    return sizeof(frame);
}
