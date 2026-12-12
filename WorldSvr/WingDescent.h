#pragma once

#include "ClientProtocol.h"
#include "CharacterTimers.h"
#include "Notification.h"
#include "Server.h"

#define WING_DESCENT_ESSENCE_ITEM_ID 33556435 /* Essencia Arcana */
#define WING_DESCENT_ESSENCE_COUNT 2

/* Tecnica de Chegada da Asa (698 "Descida: Retribuicao", grupo 33, instant_execute=1, dur "0,30000", sem custo no skill.enc).
 * O cliente EP42 pede pelo C2S 701 com o espaco em 1 byte (115 = 0x73, seguido de 0x02; lido como Int32 dava 627) e pode pedir
 * pelo 175. Resposta da captura oficial 20261121-115808: S2C 175 de 16 bytes (MP e SP atuais), 704 para a area (BuffType 13,
 * nivel 1, 1 alvo = o proprio, duracao 0) e o 2307 aos 30 s com o mesmo 13. */
static inline Void ServerUseWingDescent(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character,
    RTCharacterSkillDataRef Skill, RTSkillSlotRef SkillSlot) {
    RTRuntimeRef Runtime = Server->Runtime;
    Timestamp Now = GetMonotonicMilliseconds();
    if (CharacterTimersIsOnCooldown(Character, Skill->SkillID, Now)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "WING skill refused: character=%d skill=%d reason=cooldown",
            Character->CharacterIndex, Skill->SkillID);
        return;
    }
    Int32 RequiredMP = RTCharacterCalculateRequiredMP(Runtime, Character, Skill->Mp[0], Skill->Mp[1], SkillSlot->Level);
    Int32 RequiredSP = MAX(0, Skill->Sp);
    if (RequiredMP < 0 || Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] < RequiredMP ||
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT] < RequiredSP) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "WING skill refused: character=%d skill=%d mp=%d sp=%d",
            Character->CharacterIndex, Skill->SkillID, RequiredMP, RequiredSP);
        return;
    }
    /* Custo: 2 Essencias Arcanas (tooltip "Essencia Arcana 2 Item"; o receptor do 175 do cliente, 0x1408EA058, desconta essas
       2 do inventario sozinho ao receber a resposta da 698). Sem as 2, recusa sem resposta como o cliente faz (msg 1596). */
    UInt16 EssenceSlots[RUNTIME_INVENTORY_TOTAL_SIZE];
    UInt16 EssenceSlotCount = 0;
    for (Int32 Index = 0; Index < Character->InventoryInfo.Count && EssenceSlotCount < RUNTIME_INVENTORY_TOTAL_SIZE; Index++) {
        const struct _RTItemSlot* Slot = &Character->InventoryInfo.Slots[Index];
        if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) == WING_DESCENT_ESSENCE_ITEM_ID) EssenceSlots[EssenceSlotCount++] = Slot->SlotIndex;
    }
    if (!RTInventoryCanConsumeStackableItems(Runtime, &Character->InventoryInfo, WING_DESCENT_ESSENCE_ITEM_ID,
        WING_DESCENT_ESSENCE_COUNT, EssenceSlotCount, EssenceSlots)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "WING skill refused: character=%d skill=%d reason=essence slots=%u",
            Character->CharacterIndex, Skill->SkillID, (UInt32)EssenceSlotCount);
        return;
    }
    RTInventoryConsumeStackableItems(Runtime, &Character->InventoryInfo, WING_DESCENT_ESSENCE_ITEM_ID,
        WING_DESCENT_ESSENCE_COUNT, EssenceSlotCount, EssenceSlots);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    RTCharacterAddMP(Runtime, Character, -RequiredMP, false);
    if (RequiredSP > 0) RTCharacterAddSP(Runtime, Character, -RequiredSP);

    Bool Refreshed = RTBuffListHas(&Character->BuffList, Skill->SkillID);
    CharacterTimersStartCooldown(Character, Skill->SkillID, SkillSlot->Level, Now);
    if (RTBuffListAddTimed(&Character->BuffList, Skill, SkillSlot->Level, Now)) {
        RTBuffListFind(&Character->BuffList, Skill->SkillID)->CasterIndex = (UInt32)Character->CharacterIndex;
        RTCharacterInitializeAttributes(Runtime, Character);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "WING skill: character=%d skill=%d level=%d duration=%d refreshed=%d",
        Character->CharacterIndex, Skill->SkillID, (Int32)SkillSlot->Level, RTBuffCalculateDuration(Skill, SkillSlot->Level),
        Refreshed ? 1 : 0);

    S2C_DATA_SKILL_TO_CHARACTER* Response = PacketInit(S2C_DATA_SKILL_TO_CHARACTER);
    Response->Command = S2C_SKILL_TO_CHARACTER;
    Response->SkillIndex = (UInt16)Skill->SkillID;
    S2C_DATA_SKILL_GROUP_WING* ResponseData = PacketAppendStruct(S2C_DATA_SKILL_GROUP_WING);
    ResponseData->CurrentMP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT];
    ResponseData->CurrentSP = (UInt32)Character->Attributes.Values[RUNTIME_ATTRIBUTE_SP_CURRENT];
    if (Client->Connection) SocketSend(Server->ClientSocket, Client->Connection, Response);

    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) return;
    /* O cliente cria um icone a cada 704: buff ja ativo sai antes (igual ao OnSkillToTarget) */
    if (Refreshed) {
        S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
        Removed->Command = S2C_REMOVE_BUFF;
        Removed->Result = 1;
        Removed->CharacterIndex = (UInt32)Character->CharacterIndex;
        Removed->Unknown2 = WING_INSTANT_BUFF_TYPE;
        Removed->SkillIndex = (UInt32)Skill->SkillID;
        BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
    }
    S2C_DATA_NFY_SKILL_TO_TARGET_BUFF* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF);
    Notification->Command = S2C_NFY_SKILL_TO_TARGET_BUFF;
    Notification->CharacterIndex = (UInt32)Character->CharacterIndex;
    Notification->SkillIndex = Skill->SkillID;
    Notification->SkillLevel = SkillSlot->Level;
    Notification->BuffType = WING_INSTANT_BUFF_TYPE;
    Notification->TargetCount = 1;
    S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* Target = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
    Target->TargetIndex = (UInt32)Character->CharacterIndex;
    Target->TargetType = 1;
    Target->Result = 1;
    /* Cauda de 100 bytes: 8 bytes (o oficial trouxe 40 06 00 00 00 00 00 00, sentido ainda nao identificado) e os 6 espacos da
       Chegada no formato _RTForceWingArrivalSkillSlot (11 bytes: espaco, 2 codigos de forca, 2 graus), resto zero. E dai que o
       cliente monta o "Status Basico" da Descida. */
    _Static_assert(sizeof(struct _RTForceWingArrivalSkillSlot) == 11, "arrival slot 11 bytes");
    UInt8 Tail[100] = { 0 };
    memcpy(Tail + 8, Character->ForceWingInfo.Info.ArrivalSkillSlots, sizeof(Character->ForceWingInfo.Info.ArrivalSkillSlots));
    PacketAppendMemoryCopy(Tail, sizeof(Tail));
    BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
}
