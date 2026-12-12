#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(BUY_SKILLBOOK) {
    if (!Character || Packet->Signature.Length!=sizeof(*Packet)) return SocketDisconnect(Socket, Connection);

    S2C_DATA_BUY_SKILLBOOK* Response = PacketInit(S2C_DATA_BUY_SKILLBOOK);
    Response->Command = S2C_BUY_SKILLBOOK;
    Response->Result = 1;

    RTTrainerDataRef Trainer = RTRuntimeGetTrainerByWorldNpcID(
        Runtime,
        Character->Info.Position.WorldID,
        Packet->NpcID
    );
    if (!Trainer) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (trainer not found for this NPC): character=%d npc=%d skill=%d slot=%d invslot=%d", Character->CharacterIndex, (Int32)Packet->NpcID, (Int32)Packet->SkillID, (Int32)Packet->SlotID, (Int32)Packet->InventorySlotIndex);goto done;}

    RTTrainerSkillDataRef Skill = NULL;
    for (Int32 Index = 0; Index < Trainer->SkillCount; Index++) {
        if (Trainer->Skills[Index].SlotID == Packet->SlotID && Trainer->Skills[Index].ID == Packet->SkillID) {
            Skill = &Trainer->Skills[Index];
            break;
        }
    }
    // Lista do cliente EP42 (World/worldN.enc, carregada em ServerDataLoader.c): slot_id da lista + tecnica dao o livro e o nivel certos
    if (!Skill) {
        RTTrainerDataRef ClientList = RTRuntimeGetTrainerByWorldNpcID(Runtime, 0, -1);
        for (Int32 Index = 0; ClientList && Index < ClientList->SkillCount; Index++) {
            if (ClientList->Skills[Index].SlotID == Packet->SlotID && ClientList->Skills[Index].ID == Packet->SkillID) {
                Skill = &ClientList->Skills[Index];
                break;
            }
        }
    }
    // EP42 trainers sell more skills than the EP35 ServerData lists, and the slot the client sends is its own list position.
    // The request carries no book level, so use the book whose level matches the character's skill rank (the tab the
    // client opens by default), or the closest lower one. Wrong only when buying from a tab of another rank.
    struct _RTTrainerSkillData FallbackSkill = { 0 };
    if (!Skill) {
        Int32 Target = Character->Info.Skill.Rank, BestLevel = 0;
        for (Int32 Index = 0; Index < Runtime->ItemDataCount; Index++) {
            RTItemDataRef Candidate = &Runtime->ItemData[Index];
            if (Candidate->ItemType != RUNTIME_ITEM_TYPE_SKILLBOOK || Candidate->Options[0] != (Int32)Packet->SkillID || Candidate->BuyPrice <= 0) continue;
            Int32 Level = Candidate->Options[4];
            if (Level < 1 || Level > Target || Level <= BestLevel) continue;
            BestLevel = Level;
            FallbackSkill.ID = (Int32)Packet->SkillID;
            FallbackSkill.SlotID = (Int32)Packet->SlotID;
            FallbackSkill.Level = Level;
            FallbackSkill.SkillBookID = (Int32)Candidate->ItemID;
            Skill = &FallbackSkill;
        }
    }
    if (!Skill) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (skill not in trainer list): character=%d npc=%d skill=%d slot=%d invslot=%d", Character->CharacterIndex, (Int32)Packet->NpcID, (Int32)Packet->SkillID, (Int32)Packet->SlotID, (Int32)Packet->InventorySlotIndex);goto done;}

    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Skill->SkillBookID);
    if (!ItemData) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (skillbook item missing in item data): character=%d npc=%d skill=%d slot=%d invslot=%d", Character->CharacterIndex, (Int32)Packet->NpcID, (Int32)Packet->SkillID, (Int32)Packet->SlotID, (Int32)Packet->InventorySlotIndex);goto done;}

    if (ItemData->BuyPrice<0) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (negative price): character=%d npc=%d skill=%d slot=%d invslot=%d", Character->CharacterIndex, (Int32)Packet->NpcID, (Int32)Packet->SkillID, (Int32)Packet->SlotID, (Int32)Packet->InventorySlotIndex);goto done;}
    if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < (UInt64)ItemData->BuyPrice) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (not enough Alz): character=%d price=%d", Character->CharacterIndex, ItemData->BuyPrice);Response->Result=5;goto done;}
    
    struct _RTItemSlot ItemSlot = { 0 };
    ItemSlot.SlotIndex = Packet->InventorySlotIndex;
    ItemSlot.Item.ID = Skill->SkillBookID;
    ItemSlot.ItemOptions = Skill->Level;

    if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &ItemSlot)) {LogMessageFormat(LOG_LEVEL_ERROR, "BUY_SKILLBOOK refused (inventory slot not available): character=%d npc=%d skill=%d slot=%d invslot=%d", Character->CharacterIndex, (Int32)Packet->NpcID, (Int32)Packet->SkillID, (Int32)Packet->SlotID, (Int32)Packet->InventorySlotIndex);goto done;}

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= ItemData->BuyPrice;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    /* EP42 receiver 0x1408c7eac tests the int32 at +6: zero means success. */
    Response->Result = 0;
    Response->ItemID = Skill->SkillBookID;
    Response->ItemSerial = ItemSlot.Item.Serial;
    Response->ItemOptions = ItemSlot.ItemOptions;
    Response->ItemDuration = ItemSlot.ItemDuration.Serial;

    LogMessageFormat(LOG_LEVEL_INFO, "BUY_SKILLBOOK: character=%d skill=%u book=%u slot=%u price=%d",
        Character->CharacterIndex, Skill->ID, Skill->SkillBookID, Packet->InventorySlotIndex, ItemData->BuyPrice);

done:
    return SocketSend(Socket, Connection, Response);
}
