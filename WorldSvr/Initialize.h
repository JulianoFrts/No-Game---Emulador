#pragma once
#include "ClientProtocol.h"
#include <stddef.h>

/* Version 681 S2C142: receiver 0x140904510 -> 0x14088d5a8.
 * Offsets checked against a complete 16421-byte official frame (20261028-142641).
 * Translate our own state; never replay the captured account or session. */
#define EP42_INITIALIZE_PREFIX_SIZE 0x34c3U

static inline UInt32 Ep42TranslateInitialize(const S2C_DATA_INITIALIZE *Source, UInt32 Length,
                                            UInt8 *Destination, UInt32 Capacity) {
    _Static_assert(sizeof(struct _RTItemSlot)==30,"item wire size");
    _Static_assert(sizeof(struct _RTSkillSlot)==5,"skill wire size");
    _Static_assert(sizeof(struct _RTQuickSlot)==4,"quick slot wire size");
    _Static_assert(offsetof(S2C_DATA_INITIALIZE,EquipmentSlotCount)==0x356,"shared prefix boundary");
    if (Length < sizeof(*Source) || Source->Signature.Length != Length ||
        Source->NameLength < 2 || Source->NameLength > MAX_CHARACTER_NAME_LENGTH+1 ||
        Source->EquipmentSlotCount > 51 || Source->InventorySlotCount > 702 ||
        Source->SkillSlotCount > 628 || Source->QuickSlotCount > 628 || Source->QuestSlotCount > 20)
        return 0;
    /* These arrays are not emitted by the current EP35 initializer. Refuse a future
     * nonempty unsupported block instead of silently misaligning subsequent data. */
    if (Source->MercenaryCount || Source->UnknownCount1 || Source->UnknownCount2 ||
        Source->EssenceAbilityCount || Source->BlendedAbilityCount || Source->PremiumServiceCount ||
        Source->BlessingBeadCount || Source->EquipmentAppearanceCount || Source->InventoryAppearanceCount)
        return 0;
    UInt32 NameBytes=Source->NameLength-1;
    UInt32 Minimum=sizeof(*Source)+NameBytes+30U*(Source->EquipmentSlotCount+Source->InventorySlotCount)+
        5U*Source->SkillSlotCount+4U*Source->QuickSlotCount+7U*Source->QuestSlotCount;
    if (Length < Minimum) return 0;
    UInt32 TailLength=Length-sizeof(*Source);
    UInt32 ResultLength=EP42_INITIALIZE_PREFIX_SIZE+TailLength;
    if (ResultLength > Capacity || ResultLength > 65535) return 0;
    const UInt8 *Tail=(const UInt8*)Source+sizeof(*Source);
    const UInt8 *Cursor=Tail+NameBytes;
    for (UInt32 i=0;i<Source->EquipmentSlotCount+Source->InventorySlotCount;i++) {
        struct _RTItemSlot Slot;memcpy(&Slot,Cursor,30);Cursor+=30;
        if (Slot.SlotIndex >= (i<Source->EquipmentSlotCount ? 51 : 702)) return 0;
    }
    for (UInt32 i=0;i<Source->SkillSlotCount;i++) {
        struct _RTSkillSlot Slot;memcpy(&Slot,Cursor,5);Cursor+=5;
        if (Slot.Index>=628) return 0;
    }
    for (UInt32 i=0;i<Source->QuickSlotCount;i++) {
        struct _RTQuickSlot Slot;memcpy(&Slot,Cursor,4);Cursor+=4;
        if (Slot.SlotIndex>=628) return 0;
    }
    memset(Destination,0,ResultLength);
    memcpy(Destination,Source,0x356);
    ((PacketRef)Destination)->Length=(UInt16)ResultLength;
    Destination[0x356]=(UInt8)Source->EquipmentSlotCount;
    UInt16 Count=(UInt16)Source->InventorySlotCount;memcpy(Destination+0x35f,&Count,2);
    Count=Source->SkillSlotCount;memcpy(Destination+0x363,&Count,2);
    Count=Source->QuickSlotCount;memcpy(Destination+0x365,&Count,2);
    /* Receptor 0x14088D5A8: sub_140610A28(AP u16 +0x3bd, AXP u64 +0x3bf); +0x3bb e outro campo (39984 no oficial). Oficial
     * 20261031 (4 capturas S2C 142): +0x3bd = 700, +0x3bf = 9.999.999. Com o AP em +0x3bb o cliente entrava com AP 0 (08/11). */
    Count=Source->AP;memcpy(Destination+0x3bd,&Count,2);
    UInt64 AbilityExp=Source->Axp;memcpy(Destination+0x3bf,&AbilityExp,8);
    Destination[0x3d0]=(UInt8)Source->QuestSlotCount;
    /* EP42 separates the last 128 flag bytes from each first 512-byte block. */
    memcpy(Destination+0x3d2,Source->QuestFlagInfo.Flags,512);
    memcpy(Destination+0x5d2,Source->DungeonFlagInfo.Flags,512);
    memcpy(Destination+0x7d2,Source->QuestFlagInfo.Flags+512,128);
    memcpy(Destination+0x852,Source->DungeonFlagInfo.Flags+512,128);
    /* Client 681 parser 0x14088fe6d..88fe8c -> 0x1402d7384:
     * u16 level, u64 EXP, u16 unspent points. Mastery array stays empty. */
    memcpy(Destination+0x21ba,&Source->OverlordLevel,2);
    memcpy(Destination+0x21bc,&Source->OverlordExp,8);
    memcpy(Destination+0x21c4,&Source->OverlordPoint,2);
    Destination[0x21c6]=(UInt8)Source->OverlordMasteryCount;
    /* Arcane Gems: the client keeps them in dword_1410C5904, read from +0x21a8 (official capture 20261031-185045 with 8 gems shows 8 here). */
    UInt32 Gems=Source->ForceGem>0xffffffffULL?0xffffffffU:(UInt32)Source->ForceGem;memcpy(Destination+0x21a8,&Gems,4);
    /* 0x14089005a..890077 -> ForceWing parser consumes full 136 bytes:
     * Grade, Level, Exp, RegisteredMaterials, Presets, TrainingPoints, Counts, ArrivalSkills, UnlockFlags */
    _Static_assert(sizeof(Source->ForceWingInfo)==136,"ForceWingInfo wire size must be 136 bytes");
    memcpy(Destination+0x21d0,&Source->ForceWingInfo,136);
    /* Empty feature records still require valid keys: native map::at throws for
     * key zero at 0x1408914ba / 0x140891598. No progression is fabricated. */
    for (UInt32 i=0;i<5;i++) {
        Destination[0x319c+i*22]=(UInt8)(i+1);
        Destination[0x319d+i*22]=1;
    }
    for (UInt32 i=0;i<4;i++) Destination[0x320a+i*13]=(UInt8)(i+1);
    for (UInt32 i=0;i<3;i++) memset(Destination+0x325a+i*174,0xff,8);
    Destination[0x34c2]=Source->NameLength;
    memcpy(Destination+EP42_INITIALIZE_PREFIX_SIZE,Tail,TailLength);
    /* Defensive duration sanitizer: items with raw duration 31 (without 31 << 27) are parsed
     * by EP42 client as Year 31, Month 0 (invalid date) and cause client disconnect. */
    struct _RTItemSlot* Items = (struct _RTItemSlot*)(Destination + EP42_INITIALIZE_PREFIX_SIZE + NameBytes);
    for (UInt32 i = 0; i < Source->EquipmentSlotCount + Source->InventorySlotCount; i++) {
        if (Items[i].ItemDuration.Serial == 31) {
            Items[i].ItemDuration.Serial = 0xF8000000;
        }
    }
    return ResultLength;
}
