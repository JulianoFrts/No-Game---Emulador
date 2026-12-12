#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "HonorMedalState.h"

/* Medalha de Honra: abrir slot 2770, sortear 2771, Pedra de Selo 2772. Regras em RuntimeLib/HonorMedalSystem.c; toda mudanca e gravada
   na hora (character_honor_medal). Recusa responde com Result de erro para a janela nao ficar presa. */

#define HONOR_MEDAL_LOG_REFUSED(Name, Reason) LogMessageFormat(LOG_LEVEL_ERROR, "HONOR MEDAL %s refused: character=%d reason=%s", Name, \
    Client ? Client->CharacterDatabaseID : -1, Reason ? Reason : "invalid_packet")

static Void HonorMedalPersist(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character) {
    HonorMedalStateSave(Client->CharacterDatabaseID, &Character->HonorMedalInfo);
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

CLIENT_PROCEDURE_BINDING(HONOR_MEDAL_UNLOCK_SLOT) {
    const char* Reason = NULL;
    S2C_DATA_HONOR_MEDAL_UNLOCK_SLOT* Response = PacketInit(S2C_DATA_HONOR_MEDAL_UNLOCK_SLOT);
    Response->Command = S2C_HONOR_MEDAL_UNLOCK_SLOT;
    Response->Category = Packet->Category;
    Response->Group = Packet->Group;
    Response->SlotIndex = Packet->SlotIndex;
    Response->Result = 1;
    UInt32 Total = (UInt32)Packet->Count1 + Packet->Count2;
    if (Client && Character && Packet->Signature.Length == sizeof(*Packet) + Total * sizeof(UInt16) &&
        RTCharacterHonorMedalOpenSlot(Runtime, Character, Packet->Category, Packet->Group, (Int32)Packet->SlotIndex,
            Packet->Count1, Packet->Count2, Packet->MaterialSlots, &Reason)) {
        Response->Result = 0;
        HonorMedalPersist(Runtime, Client, Character);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "HONOR MEDAL slot opened: character=%d group=%u slot=%u materials=%u+%u",
            Client->CharacterDatabaseID, (UInt32)Packet->Group, Packet->SlotIndex, (UInt32)Packet->Count1, (UInt32)Packet->Count2);
    } else {
        HONOR_MEDAL_LOG_REFUSED("unlock", Reason);
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(HONOR_MEDAL_ROLL_SLOT) {
    const char* Reason = NULL;
    S2C_DATA_HONOR_MEDAL_ROLL_SLOT* Response = PacketInit(S2C_DATA_HONOR_MEDAL_ROLL_SLOT);
    Response->Command = S2C_HONOR_MEDAL_ROLL_SLOT;
    Response->Category = Packet->Category;
    Response->Group = Packet->Group;
    Response->SlotIndex = Packet->SlotIndex;
    Response->Result = 1;
    UInt32 ForceID = 0;
    if (Client && Character && Packet->Signature.Length == sizeof(*Packet) &&
        RTCharacterHonorMedalRollSlot(Runtime, Character, Packet->Category, Packet->Group, (Int32)Packet->SlotIndex, &ForceID, &Reason)) {
        Response->Result = 0;
        HonorMedalPersist(Runtime, Client, Character);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "HONOR MEDAL slot rolled: character=%d group=%u slot=%u force=%u ap=%u wexp=%llu",
            Client->CharacterDatabaseID, (UInt32)Packet->Group, Packet->SlotIndex, ForceID, (UInt32)Character->Info.Ability.Point,
            (unsigned long long)Character->Info.Honor.Exp);
    } else {
        HONOR_MEDAL_LOG_REFUSED("roll", Reason);
    }
    Response->ForceID = ForceID;
    if (Character) {
        Response->WExp = Character->Info.Honor.Exp;
        Response->AP = Character->Info.Ability.Point;
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(HONOR_MEDAL_SEALING) {
    const char* Reason = NULL;
    S2C_DATA_HONOR_MEDAL_SEALING* Response = PacketInit(S2C_DATA_HONOR_MEDAL_SEALING);
    Response->Command = S2C_HONOR_MEDAL_SEALING;
    Int32 Result = 0;
    UInt64 Options = 0;
    if (Client && Character && Packet->Signature.Length == sizeof(*Packet) &&
        RTCharacterHonorMedalSeal(Runtime, Character, Packet->Group, (Int32)Packet->InventorySlotIndex, &Result, &Options, &Reason)) {
        Response->Result = Result;
        Response->ItemOptions = Options;
        HonorMedalPersist(Runtime, Client, Character);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "HONOR MEDAL seal: character=%d group=%d slot=%u result=%d options=%llu",
            Client->CharacterDatabaseID, (Int32)Packet->Group, Packet->InventorySlotIndex, Result, (unsigned long long)Options);
    } else {
        HONOR_MEDAL_LOG_REFUSED("seal", Reason);
    }
    SocketSend(Socket, Connection, Response);
}
