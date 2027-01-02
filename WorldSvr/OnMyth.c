#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "MythAuto.h"
#include "Notification.h"
#include "Server.h"

_Static_assert(sizeof(C2S_DATA_MYTH_SLOT_LEARN) == 12, "C2S 2959 must be 12 bytes");
_Static_assert(sizeof(S2C_DATA_MYTH_SLOT_LEARN) == 42, "S2C 2959 must be 42 bytes");
_Static_assert(sizeof(C2S_DATA_MYTH_SLOT_RESTORE) == 17, "C2S 2960 header must be 17 bytes");
_Static_assert(sizeof(S2C_DATA_MYTH_SLOT_RESTORE) == 30, "S2C 2960 must be 30 bytes");
_Static_assert(sizeof(C2S_DATA_MYTH_LOCK_OPEN) == 12, "C2S 2961 must be 12 bytes");
_Static_assert(sizeof(S2C_DATA_MYTH_LOCK_OPEN) == 12, "S2C 2961 must be 12 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_MYTH_POINTS) == 10, "S2C 2962 must be 10 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_MYTH_EXP_SYNC) == 14, "S2C 2963 must be 14 bytes");

/* Com o Auto sorteando (MythAuto.c), mexer no Dominio Mitico so para o Auto: a resposta dele chega em seguida */
static Bool MythStopAuto(ClientContextRef Client) {
    if (!Client || !Client->MythAuto.Running) return false;
    Client->MythAuto.StopRequested = true;
    return true;
}

Void MythSendSlotLearn(SocketRef Socket, SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character,
    UInt8 Page, UInt8 Slot, Bool Success) {
    S2C_DATA_MYTH_SLOT_LEARN* Response = PacketInit(S2C_DATA_MYTH_SLOT_LEARN);
    Response->Command = S2C_MYTH_SLOT_LEARN;
    Response->PageIndex = Page;
    Response->SlotIndex = Slot;
    Response->Points = Character->MythInfo.Points;
    Response->HolyPower = Character->MythInfo.HolyPower;
    Response->StigmaGrade = (Int32)Character->MythInfo.StigmaGrade;
    Response->StigmaExp = Character->MythInfo.StigmaExp;
    if (Success) {
        for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
            const struct _RTMythSlot* Learned = &Character->MythInfo.Slots[Index];
            if (Learned->SlotIndex != Slot) continue;
            Response->Tier = Learned->Tier;
            Response->Grade = Learned->Grade;
            Response->ForceID = (Int32)Learned->ForceID;
            Response->Value = Learned->Value;
            Response->ValueType = RTCharacterGetMythSlotValueType(Runtime->Context, Learned->SlotIndex, Learned->ForceID);
            break;
        }

        S2C_DATA_NFY_MYTH_POINTS* Points = PacketInit(S2C_DATA_NFY_MYTH_POINTS);
        Points->Command = S2C_NFY_MYTH_POINTS;
        Points->Points = Character->MythInfo.Points;
        SocketSend(Socket, Connection, Points);
    }
    Response->Result = Success ? 0 : 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_SLOT_LEARN: character=%d page=%u slot=%u result=%u points=%d holy_power=%d",
        Character->CharacterIndex, (UInt32)Page, (UInt32)Slot, Response->Result,
        Character->MythInfo.Points, Character->MythInfo.HolyPower);
    SocketSend(Socket, Connection, Response);
}

// Aprender/rerolar um slot do Dominio Mitico (C2S 2959 -> S2C 2959)
CLIENT_PROCEDURE_BINDING(MYTH_SLOT_LEARN) {
    if (!Client || !Character) {
        S2C_DATA_MYTH_SLOT_LEARN* Response = PacketInit(S2C_DATA_MYTH_SLOT_LEARN);
        Response->Command = S2C_MYTH_SLOT_LEARN;
        Response->Result = 1;
        return SocketSend(Socket, Connection, Response);
    }
    Bool Success = !MythStopAuto(Client) && RTCharacterMythLearnSlot(Runtime, Character, Packet->PageIndex, Packet->SlotIndex);
    MythSendSlotLearn(Socket, Connection, Runtime, Character, Packet->PageIndex, Packet->SlotIndex, Success);
}

// Manter/restaurar o resultado anterior do slot (C2S 2960 -> S2C 2960)
CLIENT_PROCEDURE_BINDING(MYTH_SLOT_RESTORE) {
    S2C_DATA_MYTH_SLOT_RESTORE* Response = PacketInit(S2C_DATA_MYTH_SLOT_RESTORE);
    Response->Command = S2C_MYTH_SLOT_RESTORE;
    Response->Result = 1;
    if (!Client || !Character || Packet->Signature.Length < sizeof(C2S_DATA_MYTH_SLOT_RESTORE)) {
        return SocketSend(Socket, Connection, Response);
    }

    Bool Valid = true;
    if (Packet->RestoreFlag == 1) {
        Valid = Packet->ItemSlotCount > 0 && Packet->ItemSlotCount <= 16 &&
            Packet->Signature.Length >= sizeof(C2S_DATA_MYTH_SLOT_RESTORE) + (UInt32)Packet->ItemSlotCount * sizeof(UInt16);
    }

    Bool Success = Valid && !MythStopAuto(Client) && RTCharacterMythRestoreSlot(
        Runtime, Character, Packet->RestoreFlag, Packet->PageIndex, Packet->SlotIndex,
        Packet->ItemSlotCount, Packet->InventorySlots);

    Response->PageIndex = Packet->PageIndex;
    Response->SlotIndex = Packet->SlotIndex;
    Response->HolyPower = Character->MythInfo.HolyPower;
    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        const struct _RTMythSlot* Slot = &Character->MythInfo.Slots[Index];
        if (Slot->PageIndex != Packet->PageIndex || Slot->SlotIndex != Packet->SlotIndex) continue;
        Response->Tier = Slot->Tier;
        Response->Grade = Slot->Grade;
        Response->ForceID = (Int32)Slot->ForceID;
        Response->Value = Slot->Value;
        Response->ValueType = RTCharacterGetMythSlotValueType(Runtime->Context, Slot->SlotIndex, Slot->ForceID);
        break;
    }
    Response->Result = Success ? 0 : 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_SLOT_RESTORE: character=%d flag=%u page=%u slot=%u items=%d result=%u",
        Character->CharacterIndex, (UInt32)Packet->RestoreFlag, (UInt32)Packet->PageIndex,
        (UInt32)Packet->SlotIndex, Packet->ItemSlotCount, Response->Result);
    return SocketSend(Socket, Connection, Response);
}

// Abrir grupo de bloqueio (C2S 2961 -> S2C 2961)
CLIENT_PROCEDURE_BINDING(MYTH_LOCK_OPEN) {
    S2C_DATA_MYTH_LOCK_OPEN* Response = PacketInit(S2C_DATA_MYTH_LOCK_OPEN);
    Response->Command = S2C_MYTH_LOCK_OPEN;
    Response->Result = 1;
    if (!Client || !Character) return SocketSend(Socket, Connection, Response);

    Bool Success = RTCharacterMythUnlockLockGroup(Runtime, Character, Packet->PageIndex, Packet->LockGroup);
    Response->PageIndex = Packet->PageIndex;
    Response->LockGroup = Packet->LockGroup;
    Response->Result = Success ? 0 : 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_LOCK_OPEN: character=%d page=%u group=%u result=%u holy_power=%d",
        Character->CharacterIndex, (UInt32)Packet->PageIndex, (UInt32)Packet->LockGroup, Response->Result,
        Character->MythInfo.HolyPower);
    return SocketSend(Socket, Connection, Response);
}
