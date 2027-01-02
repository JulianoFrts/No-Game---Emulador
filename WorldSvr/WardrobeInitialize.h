#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* EP42 142: caller must supply the verified cursor after every preceding
 * variable block. OnInitialize's current builder finishes after quest records;
 * future builders must compute the client cursor rather than assume frame end.
 * The caller must provide distinct, valid catalog/owned IDs and keep the frame
 * unchanged while calling. Only an initially empty wardrobe block is supported.
 * Zero return means error and leaves the entire frame unchanged. */
typedef struct { uint32_t id, flags; } WardrobeInitOwned;
typedef struct { uint32_t index, ids[7]; } WardrobeInitPreset;
static inline uint32_t WardrobeInitRead32(const uint8_t *p) {
    uint32_t n; memcpy(&n,p,4); return n;
}
static inline void WardrobeInitWrite32(uint8_t *p,uint32_t v) { memcpy(p,&v,4); }
static inline uint32_t WardrobeInitializeAppend(uint8_t *frame, uint32_t length, uint32_t capacity,
        uint32_t cursor, const WardrobeInitOwned *owned, uint32_t owned_count,
        const WardrobeInitPreset *presets, uint32_t preset_count, uint32_t mileage) {
    uint16_t wire_length;
    if (!frame || length < 0x34c3U || capacity < length || length > 65535U ||
        cursor < 0x34c3U || cursor > length || (owned_count && !owned) ||
        (preset_count && !presets) || preset_count > 5 || owned_count > 8191) return 0;
    memcpy(&wire_length,frame+2,2);
    if (wire_length != length || WardrobeInitRead32(frame+0x301a) ||
        WardrobeInitRead32(frame+0x3022) || WardrobeInitRead32(frame+0x3026) ||
        WardrobeInitRead32(frame+0x302e)) return 0;
    for (uint32_t i=0;i<owned_count;i++) {
        if (!owned[i].id) return 0;
        for (uint32_t j=0;j<i;j++) if (owned[j].id==owned[i].id) return 0;
    }
    for (uint32_t i=0;i<preset_count;i++) {
        if (presets[i].index>=5) return 0;
        for (uint32_t j=0;j<i;j++) if (presets[j].index==presets[i].index) return 0;
        for (uint32_t j=0;j<7;j++) if (presets[i].ids[j]) {
            uint32_t k=0; while(k<owned_count && owned[k].id!=presets[i].ids[j]) k++;
            if (k==owned_count) return 0;
        }
    }
    uint32_t added=owned_count*8U+preset_count*32U;
    if (added > 65535U-length || added > capacity-length) return 0;
    memmove(frame+cursor+added,frame+cursor,length-cursor);
    uint8_t *out=frame+cursor;
    for (uint32_t i=0;i<owned_count;i++) {
        WardrobeInitWrite32(out,owned[i].id); WardrobeInitWrite32(out+4,owned[i].flags); out+=8;
    }
    for (uint32_t i=0;i<preset_count;i++) {
        WardrobeInitWrite32(out,presets[i].index);
        for (uint32_t j=0;j<7;j++) WardrobeInitWrite32(out+4+4*j,presets[i].ids[j]);
        out+=32;
    }
    WardrobeInitWrite32(frame+0x301a,owned_count);
    WardrobeInitWrite32(frame+0x301e,mileage);
    WardrobeInitWrite32(frame+0x3022,preset_count);
    wire_length=(uint16_t)(length+added); memcpy(frame+2,&wire_length,2);
    return length+added;
}
