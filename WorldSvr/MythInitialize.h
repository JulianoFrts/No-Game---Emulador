#pragma once

#include "ClientProtocol.h"
#include <string.h>

/* Bloco Myth no S2C 142 EP42 (681), receptor 0x1408907cf..0x140890b78:
 * +0x2fc0 (12224): i32 RebirthCount
 * +0x2fc4 (12228): i32 HolyPower
 * +0x2fc8 (12232): i32 Level ([g_Char+0x369c], define badge "Mlv.")
 * +0x2fcc (12236): u64 Exp ([MythMgr+0x170])
 * +0x2fd4 (12244): i32 Points ([MythMgr+0x168])
 * +0x2fd8 (12248): u8  UnlockedLockGroup ([MythMgr+0x188])
 * +0x2fd9..0x2fe8 : slot de restauracao 16B ([MythMgr+0x18c], mesmo formato dos slots)
 * +0x2fe9 (12265): u8  SlotCount -> consome SlotCount * 16B de [rsp+0x40] antes do NewbieSupport
 * +0x2fea (12266): i32 StigmaGrade ([MythMgr+0x178])
 * +0x2fee (12270): i32 StigmaExp ([MythMgr+0x180])
 * Registro de slot 16B: [0]=Page [1]=Slot [2]=Tier [3]=Grade +4 ForceID +8 Value +12 ValueType */
static inline UInt32 MythWriteInitialize(
    RTRuntimeDataContextRef Context,
    const struct _RTCharacterMythInfo* Myth,
    UInt8* Frame,
    UInt32 Length,
    UInt32 Capacity
) {
    if (!Myth || !Frame || Length < 0x34c3U || Length > 65535U || Capacity < Length) return Length;
    if (Myth->Level < 1) return Length;

    Int32 RebirthCount = (Int32)Myth->RebirthCount;
    Int32 HolyPower = Myth->HolyPower;
    Int32 Level = (Int32)Myth->Level;
    UInt64 Exp = Myth->Exp;
    Int32 Points = Myth->Points;
    Int32 StigmaGrade = (Int32)Myth->StigmaGrade;
    Int32 StigmaExp = Myth->StigmaExp;

    memcpy(Frame + 0x2fc0, &RebirthCount, sizeof(Int32));
    memcpy(Frame + 0x2fc4, &HolyPower, sizeof(Int32));
    memcpy(Frame + 0x2fc8, &Level, sizeof(Int32));
    memcpy(Frame + 0x2fcc, &Exp, sizeof(UInt64));
    memcpy(Frame + 0x2fd4, &Points, sizeof(Int32));
    Frame[0x2fd8] = Myth->UnlockedLockGroup;
    memset(Frame + 0x2fd9, 0, 16);
    if (Myth->HasRestoreSlot && Myth->RestoreSlot.Grade > 0) {
        const struct _RTMythSlot* Saved = &Myth->RestoreSlot;
        Int32 SavedForce = (Int32)Saved->ForceID;
        Int32 SavedValue = Saved->Value;
        Int32 SavedType = RTCharacterGetMythSlotValueType(Context, Saved->SlotIndex, Saved->ForceID);
        Frame[0x2fd9] = Saved->PageIndex;
        Frame[0x2fd9 + 1] = Saved->SlotIndex;
        Frame[0x2fd9 + 2] = Saved->Tier;
        Frame[0x2fd9 + 3] = Saved->Grade;
        memcpy(Frame + 0x2fd9 + 4, &SavedForce, sizeof(Int32));
        memcpy(Frame + 0x2fd9 + 8, &SavedValue, sizeof(Int32));
        memcpy(Frame + 0x2fd9 + 12, &SavedType, sizeof(Int32));
    }
    memcpy(Frame + 0x2fea, &StigmaGrade, sizeof(Int32));
    memcpy(Frame + 0x2fee, &StigmaExp, sizeof(Int32));

    UInt32 AvailableBytes = MIN(65535U, Capacity) - Length;
    UInt32 MaxSlots = AvailableBytes / 16U;
    UInt32 SlotCount = (UInt32)MIN((UInt32)Myth->SlotCount, (UInt32)RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT);
    if (SlotCount > MaxSlots) SlotCount = MaxSlots;

    Frame[0x2fe9] = (UInt8)SlotCount;

    for (UInt32 Index = 0; Index < SlotCount; Index++) {
        const struct _RTMythSlot* Slot = &Myth->Slots[Index];
        UInt8* Out = Frame + Length + Index * 16U;
        Int32 ForceID = (Int32)Slot->ForceID;
        Int32 Value = Slot->Value;
        Int32 ValueType = RTCharacterGetMythSlotValueType(Context, Slot->SlotIndex, Slot->ForceID);

        Out[0] = Slot->PageIndex;
        Out[1] = Slot->SlotIndex;
        Out[2] = Slot->Tier;
        Out[3] = Slot->Grade;
        memcpy(Out + 4, &ForceID, sizeof(Int32));
        memcpy(Out + 8, &Value, sizeof(Int32));
        memcpy(Out + 12, &ValueType, sizeof(Int32));
    }

    UInt32 NewLength = Length + SlotCount * 16U;
    ((PacketRef)Frame)->Length = (UInt16)NewLength;
    return NewLength;
}
