#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "IPCProcs.h"
#include "Notification.h"
#include "Server.h"

CLIENT_PROCEDURE_BINDING(FORCE_WING_GRADE_UP) {
    if (!Client || !Character) goto error;
    /* A quantidade do pacote limita as leituras abaixo e no RuntimeLib */
    if (Packet->Signature.Length < sizeof(*Packet) || Packet->InventorySlotCount > RUNTIME_INVENTORY_TOTAL_SIZE ||
        Packet->Signature.Length < sizeof(*Packet) + Packet->InventorySlotCount * sizeof(C2S_FORCE_WING_INVENTORY_SLOT)) goto error;

    UInt16 InventorySlotIndex[RUNTIME_INVENTORY_TOTAL_SIZE];
    UInt16 ItemStackSize[RUNTIME_INVENTORY_TOTAL_SIZE];
    for (Int32 i = 0; i < Packet->InventorySlotCount && i < RUNTIME_INVENTORY_TOTAL_SIZE; i++) {
        InventorySlotIndex[i] = Packet->InventorySlots[i].InventorySlotIndex;
        ItemStackSize[i] = Packet->InventorySlots[i].ItemStackSize;
    }

    Int32 AddedPoints = 0;
    Bool Success = RTCharacterForceWingGradeUp(
        Runtime,
        Character,
        Packet->InventorySlotCount,
        InventorySlotIndex,
        ItemStackSize,
        &AddedPoints
    );

    S2C_DATA_FORCE_WING_GRADE_UP* Response = PacketInit(S2C_DATA_FORCE_WING_GRADE_UP);
    Response->Command = S2C_FORCE_WING_GRADE_UP;
    Response->Success = Success ? 1 : 0;
    Response->ForceWingGrade = Character->ForceWingInfo.Info.Grade;
    Response->ForceWingLevel = Character->ForceWingInfo.Info.Level;
    Response->ForceWingExp = Character->ForceWingInfo.Info.Exp;
    Response->Unknown1 = 0;
    Response->AddedTrainingPointCount = (UInt32)AddedPoints;
    SocketSend(Socket, Connection, Response);

    if (Success) {
        RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
        if (World) {
            S2C_DATA_NFY_FORCE_WING_GRADE* Notify = PacketInit(S2C_DATA_NFY_FORCE_WING_GRADE);
            Notify->Command = S2C_NFY_FORCE_WING_GRADE;
            Notify->CharacterIndex = (UInt32)Character->CharacterIndex;
            Notify->ForceWingGrade = Character->ForceWingInfo.Info.Grade;
            BroadcastToWorld(Server, World, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notify);
        }
    }
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(FORCE_WING_LEVEL_UP) {
    if (!Client || !Character) goto error;
    if (Packet->Signature.Length < sizeof(*Packet) || Packet->Signature.Length < sizeof(*Packet) +
        ((UInt32)Packet->InventorySlotCount1 + (UInt32)Packet->InventorySlotCount2) * sizeof(UInt16)) goto error;

    Bool Success = RTCharacterForceWingLevelUp(
        Runtime,
        Character,
        Packet->ItemStackCount1,
        Packet->InventorySlotCount1,
        &Packet->InventorySlotIndex[0],
        Packet->ItemStackCount2,
        Packet->InventorySlotCount2,
        &Packet->InventorySlotIndex[Packet->InventorySlotCount1]
    );
    if (!Success) {
        LogMessageFormat(
            LOG_LEVEL_ERROR,
            "FORCE_WING_LEVEL_UP failed: character=%d grade=%u level=%u exp=%lld stacks=(%d,%d) slots=(%u,%u)",
            Client->CharacterDatabaseID,
            (UInt32)Character->ForceWingInfo.Info.Grade,
            (UInt32)Character->ForceWingInfo.Info.Level,
            (long long)Character->ForceWingInfo.Info.Exp,
            Packet->ItemStackCount1,
            Packet->ItemStackCount2,
            (UInt32)Packet->InventorySlotCount1,
            (UInt32)Packet->InventorySlotCount2
        );
    }

    S2C_DATA_FORCE_WING_LEVEL_UP* Response = PacketInit(S2C_DATA_FORCE_WING_LEVEL_UP);
    Response->Command = S2C_FORCE_WING_LEVEL_UP;
    Response->Success = Success ? 1 : 0;
    Response->ForceWingGrade = Character->ForceWingInfo.Info.Grade;
    Response->ForceWingLevel = Character->ForceWingInfo.Info.Level;
    Response->ForceWingExp = Character->ForceWingInfo.Info.Exp;
    Response->Unknown1 = 0;
    Response->AddedTrainingPointCount = Success ? RUNTIME_CHARACTER_FORCE_WING_LEVEL_TRAINING_POINT_COUNT : 0;
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(SET_FORCEWING_PRESET_SLOT) {
    if (!Client || !Character) goto error;

    S2C_DATA_SET_FORCEWING_PRESET_SLOT* Response = PacketInit(S2C_DATA_SET_FORCEWING_PRESET_SLOT);
    Response->Command = S2C_SET_FORCEWING_PRESET_SLOT;
    Response->Result = RTCharacterForceWingSetPresetTraining(
        Runtime,
        Character,
        Packet->PresetPageIndex,
        Packet->PresetSlotIndex,
        Packet->TrainingSlotIndex
    ) ? 0 : 1;
    if (Response->Result) LogMessageFormat(LOG_LEVEL_ERROR, "FORCEWING select training refused: character=%d page=%u slot=%u training=%u grade=%u level=%u",
        Client->CharacterDatabaseID, Packet->PresetPageIndex, Packet->PresetSlotIndex, Packet->TrainingSlotIndex,
        Character->ForceWingInfo.Info.Grade, Character->ForceWingInfo.Info.Level);

    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ADD_FORCEWING_TRAINING_LEVEL) {
    if (!Client || !Character) goto error;

    S2C_DATA_ADD_FORCEWING_TRAINING_LEVEL* Response = PacketInit(S2C_DATA_ADD_FORCEWING_TRAINING_LEVEL);
    Response->Command = S2C_ADD_FORCEWING_TRAINING_LEVEL;
    UInt8 TargetTrainingLevel = 0;
    if (RTCharacterForceWingAddTrainingLevel(
        Runtime,
        Character,
        Packet->PresetPageIndex,
        Packet->PresetSlotIndex,
        Packet->TrainingSlotIndex,
        Packet->AddedTrainingLevel,
        &TargetTrainingLevel
    )) {
        Response->Result = 0;
        Response->RemainingTrainingPointCount = Character->ForceWingInfo.Info.PresetTrainingPointCount[Packet->PresetPageIndex];
        Response->TrainingLevel = TargetTrainingLevel;
    } else {
        Response->Result = 1;
        Response->RemainingTrainingPointCount = (Packet->PresetPageIndex < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_COUNT) ? Character->ForceWingInfo.Info.PresetTrainingPointCount[Packet->PresetPageIndex] : 0;
        Response->TrainingLevel = 0;
        LogMessageFormat(LOG_LEVEL_ERROR, "FORCEWING add training refused: character=%d page=%u slot=%u training=%u add=%d points=%d grade=%u level=%u",
            Client->CharacterDatabaseID, Packet->PresetPageIndex, Packet->PresetSlotIndex, Packet->TrainingSlotIndex, Packet->AddedTrainingLevel,
            Response->RemainingTrainingPointCount, Character->ForceWingInfo.Info.Grade, Character->ForceWingInfo.Info.Level);
    }

    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(SET_ACTIVE_FORCEWING_PRESET) {
    if (!Client || !Character) goto error;

    S2C_DATA_SET_ACTIVE_FORCEWING_PRESET* Response = PacketInit(S2C_DATA_SET_ACTIVE_FORCEWING_PRESET);
    Response->Command = S2C_SET_ACTIVE_FORCEWING_PRESET;
    Response->Result = RTCharacterForceWingSetActivePreset(Runtime, Character, Packet->PresetPageIndex) ? 0 : 1;
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(ROLL_FORCEWING_ARRIVAL_SKILL) {
    if (!Client || !Character || Packet->Signature.Length < sizeof(*Packet)) goto error;

    S2C_DATA_ROLL_FORCEWING_ARRIVAL_SKILL* Response = PacketInit(S2C_DATA_ROLL_FORCEWING_ARRIVAL_SKILL);
    Response->Command = S2C_ROLL_FORCEWING_ARRIVAL_SKILL;
    if (sizeof(*Packet) + Packet->InventorySlotCount * sizeof(UInt16) != Packet->Signature.Length ||
        !RTCharacterForceWingRollArrivalSkill(
        Runtime,
        Character,
        Packet->SkillSlotIndex,
        Packet->InventorySlotCount,
        &Packet->InventorySlotIndex[0]
    )) {
        Response->Result = 1;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "FORCEWING arrival roll refused: character=%d slot=%u grade=%u materials=%u",
            Client->CharacterDatabaseID, Packet->SkillSlotIndex, Character->ForceWingInfo.Info.Grade, Packet->InventorySlotCount);
    } else {
        Response->Result = 0;
        memcpy(
            &Response->SkillSlot,
            &Character->ForceWingInfo.Info.ArrivalSkillSlots[Packet->SkillSlotIndex],
            sizeof(struct _RTForceWingArrivalSkillSlot)
        );
    }

    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(CHANGE_FORCEWING_ARRIVAL_SKILL) {
    if (!Client || !Character) goto error;

    S2C_DATA_CHANGE_FORCEWING_ARRIVAL_SKILL* Response = PacketInit(S2C_DATA_CHANGE_FORCEWING_ARRIVAL_SKILL);
    Response->Command = S2C_CHANGE_FORCEWING_ARRIVAL_SKILL;
    Response->Success = RTCharacterForceWingChangeArrivalSkill(Runtime, Character) ? 1 : 0;
    SocketSend(Socket, Connection, Response);
    return;

error:
    SocketDisconnect(Socket, Connection);
}

CLIENT_PROCEDURE_BINDING(SET_FORCEWING_TRAINING_SLOT_FLAGS) {
    if (!Client || !Character) goto error;

    for (Int32 Index = 0; Index < RUNTIME_CHARACTER_MAX_FORCE_WING_PRESET_PAGE_SIZE; Index++) {
        Character->ForceWingInfo.Info.TrainingUnlockFlags[Index] = Packet->Flags[Index];
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_FORCEWING;
    return;

error:
    SocketDisconnect(Socket, Connection);
}
