#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"
#include "MeritState.h"

/* Merito (Insignia): medalhas 2543-2545, treino 2547, Platina 2832-2839 e Diamante 3034-3040. Regras em RuntimeLib/MeritMastery.c;
   toda mudanca e gravada na hora (character_merit). Recusa responde com Result 0 para a janela nao ficar presa. */

#define MERIT_LOG_REFUSED(Name, Reason) LogMessageFormat(LOG_LEVEL_ERROR, "MERIT %s refused: character=%d reason=%s", Name, \
    Client ? Client->CharacterDatabaseID : -1, Reason ? Reason : "invalid_packet")

static Void MeritPersist(ClientContextRef Client, RTCharacterRef Character) {
    if (!Client || !Character) return;
    MeritSave(Client->CharacterDatabaseID, &Character->MeritInfo);
    if (Character->SyncMask & (RUNTIME_CHARACTER_SYNC_INFO | RUNTIME_CHARACTER_SYNC_INVENTORY)) {
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }
}

static Bool MeritPacketFits(UInt32 Length, UInt32 Header, UInt32 Tail) {
    return Length == Header + Tail;
}

CLIENT_PROCEDURE_BINDING(MERIT_MEDAL_EVALUATION) {
    const char *Reason = NULL;
    S2C_DATA_MERIT_MEDAL_EVALUATION* Response = PacketInit(S2C_DATA_MERIT_MEDAL_EVALUATION);
    Response->Command = S2C_MERIT_MEDAL_EVALUATION;
    if (Character && RTCharacterMeritMedalEvaluate(Runtime, Character, Packet->InventorySlotIndex, &Reason)) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
        Response->Success = 1;
        Response->ItemID = Slot->Item.Serial;
        Response->ItemOptions = Slot->ItemOptions;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT medal evaluated: character=%d slot=%d item=%llu options=%llu", Client->CharacterDatabaseID,
            Packet->InventorySlotIndex, (unsigned long long)Slot->Item.Serial, (unsigned long long)Slot->ItemOptions);
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("evaluate", Reason);
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_MEDAL_RESET) {
    const char *Reason = NULL;
    S2C_DATA_MERIT_MEDAL_RESET* Response = PacketInit(S2C_DATA_MERIT_MEDAL_RESET);
    Response->Command = S2C_MERIT_MEDAL_RESET;
    if (Character && RTCharacterMeritMedalReset(Runtime, Character, Packet->InventorySlotIndex, &Reason)) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex);
        Response->Success = 1;
        Response->ItemID = Slot->Item.Serial;
        Response->ItemOptions = Slot->ItemOptions;
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("medal_reset", Reason);
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_MEDAL_REGISTRATION) {
    const char *Reason = NULL;
    S2C_DATA_MERIT_MEDAL_REGISTRATION* Response = PacketInit(S2C_DATA_MERIT_MEDAL_REGISTRATION);
    Response->Command = S2C_MERIT_MEDAL_REGISTRATION;
    UInt32 Tail = sizeof(UInt32) * Packet->InventorySlotCount;
    if (Character && Packet->InventorySlotCount <= RUNTIME_INVENTORY_TOTAL_SIZE && MeritPacketFits(Packet->Signature.Length, sizeof(*Packet), Tail) && Packet->PayloadLength == Tail &&
        RTCharacterMeritMedalRegister(Runtime, Character, Packet->InventorySlotCount, Packet->InventorySlotIndex, &Reason)) {
        Response->Success = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT medals registered: character=%d count=%u gold_exp=%d gold_points=%d", Client->CharacterDatabaseID,
            (UInt32)Packet->InventorySlotCount, Character->MeritInfo.GoldExp, Character->MeritInfo.GoldPoints);
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("register", Reason);
        LogMessageFormat(LOG_LEVEL_ERROR, "MERIT register packet: length=%u count=%u payload=%u", (UInt32)Packet->Signature.Length,
            Packet->InventorySlotCount, Packet->PayloadLength);
    }
    if (Character) {
        Response->GoldMeritPoints = Character->MeritInfo.GoldPoints;
        Response->PlatinumMeritPoints = Character->MeritInfo.Extended[0].Points;
        Response->DiamondMeritPoints = Character->MeritInfo.Extended[1].Points;
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_MASTERY_TRAIN) {
    const char *Reason = NULL;
    Int32 Remaining = 0;
    S2C_DATA_MERIT_MASTERY_TRAIN* Response = PacketInit(S2C_DATA_MERIT_MASTERY_TRAIN);
    Response->Command = S2C_MERIT_MASTERY_TRAIN;
    if (Character && RTCharacterMeritTrain(Runtime, Character, Packet->MasteryIndex, Packet->TargetLevel, &Remaining, &Reason)) {
        Response->Success = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT train: character=%d mastery=%d level=%d remaining=%d", Client->CharacterDatabaseID,
            Packet->MasteryIndex, Packet->TargetLevel, Remaining);
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("train", Reason);
    }
    Response->MeritPoints = (UInt32)Remaining;
    SocketSend(Socket, Connection, Response);
}

static Void MeritGradeUp(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client, RTRuntimeRef Runtime, RTCharacterRef Character,
    Int32 Grade, UInt32 Length, UInt32 Header, UInt16 SlotCount, UInt16 *Slots, Int8 *Result) {
    const char *Reason = NULL;
    *Result = 0;
    if (Character && MeritPacketFits(Length, Header, sizeof(UInt16) * SlotCount) &&
        RTCharacterMeritGradeUp(Runtime, Character, Grade, SlotCount, Slots, &Reason)) {
        *Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT grade up: character=%d grade=%d", Client->CharacterDatabaseID, Grade);
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("grade_up", Reason);
    }
}

CLIENT_PROCEDURE_BINDING(MERIT_GRADE_UP) {
    S2C_DATA_MERIT_GRADE_UP* Response = PacketInit(S2C_DATA_MERIT_GRADE_UP);
    Response->Command = S2C_MERIT_GRADE_UP;
    MeritGradeUp(Socket, Connection, Client, Runtime, Character, RUNTIME_MERIT_GRADE_PLATINUM, Packet->Signature.Length, sizeof(*Packet),
        Packet->InventorySlotCount, Packet->InventorySlots, &Response->Result);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DIAMOND_MERIT_GRADE_UP) {
    S2C_DATA_DIAMOND_MERIT_GRADE_UP* Response = PacketInit(S2C_DATA_DIAMOND_MERIT_GRADE_UP);
    Response->Command = S2C_DIAMOND_MERIT_GRADE_UP;
    MeritGradeUp(Socket, Connection, Client, Runtime, Character, RUNTIME_MERIT_GRADE_DIAMOND, Packet->Signature.Length, sizeof(*Packet),
        Packet->InventorySlotCount, Packet->InventorySlots, &Response->Result);
    SocketSend(Socket, Connection, Response);
}

/* Resposta da abertura: maestria e hora da liberacao (32 bits baixos) com a hora atual nos 32 altos, como o breaklee */
static Void MeritOpenSlot(ClientContextRef Client, RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Grade, UInt32 Length, UInt32 Header,
    Int32 MasteryIndex, UInt16 Count1, UInt16 Count2, UInt16 *Slots, Int8 *Result, Int32 *ResponseMastery, UInt64 *UnlockTime) {
    const char *Reason = NULL;
    *Result = 0;
    if (Character && MeritPacketFits(Length, Header, sizeof(UInt16) * (Count1 + Count2)) &&
        RTCharacterMeritOpenSlot(Runtime, Character, Grade, MasteryIndex, Count1, Slots, Count2, Slots + Count1, &Reason)) {
        *Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "MERIT open slot: character=%d grade=%d mastery=%d", Client->CharacterDatabaseID, Grade, MasteryIndex);
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("open_slot", Reason);
    }
    RTMeritExtendedInfoRef Info = Character ? RTCharacterMeritExtended(Character, Grade) : NULL;
    if (Info) {
        *ResponseMastery = Info->OpenSlotMasteryIndex;
        *UnlockTime = ((UInt64)(UInt32)Info->OpenSlotUnlockTime) | ((UInt64)(UInt32)GetTimestamp() << 32);
    }
}

CLIENT_PROCEDURE_BINDING(MERIT_OPEN_SLOT) {
    S2C_DATA_MERIT_OPEN_SLOT* Response = PacketInit(S2C_DATA_MERIT_OPEN_SLOT);
    Response->Command = S2C_MERIT_OPEN_SLOT;
    MeritOpenSlot(Client, Runtime, Character, RUNTIME_MERIT_GRADE_PLATINUM, Packet->Signature.Length, sizeof(*Packet), Packet->MasteryIndex,
        Packet->MaterialSlotCount1, Packet->MaterialSlotCount2, Packet->MaterialSlotIndex, &Response->Result, &Response->MasteryIndex, &Response->UnlockTime);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DIAMOND_MERIT_OPEN_SLOT) {
    S2C_DATA_DIAMOND_MERIT_OPEN_SLOT* Response = PacketInit(S2C_DATA_DIAMOND_MERIT_OPEN_SLOT);
    Response->Command = S2C_DIAMOND_MERIT_OPEN_SLOT;
    MeritOpenSlot(Client, Runtime, Character, RUNTIME_MERIT_GRADE_DIAMOND, Packet->Signature.Length, sizeof(*Packet), Packet->MasteryIndex,
        Packet->MaterialSlotCount1, Packet->MaterialSlotCount2, Packet->MaterialSlotIndex, &Response->Result, &Response->MasteryIndex, &Response->UnlockTime);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_OPEN_SLOT_CANCEL) {
    S2C_DATA_MERIT_OPEN_SLOT_CANCEL* Response = PacketInit(S2C_DATA_MERIT_OPEN_SLOT_CANCEL);
    Response->Command = S2C_MERIT_OPEN_SLOT_CANCEL;
    Response->Result = Character && RTCharacterMeritOpenSlotCancel(Character, RUNTIME_MERIT_GRADE_PLATINUM, Packet->MasteryIndex) ? 1 : 0;
    if (Response->Result) MeritPersist(Client, Character);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DIAMOND_MERIT_OPEN_SLOT_CANCEL) {
    S2C_DATA_DIAMOND_MERIT_OPEN_SLOT_CANCEL* Response = PacketInit(S2C_DATA_DIAMOND_MERIT_OPEN_SLOT_CANCEL);
    Response->Command = S2C_DIAMOND_MERIT_OPEN_SLOT_CANCEL;
    Response->Result = Character && RTCharacterMeritOpenSlotCancel(Character, RUNTIME_MERIT_GRADE_DIAMOND, Packet->MasteryIndex) ? 1 : 0;
    if (Response->Result) MeritPersist(Client, Character);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_SET_PAGE) {
    S2C_DATA_MERIT_SET_PAGE* Response = PacketInit(S2C_DATA_MERIT_SET_PAGE);
    Response->Command = S2C_MERIT_SET_PAGE;
    Response->Result = Character && RTCharacterMeritSetPage(Runtime, Character, RUNTIME_MERIT_GRADE_PLATINUM, Packet->MemorizeIndex) ? 1 : 0;
    if (Character) Response->MeritPoints = RTCharacterMeritPagePoints(RTCharacterMeritExtended(Character, RUNTIME_MERIT_GRADE_PLATINUM));
    if (Response->Result) MeritPersist(Client, Character);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DIAMOND_MERIT_SET_PAGE) {
    S2C_DATA_DIAMOND_MERIT_SET_PAGE* Response = PacketInit(S2C_DATA_DIAMOND_MERIT_SET_PAGE);
    Response->Command = S2C_DIAMOND_MERIT_SET_PAGE;
    Response->Result = Character && RTCharacterMeritSetPage(Runtime, Character, RUNTIME_MERIT_GRADE_DIAMOND, Packet->MemorizeIndex) ? 1 : 0;
    if (Character) Response->MeritPoints = RTCharacterMeritPagePoints(RTCharacterMeritExtended(Character, RUNTIME_MERIT_GRADE_DIAMOND));
    if (Response->Result) MeritPersist(Client, Character);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(MERIT_GRANT_SPECIAL) {
    const char *Reason = NULL;
    S2C_DATA_MERIT_GRANT_SPECIAL* Response = PacketInit(S2C_DATA_MERIT_GRANT_SPECIAL);
    Response->Command = S2C_MERIT_GRANT_SPECIAL;
    struct _RTMeritSpecialSlot Slots[3];
    memset(Slots, 0, sizeof(Slots));
    if (Character && MeritPacketFits(Packet->Signature.Length, sizeof(*Packet), sizeof(UInt16) * Packet->InventorySlotCount) &&
        RTCharacterMeritGrantSpecial(Runtime, Character, RUNTIME_MERIT_GRADE_PLATINUM, Packet->CategoryIndex, Packet->InventorySlotCount,
            Packet->InventorySlotIndex, Slots, &Reason)) {
        Response->Result = 1;
        memcpy(Response->SpecialMasterySlots, Slots, sizeof(Response->SpecialMasterySlots));
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("grant_special", Reason);
    }
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DIAMOND_MERIT_GRANT_SPECIAL) {
    const char *Reason = NULL;
    S2C_DATA_DIAMOND_MERIT_GRANT_SPECIAL* Response = PacketInit(S2C_DATA_DIAMOND_MERIT_GRANT_SPECIAL);
    Response->Command = S2C_DIAMOND_MERIT_GRANT_SPECIAL;
    struct _RTMeritSpecialSlot Slots[3];
    memset(Slots, 0, sizeof(Slots));
    if (Character && MeritPacketFits(Packet->Signature.Length, sizeof(*Packet), sizeof(UInt16) * Packet->InventorySlotCount) &&
        RTCharacterMeritGrantSpecial(Runtime, Character, RUNTIME_MERIT_GRADE_DIAMOND, Packet->CategoryIndex, Packet->InventorySlotCount,
            Packet->InventorySlotIndex, Slots, &Reason)) {
        Response->Result = 1;
        memcpy(Response->SpecialMasterySlots, Slots, sizeof(Response->SpecialMasterySlots));
        MeritPersist(Client, Character);
    } else {
        MERIT_LOG_REFUSED("diamond_grant_special", Reason);
    }
    if (Character) Response->Points = Character->MeritInfo.Extended[1].SpecialMasteryExp;
    SocketSend(Socket, Connection, Response);
}
