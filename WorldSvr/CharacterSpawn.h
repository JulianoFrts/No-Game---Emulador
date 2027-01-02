#pragma once
#include "ClientProtocol.h"
#include "WardrobeAppearance.h"
#include "BattleMode.h"

/* Costume (visual) slots are not part of this equipment list: the official player record keeps them in separate sections (not captured
 * yet), and sending them here made a worn costume (e.g. the panda suit) replace the whole armor look. */
static inline Bool Ep42SpawnSlotVisible(UInt32 Slot) {
    switch (Slot) {
        case 25: case 26: case 27: case 28: case 31: case 35: case 36: case 37: case 38: case 39: return false;
        default: return true;
    }
}

/* Client 681 receiver 0x140905678; official S2C200 frames have the same
 * 0x9e-byte prefix and 21-byte equipment records. EP35's prefix is 0x7e.
 * Build from our state; never copy another player's captured appearance. */
static inline UInt32 Ep42BuildCharacterSpawn(UInt32 CharacterIndex, CString Name,
        RTCharacterRef Character, UInt8 *Destination, UInt32 Capacity) {
    if (!Character || !Name || !Destination) return 0;
    UInt32 NameLength=(UInt32)strnlen(Name,MAX_CHARACTER_NAME_LENGTH+1);
    UInt32 Total=Character->EquipmentInfo.Count;
    if (Total>RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT) return 0;
    UInt32 Count=0;
    for (UInt32 i=0;i<Total;i++) if (Ep42SpawnSlotVisible(Character->EquipmentInfo.Slots[i].SlotIndex)) Count++;
    if (!NameLength || NameLength>MAX_CHARACTER_NAME_LENGTH) return 0;
    UInt32 GuildNameLength=Character->GuildID>0?(UInt32)strnlen(Character->GuildName,MAX_GUILD_NAME_LENGTH):0;
    /* The client (0x140905678) reads +0x67 and +0x68 more 21-byte entries after the equipment: 7 and 3 here, ids 0..6 and 0..2 */
    UInt32 Length=8U+0x9eU+1U+NameLength+1U+GuildNameLength+21U*Count+21U*(7U+3U);
    if (Capacity<Length) return 0;
    for (UInt32 i=0;i<Total;i++) {
        UInt32 Slot=Character->EquipmentInfo.Slots[i].SlotIndex;
        if (Slot>=RUNTIME_CHARACTER_EQUIPMENT_SLOT_COUNT) return 0;
        for (UInt32 j=0;j<i;j++) if (Character->EquipmentInfo.Slots[j].SlotIndex==Slot) return 0;
    }
    memset(Destination,0,Length);
    S2C_DATA_CHARACTERS_SPAWN *Header=(Void*)Destination;
    Header->Signature.Magic=0xb7e2;Header->Signature.Length=(UInt16)Length;
    Header->Command=S2C_CHARACTERS_SPAWN;Header->Count=1;
    UInt8 *Out=Destination+8;
    memcpy(Out,&CharacterIndex,4);memcpy(Out+4,&Character->ID,4);
    UInt32 Level=Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    memcpy(Out+8,&Level,4);
    UInt16 Overlord=Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
    if (Overlord>100) Overlord=0;
    memcpy(Out+0xc,&Overlord,2);
    Int32 MythRebirthCount=(Int32)Character->MythInfo.RebirthCount;
    Int32 MythHolyPower=Character->MythInfo.HolyPower;
    Int32 MythLevel=(Int32)Character->MythInfo.Level;
    memcpy(Out+0x0e,&MythRebirthCount,4);
    memcpy(Out+0x12,&MythHolyPower,4);
    memcpy(Out+0x16,&MythLevel,4);
    UInt8 Wing=Character->Info.Level[RUNTIME_CHARACTER_LEVEL_FORCEWING].Level;
    if (Wing>0 && Wing<=100) { Out[0x23]=1;Out[0x24]=Wing; }
    UInt64 MaxHP=Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    UInt64 CurrentHP=Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    UInt32 MaxMP=Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
    UInt32 CurrentMP=Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    memcpy(Out+0x25,&MaxHP,8);memcpy(Out+0x2d,&CurrentHP,8);
    memcpy(Out+0x3d,&MaxMP,4);memcpy(Out+0x41,&CurrentMP,4);
    Int32 Speed=(Int32)(Character->Movement.Speed*RUNTIME_MOVEMENT_SPEED_SCALE);
    memcpy(Out+0x45,&Speed,4);
    S2C_POSITION Begin={Character->Movement.PositionCurrent.X,Character->Movement.PositionCurrent.Y};
    RTPosition PositionEnd=Character->Movement.IsMoving?Character->Movement.PositionEnd:Character->Movement.PositionCurrent;
    S2C_POSITION End={PositionEnd.X,PositionEnd.Y};
    memcpy(Out+0x49,&Begin,4);memcpy(Out+0x4d,&End,4);
    Out[0x53] = Character->Nation;
    UInt32 Style=SwapUInt32(Character->Info.Style.RawValue);
    memcpy(Out+0x58,&Style,4);
    /* Constant in every official player record (captures 20261031-130638): 0x1b = a05f6d38, 0x67 = 7, 0x68 = 3 (0x5c stays zero). With these
     * left at zero the client plays a wrong idle motion and other players look like they are dancing. */
    Out[0x1b]=0xa0;Out[0x1c]=0x5f;Out[0x1d]=0x6d;Out[0x1e]=0x38;
    Out[0x67]=7;Out[0x68]=3;
    /* Modo /invisible do GM (Nation == 3): byte +0x69 = 1 deixa o personagem translucido no cliente EP42 (0x140905965 -> +0x366c). */
    Out[0x69] = RTCharacterIsGMInvisible(Character) ? 0x01 : 0x00;
    /* Estilo estendido: arma astral 0x02, Aura 0x08 e BM 0x10/0x20/0x40 (BattleMode.h) para quem chega perto depois da ativacao */
    Out[0x64]=CharacterExtendedStyle(Character);
    Out[0x65]=CurrentHP==0;Out[0x66]=(UInt8)Count;
    memcpy(Out+0x6b,&Character->GuildID,4);
    UInt32 GuildColor=0;memcpy(Out+0x6f,&GuildColor,4);
    memcpy(Out+0x85,Character->TitleSlots,sizeof(Character->TitleSlots)); /* titulos equipados (0x140905678, +133) */
    /* Absent costume/shop/buff/pet sections keep zero counters. */
    Out[0x9e]=(UInt8)(NameLength+1);memcpy(Out+0x9f,Name,NameLength);
    Out[0x9f+NameLength]=(UInt8)GuildNameLength;
    if (GuildNameLength>0) memcpy(Out+0x9f+NameLength+1,Character->GuildName,GuildNameLength);
    UInt8 *Equipment=Out+0x9f+NameLength+1+GuildNameLength;
    for (UInt32 i=0;i<Total;i++) {
        const struct _RTItemSlot *Slot=&Character->EquipmentInfo.Slots[i];
        if (!Ep42SpawnSlotVisible(Slot->SlotIndex)) continue;
        Equipment[0]=(UInt8)Slot->SlotIndex;
        memcpy(Equipment+1,&Slot->Item.Serial,8);
        memcpy(Equipment+9,&Slot->ItemOptions,8);
        memcpy(Equipment+17,&Slot->ItemDuration.Serial,4);
        Equipment+=21;
    }
    struct WardrobeAppearanceEntry Appearances[7] = {0};
    for (UInt32 i=0;i<7;i++) Appearances[i].serial=Character->WardrobeVisualIDs[i];
    if (!WardrobeAppearanceWrite(Equipment,7U*21U,Appearances)) return 0;
    Equipment+=7U*21U;
    for (UInt32 i=0;i<3;i++) { Equipment[0]=(UInt8)i; Equipment+=21; }
    return Length;
}
