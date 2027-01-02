#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "AltarProtocol.h"
#include "AltarState.h"
#include <openssl/rand.h>
#include <time.h>

/* Altar Interior (EP42): subir objeto (3090), recarregar orbe (3091), invocar peregrino (3092), escolher o principal (3093),
 * dar presente (3095) e registrar material (3097). Regras em RuntimeLib/Altar.c. */

static Bool AltarDraw(Void* Context, UInt32 Bound, UInt32* Ticket) {
    (void)Context;
    if (!Bound) return false;
    /* Descarta os valores que deixariam o sorteio desigual */
    UInt32 Word, Threshold = (UInt32)(0u - Bound) % Bound;
    do { if (RAND_bytes((unsigned char*)&Word, sizeof(Word)) != 1) return false; } while (Word < Threshold);
    *Ticket = Word % Bound;
    return true;
}

static Void AltarLogInvalid(ClientContextRef Client, UInt16 Command, const UInt8* Packet, UInt16 Length) {
    Char Text[3 * 64 + 1] = { 0 };
    for (Int32 Index = 0; Index < Length && Index < 64; Index++) snprintf(Text + 3 * Index, 4, "%02X ", Packet[Index]);
    LogMessageFormat(LOG_LEVEL_WARNING, "Altar %u: unexpected layout character=%d length=%u bytes=%s",
        (unsigned)Command, Client ? Client->CharacterDatabaseID : 0, (unsigned)Length, Text);
}

static Void AltarLogBonus(Int32 CharacterID, RTCharacterRef Character) {
    const struct _RTAltarInfo* Info = &Character->AltarInfo;
    LogMessageFormat(LOG_LEVEL_INFO, "Altar bonus: character=%d condition=%d main=%d rank=%d hp=%d hp_max=%d",
        CharacterID, RTAltarCondition(Info), Info->MainPilgrim, Info->PilgrimRanks[MAX(Info->MainPilgrim, 1) - 1],
        RTCharacterAltarForce(Character, 1), Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX]);
}

Void AltarUpdateBonus(RTRuntimeRef Runtime, Int32 CharacterID, RTCharacterRef Character) {
    struct _RTAltarInfo* Info = &Character->AltarInfo;
    if (!Info->Loaded || Info->ConditionPoints <= 0) return;
    const Int32 Before = RTAltarCondition(Info);
    RTAltarDecay(Info, (Int64)time(NULL));
    if (RTAltarCondition(Info) == Before) return;
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    AltarLogBonus(CharacterID, Character);
}

static Void AltarHandle(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTCharacterRef Character, const Void* Packet, UInt16 Length, UInt16 Command) {
    struct _AltarRequest Request;
    struct _AltarOutcome Outcome;
    struct _RTAltarInfo State;
    struct _RTCharacterInventoryInfo Inventory;
    UInt32 Result = RUNTIME_ALTAR_FAILED;
    Int64 Now = (Int64)time(NULL);
    Bool UsesItems = Command != ALTAR_OPCODE_LEVEL_UP && Command != ALTAR_OPCODE_SET_MAIN_PILGRIM;

    memset(&Outcome, 0, sizeof(Outcome));
    if (Character) State = Character->AltarInfo;
    if (!Character || !State.Loaded) RTAltarReset(&State);
    RTAltarDecay(&State, Now);

    Bool Parsed = AltarParseRequest(Packet, Length, Command, &Request);
    if (!Client || !Character || Client->ClientVersion != 681 || !(Client->Flags & CLIENT_FLAGS_VERIFIED) ||
        !Character->AltarInfo.Loaded) goto reply;
    if (!Parsed) {
        AltarLogInvalid(Client, Command, Packet, Length);
        Result = RUNTIME_ALTAR_INVALID_DATA;
        goto reply;
    }
    if (!RTCharacterQuestFlagIsSet(Character, RUNTIME_ALTAR_QUEST_ID)) { Result = RUNTIME_ALTAR_QUEST_REQUIRED; goto reply; }
    if (UsesItems) {
        /* O inventario do banco precisa estar igual ao da memoria: a gravacao compara os dois e troca tudo de uma vez */
        if ((Character->SyncState.PendingMask & RUNTIME_CHARACTER_SYNC_INVENTORY) ||
            (Character->SyncMask & RUNTIME_CHARACTER_SYNC_INVENTORY)) {
            Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
            goto reply;
        }
        Inventory = Character->InventoryInfo;
    }

    switch (Command) {
        case ALTAR_OPCODE_LEVEL_UP:
            Result = RTAltarLevelUpObject(&State, (Int32)Request.Object);
            break;
        case ALTAR_OPCODE_REGISTER_MATERIAL:
            Result = Request.Value < RUNTIME_ALTAR_MATERIAL_COUNT
                ? RTAltarRegisterMaterial(Runtime, &State, &Inventory, (Int32)Request.Object, (Int32)Request.Value,
                    Request.SlotCount, Request.Slots, Now)
                : RUNTIME_ALTAR_INVALID_MATERIAL;
            break;
        case ALTAR_OPCODE_INSERT_ORB:
            Result = Request.Value <= RUNTIME_ALTAR_ORB_LIMIT
                ? RTAltarInsertOrb(Runtime, &State, &Inventory, (Int32)Request.Object, (Int32)Request.Value,
                    Request.SlotCount, Request.Slots, Now)
                : RUNTIME_ALTAR_WRONG_ITEM_COUNT;
            break;
        case ALTAR_OPCODE_SUMMON:
            Result = RTAltarSummon(Runtime, &State, &Inventory, (Int32)Request.Value, Request.SlotCount, Request.Slots,
                Request.GemSlotCount, Request.GemSlots, Now, AltarDraw, NULL, Outcome.Summoned);
            break;
        case ALTAR_OPCODE_SET_MAIN_PILGRIM:
            Result = RTAltarSetMainPilgrim(&State, (Int32)Request.Pilgrim);
            break;
        case ALTAR_OPCODE_GIVE_GIFT:
            Result = RTAltarGiveGift(Runtime, &State, &Inventory, (Int32)Request.Pilgrim, Request.GiftSlot, (Int32)Request.Value,
                Request.SlotCount, Request.Slots, Now, &Outcome.ExpGained, &Outcome.Prize);
            break;
        default:
            break;
    }
    if (Result != RUNTIME_ALTAR_SUCCESS) goto reply;

    Int32 Committed = AltarStateCommit(Client->Account.AccountID, Client->CharacterDatabaseID, &State,
        UsesItems ? &Character->InventoryInfo : NULL, UsesItems ? &Inventory : NULL);
    if (Committed < 0) {
        /* Pode ter gravado ou nao: encerra a sessao para o estado certo vir do banco, sem salvar o inventario antigo por cima */
        Character->AltarInfo.Loaded = false;
        LogMessageFormat(LOG_LEVEL_ERROR, "Altar %u: uncertain commit, reconnect required: character=%d",
            (unsigned)Command, Client->CharacterDatabaseID);
        SocketDisconnect(Socket, Connection);
        return;
    }
    if (!Committed) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Altar %u: commit refused (inventory or revision mismatch): character=%d",
            (unsigned)Command, Client->CharacterDatabaseID);
        State = Character->AltarInfo;
        RTAltarDecay(&State, Now);
        Result = RUNTIME_ALTAR_FAILED;
        goto reply;
    }
    Character->AltarInfo = State;
    if (UsesItems) Character->InventoryInfo = Inventory;
    /* Condicao, principal ou rank podem ter mudado */
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    AltarLogBonus(Client->CharacterDatabaseID, Character);

reply:
    LogMessageFormat(LOG_LEVEL_INFO, "Altar %u: character=%d object=%u pilgrim=%u value=%u slots=%u result=%u condition=%d points=%d",
        (unsigned)Command, Client ? Client->CharacterDatabaseID : 0, (unsigned)Request.Object, (unsigned)Request.Pilgrim,
        (unsigned)Request.Value, (unsigned)Request.SlotCount, (unsigned)Result, RTAltarCondition(&State), State.ConditionPoints);
    if (Result == RUNTIME_ALTAR_SUCCESS && Command == ALTAR_OPCODE_SUMMON) {
        const Int32* S = Outcome.Summoned;
        LogMessageFormat(LOG_LEVEL_INFO, "Altar 3092: character=%d summoned=%d,%d,%d,%d,%d,%d,%d,%d,%d,%d", Client->CharacterDatabaseID,
            S[0], S[1], S[2], S[3], S[4], S[5], S[6], S[7], S[8], S[9]);
    }
    if (Result == RUNTIME_ALTAR_SUCCESS && Command == ALTAR_OPCODE_GIVE_GIFT) {
        LogMessageFormat(LOG_LEVEL_INFO, "Altar 3095: character=%d pilgrim=%u rank=%d exp=%d gained=%d prize=%llu",
            Client->CharacterDatabaseID, (unsigned)Request.Pilgrim, State.PilgrimRanks[Request.Pilgrim - 1],
            State.PilgrimExp[Request.Pilgrim - 1], Outcome.ExpGained, (unsigned long long)Outcome.Prize.Item.Serial);
    }
    {
        UInt8* Response = (UInt8*)_PacketInit(AltarResponseSize(Command), true);
        AltarBuildResponse(Response, Command, Result, &Request, &Outcome, &State);
        SocketSend(Socket, Connection, Response);
    }
}

CLIENT_PROCEDURE_BINDING(ALTAR_LEVEL_UP) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_LEVEL_UP);
}
CLIENT_PROCEDURE_BINDING(ALTAR_INSERT_ORB) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_INSERT_ORB);
}
CLIENT_PROCEDURE_BINDING(ALTAR_SUMMON) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_SUMMON);
}
CLIENT_PROCEDURE_BINDING(ALTAR_SET_MAIN_PILGRIM) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_SET_MAIN_PILGRIM);
}
CLIENT_PROCEDURE_BINDING(ALTAR_GIVE_GIFT) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_GIVE_GIFT);
}
CLIENT_PROCEDURE_BINDING(ALTAR_REGISTER_MATERIAL) {
    AltarHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, ALTAR_OPCODE_REGISTER_MATERIAL);
}
