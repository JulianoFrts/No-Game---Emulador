#include "MythAuto.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include <stdio.h>
#include <string.h>

#define MYTH_AUTO_INTERVAL_MS 300
#define MYTH_AUTO_MAX_BUDGET 1000000

_Static_assert(sizeof(C2S_DATA_MYTH_AUTO) == 31, "C2S 4001 must be 31 bytes");
_Static_assert(sizeof(S2C_DATA_MYTH_AUTO) == 151, "S2C 4001 must be 151 bytes");
_Static_assert(sizeof(S2C_DATA_MYTH_AUTO_OPTIONS) == 879, "S2C 4002 must be 879 bytes");

static const struct _RTMythSlot* MythAutoFindSlot(RTCharacterRef Character, UInt8 SlotIndex) {
    for (Int32 Index = 0; Index < Character->MythInfo.SlotCount && Index < RUNTIME_CHARACTER_MAX_MYTH_SLOT_COUNT; Index++) {
        const struct _RTMythSlot* Slot = &Character->MythInfo.Slots[Index];
        if (Slot->SlotIndex == SlotIndex) return Slot;
    }
    return NULL;
}

static Bool MythAutoIsLearned(RTCharacterRef Character, Int32 SlotIndex) {
    if (SlotIndex <= 0) return true;
    const struct _RTMythSlot* Slot = MythAutoFindSlot(Character, (UInt8)SlotIndex);
    return Slot && Slot->Grade > 0;
}

static RTDataMythSlotInfoRef MythAutoSlotInfo(RTRuntimeDataContextRef Data, UInt8 PageIndex, UInt8 SlotIndex) {
    RTDataMythSlotPageRef Page = Data ? RTRuntimeDataMythSlotPageGet(Data, PageIndex) : NULL;
    return Page ? RTRuntimeDataMythSlotInfoGet(Page, SlotIndex) : NULL;
}

/* Maior nivel que a option alcanca neste slot, 0 = nao cai aqui. Cada option tem 2, 3, 5 ou 10 niveis */
static UInt8 MythAutoMaxGrade(RTDataMythRollPoolRef Pool, UInt32 ForceID) {
    UInt8 Max = 0;
    for (Int32 Index = 0; Pool && Index < Pool->MythRollEntryCount; Index++) {
        RTDataMythRollEntryRef Entry = &Pool->MythRollEntryList[Index];
        if ((UInt32)Entry->ForceID == ForceID && Entry->Weight > 0 && Entry->Grade > Max) Max = (UInt8)Entry->Grade;
    }
    return Max;
}

/* Nivel minimo pedido, limitado ao maximo da option: pedir Nv 8 numa option que so vai ate 5 aceita o Nv 5 */
static Bool MythAutoMatches(ClientContextRef Client, RTDataMythRollPoolRef Pool, const struct _RTMythSlot* Slot) {
    if (!Slot || Slot->Grade == 0) return false;
    for (Int32 Index = 0; Index < Client->MythAuto.ForceCount; Index++) {
        if (Client->MythAuto.ForceIDs[Index] != Slot->ForceID) continue;
        return Slot->Grade >= MIN(Client->MythAuto.MinGrade, MythAutoMaxGrade(Pool, Slot->ForceID));
    }
    return false;
}

static Void MythAutoSendStatus(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt8 State, const Char* Text) {
    const struct _RTMythSlot* Last = &Client->MythAuto.Last;
    S2C_DATA_MYTH_AUTO* Status = PacketInit(S2C_DATA_MYTH_AUTO);
    Status->Command = S2C_MYTH_AUTO;
    Status->State = State;
    Status->PageIndex = Client->MythAuto.PageIndex;
    Status->SlotIndex = Client->MythAuto.SlotIndex;
    Status->Grade = Last->Grade;
    Status->ValueType = (UInt8)(Last->Grade ? RTCharacterGetMythSlotValueType(Server->Runtime->Context, Last->SlotIndex, Last->ForceID) : 1);
    Status->ForceID = Last->ForceID;
    Status->Value = Last->Value;
    Status->Attempts = Client->MythAuto.Attempts;
    Status->Spent = Client->MythAuto.Spent;
    Status->Points = Character->MythInfo.Points;
    snprintf(Status->Text, sizeof(Status->Text), "%s", Text);
    SocketSend(Server->ClientSocket, Client->Connection, Status);
}

static Void MythAutoSendOptions(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt8 PageIndex, UInt8 SlotIndex) {
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    RTDataMythSlotInfoRef Info = MythAutoSlotInfo(Data, PageIndex, SlotIndex);
    RTDataMythRollPoolRef Pool = Info ? RTCharacterMythGetRollPool(Data, PageIndex, SlotIndex) : NULL;
    S2C_DATA_MYTH_AUTO_OPTIONS* Response = PacketInit(S2C_DATA_MYTH_AUTO_OPTIONS);
    Response->Command = S2C_MYTH_AUTO_OPTIONS;
    Response->PageIndex = PageIndex;
    Response->SlotIndex = SlotIndex;
    Response->CostPoint = (UInt16)(Info ? Info->CostPoint : 0);
    Response->Points = Character->MythInfo.Points;
    for (Int32 Index = 0; Pool && Index < Pool->MythRollEntryCount; Index++) {
        RTDataMythRollEntryRef Entry = &Pool->MythRollEntryList[Index];
        if (Entry->Weight <= 0) continue;
        Response->TotalWeight += (UInt32)Entry->Weight;
        if (Entry->Grade < 1 || Entry->Grade > MYTH_AUTO_MAX_GRADES) continue;
        Int32 Option = 0;
        while (Option < Response->OptionCount && Response->Options[Option].ForceID != (UInt32)Entry->ForceID) Option++;
        if (Option >= MYTH_AUTO_MAX_OPTIONS) continue;
        S2C_MYTH_AUTO_OPTION* Target = &Response->Options[Option];
        if (Option == Response->OptionCount) {
            Response->OptionCount++;
            Target->ForceID = (UInt32)Entry->ForceID;
            Target->ValueType = (UInt8)Entry->ValueType;
        }
        Target->Values[Entry->Grade - 1] = Entry->Value;
        Target->Weights[Entry->Grade - 1] += (UInt32)Entry->Weight;
        Target->MaxGrade = (UInt8)MAX(Target->MaxGrade, Entry->Grade);
    }
    SocketSend(Server->ClientSocket, Client->Connection, Response);
}

static Void MythAutoFinish(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const Char* Reason) {
    RTDataMythRollPoolRef Pool = RTCharacterMythGetRollPool(Server->Runtime->Context, Client->MythAuto.PageIndex, Client->MythAuto.SlotIndex);
    Bool Found = Client->MythAuto.Attempts && MythAutoMatches(Client, Pool, &Client->MythAuto.Last);
    Client->MythAuto.Running = false;
    if (Client->MythAuto.Attempts) {
        MythSendSlotLearn(Server->ClientSocket, Client->Connection, Server->Runtime, Character,
            Client->MythAuto.PageIndex, Client->MythAuto.SlotIndex, true);
    }
    MythAutoSendStatus(Server, Client, Character, Found ? MYTH_AUTO_STATE_FOUND : MYTH_AUTO_STATE_STOPPED, Reason);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_AUTO finished: character=%d slot=%u attempts=%u spent=%u points=%d force=%u value=%d grade=%u found=%d",
        Client->CharacterDatabaseID, (UInt32)Client->MythAuto.SlotIndex, Client->MythAuto.Attempts, Client->MythAuto.Spent,
        Character->MythInfo.Points, Client->MythAuto.Last.ForceID, Client->MythAuto.Last.Value, (UInt32)Client->MythAuto.Last.Grade, (Int32)Found);
}

static Void MythAutoStep(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Timestamp Now) {
    UInt8 Page = Client->MythAuto.PageIndex;
    UInt8 SlotIndex = Client->MythAuto.SlotIndex;
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    RTDataMythSlotInfoRef Info = MythAutoSlotInfo(Data, Page, SlotIndex);
    if (Client->MythAuto.StopRequested) return MythAutoFinish(Server, Client, Character, "parado por voc\xEA.");
    if (!Info) return MythAutoFinish(Server, Client, Character, "slot inv\xE1lido.");
    if (Character->MythInfo.Points < Info->CostPoint) {
        return MythAutoFinish(Server, Client, Character, "acabaram os Pontos M\xEDticos para outra tentativa.");
    }
    if (Client->MythAuto.Spent + (UInt32)Info->CostPoint > Client->MythAuto.Budget) {
        return MythAutoFinish(Server, Client, Character, "o limite de gasto n\xE3o d\xE1 para outra tentativa.");
    }

    Int32 PointsBefore = Character->MythInfo.Points;
    if (!RTCharacterMythLearnSlot(Server->Runtime, Character, Page, SlotIndex)) {
        return MythAutoFinish(Server, Client, Character, "n\xE3o foi poss\xEDvel sortear neste slot.");
    }
    const struct _RTMythSlot* Learned = MythAutoFindSlot(Character, SlotIndex);
    if (Learned) Client->MythAuto.Last = *Learned;
    Client->MythAuto.Attempts++;
    Client->MythAuto.Spent += (UInt32)(PointsBefore - Character->MythInfo.Points);
    Client->MythAuto.NextAt = Now + MYTH_AUTO_INTERVAL_MS;

    /* O aprendizado guarda o sorteio anterior para restaurar. O cliente so viu a propriedade de antes do Auto: e ela que volta */
    if (Client->MythAuto.HadOriginal) {
        Character->MythInfo.RestoreSlot = Client->MythAuto.Original;
        Character->MythInfo.HasRestoreSlot = 1;
    } else {
        memset(&Character->MythInfo.RestoreSlot, 0, sizeof(Character->MythInfo.RestoreSlot));
        Character->MythInfo.HasRestoreSlot = 0;
    }

    if (MythAutoMatches(Client, RTCharacterMythGetRollPool(Data, Page, SlotIndex), &Client->MythAuto.Last)) {
        MythAutoFinish(Server, Client, Character, "caiu o que voc\xEA marcou!");
    } else {
        MythAutoSendStatus(Server, Client, Character, MYTH_AUTO_STATE_RUNNING, "sorteando...");
    }
}

/* Motivo para recusar sem gastar nada, NULL = pode comecar */
static const Char* MythAutoCheckStart(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    RTDataMythSlotInfoRef Info = MythAutoSlotInfo(Data, Client->MythAuto.PageIndex, Client->MythAuto.SlotIndex);
    RTDataMythRollPoolRef Pool = Info ? RTCharacterMythGetRollPool(Data, Client->MythAuto.PageIndex, Client->MythAuto.SlotIndex) : NULL;
    if (Character->MythInfo.Level < 1) return "seu N\xEDvel M\xEDtico ainda n\xE3o foi liberado.";
    if (!Pool) return "escolha um slot da \xE1rvore.";
    if (Info->LockGroup > Character->MythInfo.UnlockedLockGroup) return "abra o cadeado dessa parte da \xE1rvore primeiro.";
    if (!MythAutoIsLearned(Character, Info->PreSlot) || !MythAutoIsLearned(Character, Info->PreSlot2)) {
        return "libere primeiro os slots anteriores a este.";
    }
    if (!Client->MythAuto.ForceCount) return "marque pelo menos uma option.";
    for (Int32 Index = 0; Index < Client->MythAuto.ForceCount; Index++) {
        if (!MythAutoMaxGrade(Pool, Client->MythAuto.ForceIDs[Index])) return "uma das options marcadas n\xE3o existe neste slot.";
    }
    if (MythAutoMatches(Client, Pool, MythAutoFindSlot(Character, Client->MythAuto.SlotIndex))) {
        return "este slot j\xE1 tem o que voc\xEA marcou. Nada foi gasto.";
    }
    if (Character->MythInfo.Points < Info->CostPoint) return "faltam Pontos M\xEDticos para uma tentativa.";
    if (Client->MythAuto.Budget < (UInt32)Info->CostPoint) return "o limite \xE9 menor que uma tentativa. Nada foi gasto.";
    return NULL;
}

CLIENT_PROCEDURE_BINDING(MYTH_AUTO) {
    if (!Client || !Character || !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Packet->Signature.Length != sizeof(*Packet)) return;
    if (Packet->Action == MYTH_AUTO_ACTION_QUERY) return MythAutoSendOptions(Server, Client, Character, Packet->PageIndex, Packet->SlotIndex);
    if (Packet->Action == MYTH_AUTO_ACTION_STOP) {
        if (Client->MythAuto.Running) Client->MythAuto.StopRequested = true;
        return;
    }
    if (Packet->Action != MYTH_AUTO_ACTION_START || Client->MythAuto.Running) return;

    memset(&Client->MythAuto, 0, sizeof(Client->MythAuto));
    Client->MythAuto.PageIndex = Packet->PageIndex;
    Client->MythAuto.SlotIndex = Packet->SlotIndex;
    Client->MythAuto.MinGrade = (UInt8)MIN(MAX(Packet->MinGrade, 1), MYTH_AUTO_MAX_GRADES);
    Client->MythAuto.Budget = MIN(Packet->Budget, MYTH_AUTO_MAX_BUDGET);
    Client->MythAuto.CharacterDatabaseID = Client->CharacterDatabaseID;
    Client->MythAuto.ForceCount = (UInt8)MIN(Packet->ForceCount, MYTH_AUTO_MAX_FORCES);
    for (Int32 Index = 0; Index < Client->MythAuto.ForceCount; Index++) Client->MythAuto.ForceIDs[Index] = Packet->ForceIDs[Index];

    const Char* Refusal = MythAutoCheckStart(Server, Client, Character);
    if (Refusal) return MythAutoSendStatus(Server, Client, Character, MYTH_AUTO_STATE_REFUSED, Refusal);

    const struct _RTMythSlot* Current = MythAutoFindSlot(Character, Client->MythAuto.SlotIndex);
    if (Current && Current->Grade > 0) {
        Client->MythAuto.Original = *Current;
        Client->MythAuto.HadOriginal = true;
    }
    Client->MythAuto.Running = true;
    MythAutoSendStatus(Server, Client, Character, MYTH_AUTO_STATE_RUNNING, "sorteando...");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "MYTH_AUTO started: character=%d slot=%u budget=%u points=%d forces=%u,%u,%u min_grade=%u",
        Client->CharacterDatabaseID, (UInt32)Client->MythAuto.SlotIndex, Client->MythAuto.Budget, Character->MythInfo.Points,
        Client->MythAuto.ForceIDs[0], Client->MythAuto.ForceIDs[1], Client->MythAuto.ForceIDs[2], (UInt32)Client->MythAuto.MinGrade);
}

Void MythAutoUpdate(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket || !Server->Runtime) return;
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->MythAuto.Running || Client->MythAuto.NextAt > Now) continue;
        RTCharacterRef Character = Client->CharacterEntity.Serial ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
        /* Saiu do jogo ou trocou de personagem: cada tentativa ja esta no personagem, so para */
        if (!Character || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) ||
            Client->ReturnToSelectionPending || Client->ChannelTransferNotified ||
            Client->MythAuto.CharacterDatabaseID != Client->CharacterDatabaseID) {
            memset(&Client->MythAuto, 0, sizeof(Client->MythAuto));
            continue;
        }
        MythAutoStep(Server, Client, Character, Now);
    }
}
