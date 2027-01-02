#include "StellarAuto.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "EventPass.h"
#include "GMCommands.h"
#include "Server.h"
#include "StellarProtocol.h"
#include "StellarState.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STELLAR_AUTO_INTERVAL_MS 300
#define STELLAR_AUTO_SAVE_TIMEOUT_MS 10000
#define STELLAR_AUTO_MAX_BUDGET 1000000
#define STELLAR_AUTO_MAX_FORCES 3
#define STELLAR_AUTO_COMMAND_IMPRINT 2936

/* Nome para digitar no comando e nome mostrado (cp1252). Codigos dos option pools do stellar_link_rates.xml. */
static const struct { UInt32 ForceID; const Char* Alias; const Char* Name; } kStellarForces[] = {
    { 45, "for", "FOR" },
    { 47, "des", "DES" },
    { 46, "int", "INT" },
    { 1, "hp", "HP" },
    { 5, "defesa", "Defesa" },
    { 113, "ataque", "Todos os Ataques" },
    { 8, "danocritico", "Dano Cr\xEDtico" },
    { 80, "perfuracao", "Perfura\xE7\xE3o" },
    { 71, "bloqueio", "Ignorar Bloqueio" },
    { 72, "acerto", "Ignorar Acerto" },
    { 73, "reducao", "Ignorar Redu\xE7\xE3o de Dano" },
    { 37, "curahp", "Recupera\xE7\xE3o de HP" },
    { 98, "rescritico", "Resist. Dano Cr\xEDtico" },
    { 132, "normal", "Dano Normal UP" },
    { 139, "cancperf", "Cancelar Ign. Perfura\xE7\xE3o" },
    { 150, "restecnica", "Resist. T\xE9" "cnica Amp" },
    { 155, "defesapve", "PVE Defesa" },
    { 156, "reducaopve", "PVE Redu\xE7\xE3o de Dano" },
    { 157, "ignperfpve", "PVE Ignorar Perfura\xE7\xE3o" },
    { 158, "criticopve", "PVE Dano Cr\xEDtico" },
    { 163, "perfpve", "PVE Perfura\xE7\xE3o" },
};

static const struct { const Char* Alias; const Char* Name; } kStellarGrades[5] = {
    { "desejo", "Desejo" }, { "dor", "Dor" }, { "furia", "F\xFAria" }, { "oblivio", "Obl\xEDvio" }, { "vacuo", "V\xE1" "cuo" },
};

static const Char* StellarAutoForceName(UInt32 ForceID) {
    for (size_t Index = 0; Index < sizeof(kStellarForces) / sizeof(kStellarForces[0]); Index++) {
        if (kStellarForces[Index].ForceID == ForceID) return kStellarForces[Index].Name;
    }
    return "?";
}

static const Char* StellarAutoForceAlias(UInt32 ForceID) {
    for (size_t Index = 0; Index < sizeof(kStellarForces) / sizeof(kStellarForces[0]); Index++) {
        if (kStellarForces[Index].ForceID == ForceID) return kStellarForces[Index].Alias;
    }
    return NULL;
}

/* Minusculas e sem acento (o chat chega em cp1252), para "Vacuo", "vácuo" e "VACUO" valerem igual */
static Char StellarAutoFoldChar(Char Value) {
    UInt8 Byte = (UInt8)Value;
    if (Byte >= 'A' && Byte <= 'Z') return (Char)(Byte + 32);
    if (Byte >= 0xC0 && Byte <= 0xDE) Byte = (UInt8)(Byte + 0x20);
    if (Byte >= 0xE0 && Byte <= 0xE5) return 'a';
    if (Byte == 0xE7) return 'c';
    if (Byte >= 0xE8 && Byte <= 0xEB) return 'e';
    if (Byte >= 0xEC && Byte <= 0xEF) return 'i';
    if (Byte >= 0xF2 && Byte <= 0xF6) return 'o';
    if (Byte >= 0xF9 && Byte <= 0xFC) return 'u';
    return (Char)Byte;
}

static RTDataStellarRateRuleRef StellarAutoFindRule(RTRuntimeDataContextRef Data, Int32 Group, Int32 Line, Int32 MaterialCount) {
    for (Int32 Index = 0; Index < Data->StellarRateRuleCount; Index++) {
        RTDataStellarRateRuleRef Rule = &Data->StellarRateRuleList[Index];
        if (Rule->Group == Group && Rule->Line == Line && (!MaterialCount || Rule->MaterialCount == MaterialCount)) return Rule;
    }
    return NULL;
}

static Bool StellarAutoPoolHasForce(RTDataStellarOptionPoolRef Pool, UInt32 ForceID) {
    for (Int32 Index = 0; Pool && Index < Pool->StellarOptionDrawCount; Index++) {
        if ((UInt32)Pool->StellarOptionDrawList[Index].ForceID == ForceID && Pool->StellarOptionDrawList[Index].Weight > 0) return true;
    }
    return false;
}

static Bool StellarAutoPoolHasGrade(RTDataStellarGradePoolRef Pool, UInt8 MinGrade) {
    for (Int32 Index = 0; Pool && Index < Pool->StellarGradeDrawCount; Index++) {
        if (Pool->StellarGradeDrawList[Index].Grade >= MinGrade && Pool->StellarGradeDrawList[Index].Weight > 0) return true;
    }
    return false;
}

static Bool StellarAutoMatches(ClientContextRef Client, const struct _RTStellarLinkSlot* Slot) {
    if (Slot->Grade < Client->StellarAuto.MinGrade) return false;
    for (Int32 Index = 0; Index < Client->StellarAuto.ForceCount; Index++) {
        if (Client->StellarAuto.ForceIDs[Index] == Slot->ForceID) return true;
    }
    return false;
}

/* Item que a linha gasta com essa quantidade (Selena), 0 = quantidade que nao existe */
static UInt32 StellarAutoMaterialItem(RTRuntimeDataContextRef Data, Int32 Group, Int32 Line, UInt32 MaterialCount) {
    RTDataStellarGroupRef GroupData = RTRuntimeDataStellarGroupGet(Data, Group);
    RTDataStellarLineRef LineData = GroupData ? RTRuntimeDataStellarLineGet(GroupData, Line) : NULL;
    for (Int32 Index = 0; LineData && Index < LineData->StellarGradeCount; Index++) {
        if ((UInt32)LineData->StellarGradeList[Index].ItemCount == MaterialCount) return (UInt32)LineData->StellarGradeList[Index].ItemID;
    }
    return 0;
}

static UInt32 StellarAutoFindMaterials(RTCharacterRef Character, UInt32 ItemID, UInt16* OutSlots) {
    UInt32 Count = 0;
    Int64 Now = (Int64)time(NULL);
    for (UInt32 Index = 0; ItemID && Index < Character->InventoryInfo.Count && Count < RUNTIME_INVENTORY_TOTAL_SIZE; Index++) {
        const struct _RTItemSlot* Slot = &Character->InventoryInfo.Slots[Index];
        if ((Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (ItemID & RUNTIME_ITEM_MASK_INDEX) ||
            Slot->SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE || Slot->ItemOptions > INT64_MAX ||
            RTItemDurationIsExpired(Slot->ItemDuration, Now)) continue;
        OutSlots[Count++] = Slot->SlotIndex;
    }
    return Count;
}

/* Andamento para a janela da DLL. Cliente sem a janela (comando !estelar) nunca recebe este pacote. */
static Void StellarAutoSendStatus(ServerContextRef Server, ClientContextRef Client, UInt8 State, const Char* Text) {
    if (!Client->StellarAuto.FromWindow) return;
    S2C_DATA_STELLAR_AUTO* Status = PacketInit(S2C_DATA_STELLAR_AUTO);
    Status->Command = S2C_STELLAR_AUTO;
    Status->State = State;
    Status->Grade = Client->StellarAuto.Last.Grade;
    Status->ForceID = Client->StellarAuto.Last.ForceID;
    Status->Value = Client->StellarAuto.Last.Value;
    Status->Attempts = Client->StellarAuto.Attempts;
    Status->Spent = Client->StellarAuto.Spent;
    snprintf(Status->Text, sizeof(Status->Text), "%s", Text);
    SocketSend(Server->ClientSocket, Client->Connection, Status);
}

/* Pedido recusado sem gastar nada: avisa no chat e na janela */
static Void StellarAutoRefuse(ServerContextRef Server, ClientContextRef Client, const Char* Text) {
    Char Notice[240];
    snprintf(Notice, sizeof(Notice), "Estelar Auto: %s", Text);
    GMSendNotice(Server, Client, Notice);
    StellarAutoSendStatus(Server, Client, STELLAR_AUTO_STATE_REFUSED, Text);
}

/* O cliente desconta so a selecao dele quando chega a resposta 2936. O S2C 414 regrava cada pilha com a quantidade certa. */
static Void StellarAutoResendMaterials(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 ItemID) {
    UInt16 Slots[RUNTIME_INVENTORY_TOTAL_SIZE];
    UInt32 Count = StellarAutoFindMaterials(Character, ItemID, Slots);
    if (!Count) return;
    S2C_DATA_NFY_CREATE_ITEM* Notification = PacketInit(S2C_DATA_NFY_CREATE_ITEM);
    Notification->Command = S2C_NFY_CREATE_ITEM;
    Notification->ItemType = 0;
    Notification->ItemCount = 0;
    for (UInt32 Index = 0; Index < Count; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, Slots[Index]);
        if (!Slot) continue;
        S2C_NFY_CREATE_ITEM_SLOT* Item = PacketAppendStruct(S2C_NFY_CREATE_ITEM_SLOT);
        Item->ItemID = Slot->Item.Serial;
        Item->ItemOptions = Slot->ItemOptions;
        Item->InventorySlotIndex = Slot->SlotIndex;
        Item->ItemDuration = Slot->ItemDuration.Serial;
        Notification->ItemCount++;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

/* Encerra e manda a unica resposta do pedido. Sem nenhuma tentativa feita, a resposta leva o codigo de erro. */
static Void StellarAutoFinish(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const Char* Reason, UInt32 Error) {
    struct _RTStellarLinkSlot Result = Client->StellarAuto.Last;
    UInt32 Attempts = Client->StellarAuto.Attempts;
    Client->StellarAuto.Running = false;
    if (!Attempts) {
        memset(&Result, 0, sizeof(Result));
        Result.Group = Client->StellarAuto.Group;
        Result.Line = Client->StellarAuto.Line;
        Result.Slot = Client->StellarAuto.Slot;
        if (!Error) Error = RUNTIME_STELLAR_TRY_AGAIN;
    } else {
        Error = RUNTIME_STELLAR_SUCCESS;
        RTCharacterInitializeAttributes(Server->Runtime, Character);
    }

    UInt8* Response = (UInt8*)_PacketInit(26, true);
    if (StellarBuildResponse(Response, 26, STELLAR_AUTO_COMMAND_IMPRINT, &Result, Error)) {
        SocketSend(Server->ClientSocket, Client->Connection, Response);
    }

    Char Text[240];
    if (Attempts) {
        StellarAutoResendMaterials(Server, Client, Character, StellarAutoMaterialItem(Server->Runtime->Context,
            Client->StellarAuto.Group, Client->StellarAuto.Line, Client->StellarAuto.MaterialCount));
        snprintf(Text, sizeof(Text), "Estelar Auto: %s Ficou %s +%d (%s). Tentativas: %u, gasto: %u.", Reason,
            StellarAutoForceName(Result.ForceID), Result.Value,
            Result.Grade >= 1 && Result.Grade <= 5 ? kStellarGrades[Result.Grade - 1].Name : "?", Attempts, Client->StellarAuto.Spent);
    } else {
        snprintf(Text, sizeof(Text), "Estelar Auto: %s Nada foi gasto.", Reason);
    }
    GMSendNotice(Server, Client, Text);
    StellarAutoSendStatus(Server, Client, Attempts && StellarAutoMatches(Client, &Result) ? STELLAR_AUTO_STATE_FOUND :
        STELLAR_AUTO_STATE_STOPPED, Reason);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "STELLAR_AUTO finished: character=%d line=%u slot=%u attempts=%u spent=%u force=%u value=%d grade=%u error=%u",
        Client->CharacterDatabaseID, (UInt32)Client->StellarAuto.Line, (UInt32)Client->StellarAuto.Slot, Attempts,
        Client->StellarAuto.Spent, Result.ForceID, Result.Value, (UInt32)Result.Grade, Error);
}

static Void StellarAutoStep(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Timestamp Now) {
    if (!RTCharacterIsAlive(Server->Runtime, Character)) return StellarAutoFinish(Server, Client, Character, "seu personagem morreu.", 0);
    if (Client->StellarAuto.StopRequested) return StellarAutoFinish(Server, Client, Character, "parado por voc\xEA.", 0);
    if (Client->StellarAuto.Spent + Client->StellarAuto.MaterialCount > Client->StellarAuto.Budget) {
        return StellarAutoFinish(Server, Client, Character, "o limite de gasto n\xE3o d\xE1 para outra tentativa.", 0);
    }
    /* A funcao SQL confere o inventario gravado: espera o que ainda nao foi salvo (item pego do chao, por exemplo) */
    if ((Character->SyncState.PendingMask | Character->SyncMask) & RUNTIME_CHARACTER_SYNC_INVENTORY) {
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
        if (!Client->StellarAuto.BlockedSince) Client->StellarAuto.BlockedSince = Now;
        if (Now - Client->StellarAuto.BlockedSince >= STELLAR_AUTO_SAVE_TIMEOUT_MS) {
            StellarAutoFinish(Server, Client, Character, "o invent\xE1rio demorou para ser salvo.", 0);
        }
        return;
    }
    Client->StellarAuto.BlockedSince = 0;

    struct _RTStellarLinkRequest Request = { 0 };
    Request.Group = Client->StellarAuto.Group;
    Request.Line = Client->StellarAuto.Line;
    Request.Slot = Client->StellarAuto.Slot;
    Request.MaterialCount = Client->StellarAuto.MaterialCount;
    Request.KeepOneUnit = true;
    Request.MaterialSlotCount = StellarAutoFindMaterials(Character, StellarAutoMaterialItem(Server->Runtime->Context,
        Request.Group, Request.Line, Request.MaterialCount), Request.MaterialSlots);

    struct _RTCharacterInventoryInfo Inventory;
    struct _RTStellarLinkChange Change = { .Inventory = &Inventory };
    UInt32 Error = RUNTIME_STELLAR_MATERIAL_SHORTAGE;
    if (!Request.MaterialSlotCount || !RTStellarLinkPrepareDetailed(Server->Runtime, &Character->StellarLinkInfo,
            &Character->InventoryInfo, &Request, (Int64)time(NULL), StellarRandomDraw, NULL, &Change, &Error)) {
        return StellarAutoFinish(Server, Client, Character, Error == RUNTIME_STELLAR_MATERIAL_SHORTAGE ?
            "acabou a Selena (o Auto deixa 1 em cada pilha)." : "n\xE3o foi poss\xEDvel sortear neste slot.", Error);
    }
    Int32 Committed = StellarStateCommit(Client->Account.AccountID, Client->CharacterDatabaseID,
        &Character->StellarLinkInfo, &Character->InventoryInfo, &Change);
    if (Committed != 1) {
        /* Igual a Impressao normal: resultado incerto encerra a sessao para recarregar do banco */
        Client->StellarAuto.Running = false;
        Character->StellarLinkInfo.Loaded = false;
        LogMessageFormat(LOG_LEVEL_ERROR, "STELLAR_AUTO commit rejected/uncertain: character=%d status=%d; reconnect required",
            Client->CharacterDatabaseID, Committed);
        SocketDisconnect(Server->ClientSocket, Client->Connection);
        return;
    }
    Character->InventoryInfo = Inventory;
    Character->StellarLinkInfo = Change.State;
    Client->StellarAuto.Last = Change.Result;
    Client->StellarAuto.Attempts++;
    Client->StellarAuto.Spent += Client->StellarAuto.MaterialCount;
    Client->StellarAuto.NextAt = Now + STELLAR_AUTO_INTERVAL_MS;
    EventPassCount(Server, Client, EVENT_PASS_MISSION_STELLAR_LINK, 0, 1);
    if (StellarAutoMatches(Client, &Change.Result)) StellarAutoFinish(Server, Client, Character, "caiu o que voc\xEA marcou!", 0);
    else StellarAutoSendStatus(Server, Client, STELLAR_AUTO_STATE_RUNNING, "sorteando...");
}

/* Clique em Impressao com o Auto preparado. false = recusado: OnStellar.c responde com Error e nada e gasto. */
static Bool StellarAutoStart(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character,
    const struct _RTStellarLinkRequest* Request, UInt32* Error) {
    *Error = RUNTIME_STELLAR_TRY_AGAIN;
    Client->StellarAuto.Armed = false;
    if (Client->StellarAuto.CharacterDatabaseID != Client->CharacterDatabaseID) return false;
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    RTDataStellarRateRuleRef Rule = StellarAutoFindRule(Data, Request->Group, Request->Line, (Int32)Request->MaterialCount);
    if (!Rule || !Request->MaterialCount) {
        StellarAutoRefuse(Server, Client, "n\xE3o h\xE1 sorteio para esse slot com essa quantidade de Selena.");
        return false;
    }

    Char Text[120];
    RTDataStellarOptionPoolRef Options = RTRuntimeDataStellarOptionPoolGet(Data, Rule->OptionPool);
    for (Int32 Index = 0; Index < Client->StellarAuto.ForceCount; Index++) {
        if (StellarAutoPoolHasForce(Options, Client->StellarAuto.ForceIDs[Index])) continue;
        snprintf(Text, sizeof(Text), "%s n\xE3o existe no anel %d. Veja as options com !estelar lista %d.",
            StellarAutoForceName(Client->StellarAuto.ForceIDs[Index]), (Int32)Request->Line, (Int32)Request->Line);
        StellarAutoRefuse(Server, Client, Text);
        return false;
    }
    if (!StellarAutoPoolHasGrade(RTRuntimeDataStellarGradePoolGet(Data, Rule->GradePool), Client->StellarAuto.MinGrade)) {
        StellarAutoRefuse(Server, Client, "essa quantidade de Selena n\xE3o sorteia o link que voc\xEA pediu.");
        return false;
    }
    for (Int32 Index = 0; Index < Character->StellarLinkInfo.Count; Index++) {
        const struct _RTStellarLinkSlot* Slot = &Character->StellarLinkInfo.Slots[Index];
        if (Slot->Group == Request->Group && Slot->Line == Request->Line && Slot->Slot == Request->Slot && StellarAutoMatches(Client, Slot)) {
            StellarAutoRefuse(Server, Client, "este slot j\xE1 tem o que voc\xEA marcou. Nada foi gasto.");
            return false;
        }
    }
    if (Client->StellarAuto.Budget < Request->MaterialCount) {
        StellarAutoRefuse(Server, Client, "o limite \xE9 menor que uma tentativa. Nada foi gasto.");
        return false;
    }

    Client->StellarAuto.Group = Request->Group;
    Client->StellarAuto.Line = Request->Line;
    Client->StellarAuto.Slot = Request->Slot;
    Client->StellarAuto.MaterialCount = Request->MaterialCount;
    Client->StellarAuto.Spent = 0;
    Client->StellarAuto.Attempts = 0;
    Client->StellarAuto.BlockedSince = 0;
    Client->StellarAuto.NextAt = 0;
    Client->StellarAuto.StopRequested = false;
    memset(&Client->StellarAuto.Last, 0, sizeof(Client->StellarAuto.Last));
    Client->StellarAuto.Running = true;
    if (Client->StellarAuto.FromWindow) StellarAutoSendStatus(Server, Client, STELLAR_AUTO_STATE_RUNNING, "sorteando...");
    else GMSendNotice(Server, Client, "Estelar Auto: sorteando... Para parar, digite !estelar parar.");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "STELLAR_AUTO started: character=%d line=%u slot=%u materials=%u budget=%u forces=%u,%u,%u min_grade=%u",
        Client->CharacterDatabaseID, (UInt32)Request->Line, (UInt32)Request->Slot, Request->MaterialCount, Client->StellarAuto.Budget,
        Client->StellarAuto.ForceIDs[0], Client->StellarAuto.ForceIDs[1], Client->StellarAuto.ForceIDs[2], (UInt32)Client->StellarAuto.MinGrade);
    return true;
}

static Void StellarAutoSendList(ServerContextRef Server, ClientContextRef Client, Int32 Line) {
    RTRuntimeDataContextRef Data = Server->Runtime->Context;
    RTDataStellarRateRuleRef Rule = StellarAutoFindRule(Data, 1, Line, 0);
    RTDataStellarOptionPoolRef Pool = Rule ? RTRuntimeDataStellarOptionPoolGet(Data, Rule->OptionPool) : NULL;
    if (!Pool) return GMSendNotice(Server, Client, "Uso: !estelar lista 1 (an\xE9is de 1 a 5).");
    Char Text[240];
    Int32 Length = snprintf(Text, sizeof(Text), "Anel %d:", Line);
    for (Int32 Index = 0; Index < Pool->StellarOptionDrawCount; Index++) {
        const Char* Alias = StellarAutoForceAlias((UInt32)Pool->StellarOptionDrawList[Index].ForceID);
        if (Alias && Length < (Int32)sizeof(Text) - 20) Length += snprintf(Text + Length, sizeof(Text) - (size_t)Length, " %s", Alias);
    }
    GMSendNotice(Server, Client, Text);
}

/* Prepara o Auto: o proximo clique em Impressao comeca o sorteio */
static Void StellarAutoArm(ClientContextRef Client, const UInt32* Forces, Int32 ForceCount, UInt8 MinGrade, UInt32 Budget, Bool FromWindow) {
    memset(&Client->StellarAuto, 0, sizeof(Client->StellarAuto));
    Client->StellarAuto.ForceCount = (UInt8)ForceCount;
    for (Int32 Index = 0; Index < ForceCount; Index++) Client->StellarAuto.ForceIDs[Index] = Forces[Index];
    Client->StellarAuto.MinGrade = MinGrade;
    Client->StellarAuto.Budget = Budget;
    Client->StellarAuto.CharacterDatabaseID = Client->CharacterDatabaseID;
    Client->StellarAuto.FromWindow = FromWindow;
    Client->StellarAuto.Armed = true;
}

/* Janela Auto da DLL: ARM vem logo antes do 2936 do botao Impressao; STOP para o sorteio ou desarma */
CLIENT_PROCEDURE_BINDING(STELLAR_AUTO) {
    if (!Client || !Character || !(Client->Flags & CLIENT_FLAGS_VERIFIED) || Packet->Signature.Length != sizeof(*Packet)) return;
    if (Packet->Action == STELLAR_AUTO_ACTION_STOP) {
        if (Client->StellarAuto.Running) Client->StellarAuto.StopRequested = true;
        else Client->StellarAuto.Armed = false;
        return;
    }
    if (Packet->Action != STELLAR_AUTO_ACTION_ARM || Client->StellarAuto.Running) return;

    UInt32 Forces[STELLAR_AUTO_MAX_FORCES] = { 0 };
    Bool Valid = Packet->ForceCount >= 1 && Packet->ForceCount <= STELLAR_AUTO_MAX_FORCES &&
        Packet->MinGrade >= 1 && Packet->MinGrade <= 5 && Packet->Budget >= 1 && Packet->Budget <= STELLAR_AUTO_MAX_BUDGET;
    for (Int32 Index = 0; Valid && Index < Packet->ForceCount; Index++) {
        Forces[Index] = Packet->ForceIDs[Index];
        if (!StellarAutoForceAlias(Forces[Index])) Valid = false;
        for (Int32 Seen = 0; Seen < Index; Seen++) if (Forces[Seen] == Forces[Index]) Valid = false;
    }
    StellarAutoArm(Client, Forces, Valid ? Packet->ForceCount : 0, Packet->MinGrade, Packet->Budget, true);
    if (!Valid) {
        Client->StellarAuto.Armed = false;
        StellarAutoRefuse(Server, Client, "escolha de 1 a 3 options, o link m\xEDnimo e o limite.");
    }
}

/* !estelar for des hp vacuo 900 | !estelar lista 2 | !estelar parar */
static Void StellarAutoCommand(ServerContextRef Server, ClientContextRef Client, const Char* Args, UInt16 ArgsLength) {
    if (!Server || !Server->Runtime || !Client) return;
    Char Words[8][24];
    Int32 WordCount = 0;
    for (UInt16 Cursor = 0; Args && Cursor < ArgsLength;) {
        while (Cursor < ArgsLength && (Args[Cursor] == ' ' || Args[Cursor] == ',')) Cursor++;
        if (Cursor >= ArgsLength || !Args[Cursor]) break;
        Int32 Length = 0;
        if (WordCount >= 8) return GMSendNotice(Server, Client, "Estelar Auto: palavras demais. Exemplo: !estelar for des hp vacuo 900");
        while (Cursor < ArgsLength && Args[Cursor] && Args[Cursor] != ' ' && Args[Cursor] != ',') {
            if (Length < 23) Words[WordCount][Length++] = StellarAutoFoldChar(Args[Cursor]);
            Cursor++;
        }
        Words[WordCount++][Length] = '\0';
    }

    if (WordCount && !strcmp(Words[0], "parar")) {
        if (Client->StellarAuto.Running) Client->StellarAuto.StopRequested = true;
        else {
            Client->StellarAuto.Armed = false;
            GMSendNotice(Server, Client, "Estelar Auto: desligado.");
        }
        return;
    }
    if (WordCount && !strcmp(Words[0], "lista")) return StellarAutoSendList(Server, Client, WordCount > 1 ? atoi(Words[1]) : 0);
    if (Client->StellarAuto.Running) return GMSendNotice(Server, Client, "Estelar Auto: j\xE1 est\xE1 sorteando. Para parar, digite !estelar parar.");

    UInt32 Forces[STELLAR_AUTO_MAX_FORCES] = { 0 };
    Int32 ForceCount = 0;
    UInt8 MinGrade = 1;
    Int64 Budget = 0;
    Char Text[240];
    for (Int32 Index = 0; Index < WordCount; Index++) {
        const Char* Word = Words[Index];
        if (Word[0] >= '0' && Word[0] <= '9') {
            Char* End = NULL;
            Budget = strtoll(Word, &End, 10);
            if (!End || *End || Budget < 1 || Budget > STELLAR_AUTO_MAX_BUDGET) {
                return GMSendNotice(Server, Client, "Estelar Auto: o limite de Selena vai de 1 a 1000000.");
            }
            continue;
        }
        Bool Known = false;
        for (UInt8 Grade = 1; Grade <= 5 && !Known; Grade++) {
            if (!strcmp(Word, kStellarGrades[Grade - 1].Alias)) { MinGrade = Grade; Known = true; }
        }
        for (size_t Force = 0; Force < sizeof(kStellarForces) / sizeof(kStellarForces[0]) && !Known; Force++) {
            if (strcmp(Word, kStellarForces[Force].Alias)) continue;
            Known = true;
            Bool Repeated = false;
            for (Int32 Seen = 0; Seen < ForceCount; Seen++) Repeated |= Forces[Seen] == kStellarForces[Force].ForceID;
            if (Repeated) break;
            if (ForceCount >= STELLAR_AUTO_MAX_FORCES) return GMSendNotice(Server, Client, "Estelar Auto: escolha no m\xE1ximo 3 options.");
            Forces[ForceCount++] = kStellarForces[Force].ForceID;
        }
        if (!Known) {
            snprintf(Text, sizeof(Text), "Estelar Auto: n\xE3o conhe\xE7o \"%s\". Veja as options com !estelar lista 1 (an\xE9is de 1 a 5).", Word);
            return GMSendNotice(Server, Client, Text);
        }
    }
    if (!ForceCount || !Budget) {
        GMSendNotice(Server, Client, "Uso: !estelar OPTIONS LINK LIMITE. Exemplo: !estelar for des hp vacuo 900");
        return GMSendNotice(Server, Client, "Options de cada anel: !estelar lista 1. Links: desejo dor furia oblivio vacuo.");
    }

    StellarAutoArm(Client, Forces, ForceCount, MinGrade, (UInt32)Budget, false);
    Int32 Length = snprintf(Text, sizeof(Text), "Estelar Auto pronto:");
    for (Int32 Index = 0; Index < ForceCount; Index++) {
        Length += snprintf(Text + Length, sizeof(Text) - (size_t)Length, "%s %s", Index ? " ou" : "", StellarAutoForceName(Forces[Index]));
    }
    snprintf(Text + Length, sizeof(Text) - (size_t)Length, ", %s ou melhor, at\xE9 %lld Selenas. Escolha o slot e clique em Impress\xE3o.",
        kStellarGrades[MinGrade - 1].Name, (long long)Budget);
    GMSendNotice(Server, Client, Text);
}

Void StellarAutoUpdate(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket || !Server->Runtime) return;
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->StellarAuto.Running || Client->StellarAuto.NextAt > Now) continue;
        RTCharacterRef Character = Client->CharacterEntity.Serial ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
        /* Saiu do jogo ou trocou de personagem: cada tentativa ja esta gravada, so para */
        if (!Character || !Character->StellarLinkInfo.Loaded || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) ||
            Client->ReturnToSelectionPending || Client->ChannelTransferNotified ||
            Client->StellarAuto.CharacterDatabaseID != Client->CharacterDatabaseID) {
            memset(&Client->StellarAuto, 0, sizeof(Client->StellarAuto));
            continue;
        }
        StellarAutoStep(Server, Client, Character, Now);
    }
}

Void StellarAutoRegister(ServerContextRef Server) {
    if (!Server) return;
    Server->OnStellarAutoCommand = StellarAutoCommand;
    Server->OnStellarAutoStart = StellarAutoStart;
}
