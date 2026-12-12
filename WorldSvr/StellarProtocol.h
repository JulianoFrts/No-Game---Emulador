#pragma once
#include "RuntimeLib/StellarLink.h"
#include <stdint.h>
#include <string.h>

static inline uint16_t StellarRead16(const uint8_t* p) { return (uint16_t)p[0] | (uint16_t)p[1]<<8; }
static inline uint32_t StellarRead32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static inline void StellarWrite16(uint8_t* p, uint16_t v) { p[0]=(uint8_t)v; p[1]=(uint8_t)(v>>8); }
static inline void StellarWrite32(uint8_t* p, uint32_t v) {
    for (unsigned i=0;i<4;i++) p[i]=(uint8_t)(v>>(i*8));
}
static inline void StellarEncodeSlot(uint8_t* p, const struct _RTStellarLinkSlot* s) {
    p[0]=s->Group; p[1]=s->Line; p[2]=s->Slot; p[3]=s->Grade;
    StellarWrite32(p+4,s->ForceID); StellarWrite32(p+8,(uint32_t)s->Value); StellarWrite32(p+12,s->ValueType);
}
static inline void StellarDecodeSlot(const uint8_t* p, struct _RTStellarLinkSlot* s) {
    s->Group=p[0];s->Line=p[1];s->Slot=p[2];s->Grade=p[3];
    s->ForceID=StellarRead32(p+4);s->Value=(int32_t)StellarRead32(p+8);s->ValueType=StellarRead32(p+12);
}

/* Existing IDA dump: 0x140245668 (2936), 0x14024554C (2937).
 * Count is a u32, followed by that many u16 inventory slots. */
static inline int StellarParseRequest(const void* data, size_t length, struct _RTStellarLinkRequest* result) {
    if (!data || !result || length<18 || length>65535) return 0;
    const uint8_t* b=data;
    uint16_t command=StellarRead16(b+8);
    if (StellarRead16(b)!=0xb7e2 || StellarRead16(b+2)!=length || (command!=2936 && command!=2937)) return 0;
    size_t prefix=command==2936 ? 21 : 18;
    if (length<prefix) return 0;
    uint32_t count=StellarRead32(b+(command==2936 ? 17 : 14));
    if (!count || count>RUNTIME_INVENTORY_TOTAL_SIZE || length!=prefix+2*count) return 0;
    struct _RTStellarLinkRequest next={0};
    next.Transform=command==2937; next.Group=b[10];next.Line=b[11];next.Slot=b[12];
    if (next.Transform) next.Grade=b[13]; else next.MaterialCount=StellarRead32(b+13);
    next.MaterialSlotCount=count;
    for (uint32_t i=0;i<count;i++) {
        next.MaterialSlots[i]=StellarRead16(b+prefix+2*i);
        if (next.MaterialSlots[i]>=RUNTIME_INVENTORY_TOTAL_SIZE) return 0;
        for (uint32_t j=0;j<i;j++) if (next.MaterialSlots[j]==next.MaterialSlots[i]) return 0;
    }
    *result=next;return 1;
}

static inline size_t StellarBuildResponse(void* data, size_t capacity, uint16_t command,
    const struct _RTStellarLinkSlot* slot, uint32_t error) {
    if (!data || !slot || capacity<26 || (command!=2936 && command!=2937)) return 0;
    uint8_t* b=data;StellarWrite16(b,0xb7e2);StellarWrite16(b+2,26);StellarWrite16(b+4,command);
    StellarEncodeSlot(b+6,slot);StellarWrite32(b+22,error);return 26;
}

/* Reader 0x14088D5A8: count +11934, records of 16 bytes before the
 * wardrobe records. Caller must pass the cursor after all preceding blocks. */
static inline uint32_t StellarWriteInitialize(uint8_t* frame, uint32_t length, uint32_t capacity,
    uint32_t cursor, const struct _RTStellarLinkSlot* slots, uint32_t count) {
    if (!frame || length<0x34c3 || length>65535 || capacity<length || cursor<0x34c3 || cursor>length ||
        count>RUNTIME_STELLAR_MAX_SLOTS || (count && !slots) || frame[11934] || StellarRead16(frame+2)!=length ||
        16*count>capacity-length || 16*count>65535-length) return 0;
    for (uint32_t i=0;i<count;i++) {
        if (!slots[i].Group || !slots[i].Line || !slots[i].Grade || !slots[i].ForceID) return 0;
        for (uint32_t j=0;j<i;j++) if (slots[i].Group==slots[j].Group && slots[i].Line==slots[j].Line && slots[i].Slot==slots[j].Slot) return 0;
    }
    memmove(frame+cursor+16*count,frame+cursor,length-cursor);
    for (uint32_t i=0;i<count;i++) StellarEncodeSlot(frame+cursor+16*i,&slots[i]);
    frame[11934]=(uint8_t)count;StellarWrite16(frame+2,(uint16_t)(length+16*count));return length+16*count;
}

static inline uint64_t StellarRead64(const uint8_t* p) {
    return (uint64_t)StellarRead32(p) | ((uint64_t)StellarRead32(p + 4) << 32);
}

static inline void StellarWrite64(uint8_t* p, uint64_t v) {
    StellarWrite32(p, (uint32_t)v);
    StellarWrite32(p + 4, (uint32_t)(v >> 32));
}

static inline void StellarForceEncodePresets(uint8_t* dst, const struct _RTStellarForceInfo* info) {
    for (uint32_t p = 0; p < RUNTIME_STELLAR_FORCE_PRESET_COUNT; p++) {
        for (uint32_t s = 0; s < RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS; s++) {
            uint8_t* cell = dst + (p * RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS + s) * 24;
            StellarWrite64(cell + 0, info->Presets[p][s].ItemID);
            StellarWrite64(cell + 8, info->Presets[p][s].ItemSerial);
            StellarWrite64(cell + 16, info->Presets[p][s].ItemOptions);
        }
    }
}

static inline void StellarForceDecodePresets(const uint8_t* src, struct _RTStellarForceInfo* info) {
    for (uint32_t p = 0; p < RUNTIME_STELLAR_FORCE_PRESET_COUNT; p++) {
        for (uint32_t s = 0; s < RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS; s++) {
            const uint8_t* cell = src + (p * RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS + s) * 24;
            info->Presets[p][s].ItemID = StellarRead64(cell + 0);
            info->Presets[p][s].ItemSerial = StellarRead64(cell + 8);
            info->Presets[p][s].ItemOptions = StellarRead64(cell + 16);
        }
    }
}

static inline void StellarForceEncodeBuffSlots(uint8_t* dst, const struct _RTStellarForceInfo* info) {
    for (uint32_t b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) {
        dst[3 * b + 0] = (uint8_t)b;
        dst[3 * b + 1] = info->BuffSlots[b].OptionID;
        dst[3 * b + 2] = info->BuffSlots[b].OptionGrade;
    }
}

static inline void StellarForceDecodeBuffSlots(const uint8_t* src, struct _RTStellarForceInfo* info) {
    for (uint32_t b = 0; b < RUNTIME_STELLAR_FORCE_BUFF_SLOTS; b++) {
        info->BuffSlots[b].Slot = src[3 * b + 0];
        info->BuffSlots[b].OptionID = src[3 * b + 1];
        info->BuffSlots[b].OptionGrade = src[3 * b + 2];
    }
}

/* Reader 0x14088D5A8:
 * +11935: ActivePreset (u32)
 * +11939..12178: 2 presets x 5 slots x 24B (240B)
 * +12179..12223: 15 buff slots x 3B (45B) */
static inline int StellarForceWriteInitialize(uint8_t* frame, uint32_t length, const struct _RTStellarForceInfo* info) {
    if (!frame || !info || length < 0x34c3 || info->ActivePreset >= RUNTIME_STELLAR_FORCE_PRESET_COUNT) return 0;
    StellarWrite32(frame + 11935, info->ActivePreset);
    StellarForceEncodePresets(frame + 11939, info);
    StellarForceEncodeBuffSlots(frame + 12179, info);
    return 1;
}

static inline int StellarForceParseSlotMaterialRequest(
    const void* data, size_t length, uint16_t expectedCommand,
    uint16_t* outTargetSlot, uint32_t* outMatCount, uint16_t* outMatSlots
) {
    if (!data || !outTargetSlot || !outMatCount || !outMatSlots || length < 18 || length > 65535) return 0;
    const uint8_t* b = (const uint8_t*)data;
    if (StellarRead16(b) != 0xb7e2 || StellarRead16(b + 2) != length || StellarRead16(b + 8) != expectedCommand) return 0;
    uint16_t targetSlot = StellarRead16(b + 10);
    uint32_t count = StellarRead32(b + 12);
    if (!count || count > RUNTIME_INVENTORY_TOTAL_SIZE || length != 16 + 2 * (size_t)count) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint16_t slot = StellarRead16(b + 16 + 2 * i);
        if (slot >= RUNTIME_INVENTORY_TOTAL_SIZE) return 0;
        for (uint32_t j = 0; j < i; j++) if (outMatSlots[j] == slot) return 0;
        outMatSlots[i] = slot;
    }
    *outTargetSlot = targetSlot;
    *outMatCount = count;
    return 1;
}

static inline int StellarForceParseEquipRequest(
    const void* data, size_t length, uint16_t expectedCommand,
    uint32_t* outPreset, uint16_t* outCrystalSlot, uint16_t* outInventorySlot
) {
    if (!data || !outPreset || !outCrystalSlot || !outInventorySlot || length != 18) return 0;
    const uint8_t* b = (const uint8_t*)data;
    if (StellarRead16(b) != 0xb7e2 || StellarRead16(b + 2) != 18 || StellarRead16(b + 8) != expectedCommand) return 0;
    *outPreset = StellarRead32(b + 10);
    *outCrystalSlot = StellarRead16(b + 14);
    *outInventorySlot = StellarRead16(b + 16);
    return 1;
}

static inline int StellarForceParsePresetSwitchRequest(const void* data, size_t length, uint32_t* outPreset) {
    if (!data || !outPreset || length != 14) return 0;
    const uint8_t* b = (const uint8_t*)data;
    if (StellarRead16(b) != 0xb7e2 || StellarRead16(b + 2) != 14 || StellarRead16(b + 8) != 3103) return 0;
    *outPreset = StellarRead32(b + 10);
    return 1;
}

static inline size_t StellarForceBuildCraftResponse(void* data, size_t capacity, uint8_t result, uint64_t newItemOptions) {
    if (!data || capacity < 15) return 0;
    uint8_t* b = (uint8_t*)data;
    StellarWrite16(b, 0xb7e2);
    StellarWrite16(b + 2, 15);
    StellarWrite16(b + 4, 3064);
    b[6] = result;
    StellarWrite64(b + 7, newItemOptions);
    return 15;
}

static inline size_t StellarForceBuildBuffRollResponse(
    void* data, size_t capacity, uint8_t result, const struct _RTStellarForceBuffSlot* buff
) {
    if (!data || !buff || capacity < 10) return 0;
    uint8_t* b = (uint8_t*)data;
    StellarWrite16(b, 0xb7e2);
    StellarWrite16(b + 2, 10);
    StellarWrite16(b + 4, 3065);
    b[6] = result;
    b[7] = buff->Slot;
    b[8] = buff->OptionID;
    b[9] = buff->OptionGrade;
    return 10;
}

static inline size_t StellarForceBuildResultResponse(void* data, size_t capacity, uint16_t command, uint8_t result) {
    if (!data || capacity < 7 || (command != 3066 && command != 3067 && command != 3068 && command != 3103)) return 0;
    uint8_t* b = (uint8_t*)data;
    StellarWrite16(b, 0xb7e2);
    StellarWrite16(b + 2, 7);
    StellarWrite16(b + 4, command);
    b[6] = result;
    return 7;
}
