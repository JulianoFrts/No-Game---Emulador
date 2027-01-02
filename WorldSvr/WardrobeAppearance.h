#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* EP42 S2C 200: seven separate 21-byte visual records. Ghidra receiver
 * 0x140905678 maps each id via 0x14028dbf0; ids are not equipment indices. */
struct WardrobeAppearanceEntry { uint64_t serial, options; uint32_t duration; };
static inline int WardrobeAppearanceEquipmentSlot(unsigned id) {
    static const int slots[7] = {31,27,26,25,38,36,39};
    return id < 7 ? slots[id] : -1;
}
static inline int WardrobeAppearanceWrite(void *destination, size_t capacity,
                                           const struct WardrobeAppearanceEntry entries[7]) {
    if (!destination || !entries || capacity < 7u*21u) return 0;
    uint8_t *out = destination;
    for (unsigned i=0; i<7; i++, out+=21) {
        out[0]=(uint8_t)i;
        memcpy(out+1,&entries[i].serial,8);
        memcpy(out+9,&entries[i].options,8);
        memcpy(out+17,&entries[i].duration,4);
    }
    return 1;
}
