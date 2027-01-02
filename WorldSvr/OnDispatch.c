#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "DispatchProtocol.h"
#include "DispatchState.h"
#include "DispatchShop.h"
#include <openssl/rand.h>
#include <time.h>

/* Despacho de pets (EP42): renovar missoes (3070), enviar (3071), cancelar (3072) e receber (3073).
 * Laboratorio: 3075 a 3081 e a Areia de Pontos (285). Buffs: 3083, 3085 e 3086. Loja de troca: 3098 a 3101.
 * Regras em RuntimeLib/Dispatch.c, DispatchLab.c, DispatchBuff.c e DispatchShop.c. */

static Bool DispatchDraw(Void* Context, UInt32 Bound, UInt32* Ticket) {
    (void)Context;
    if (!Bound) return false;
    /* Descarta os valores que deixariam o sorteio desigual */
    UInt32 Word, Threshold = (UInt32)(0u - Bound) % Bound;
    do { if (RAND_bytes((unsigned char*)&Word, sizeof(Word)) != 1) return false; } while (Word < Threshold);
    *Ticket = Word % Bound;
    return true;
}

static struct _RTDispatchSource DispatchSource(Void) {
    struct _RTDispatchSource Source = { 0 };
    Source.PetCount = DispatchStatePetCatalog(&Source.Pets);
    Source.Draw = DispatchDraw;
    return Source;
}

Bool DispatchPrepareLogin(Int32 AccountID, Int32 CharacterID, struct _RTDispatchInfo* Info) {
    if (!DispatchStateLoad(AccountID, CharacterID, Info)) return false;
    RTDispatchUpdateTime(Info, (Int64)time(NULL));
    const struct _RTDispatchSource Source = DispatchSource();
    const Int32 Before = Info->MissionCount;
    Bool Ok = RTDispatchFill(Info, &Source) &&
        (Info->MissionCount == Before || DispatchStateCommit(AccountID, CharacterID, Info, NULL, NULL) == 1);
    if (!Ok) RTDispatchReset(Info);
    Info->Loaded = Ok;
    /* O login ja leva o progresso: o cliente sabe quais terminaram */
    Info->ResearchNotifyTime = (Int64)time(NULL) + 60;
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        Info->Researches[Index].ReadyNotified =
            Info->Researches[Index].Progress >= RTDispatchResearchCost(Info, Index) * RUNTIME_DISPATCH_RESEARCH_SCALE;
    }
    return Ok;
}

/* O inventario do banco precisa estar igual ao da memoria: a gravacao compara os dois e troca tudo de uma vez */
static Bool DispatchInventoryIsPending(RTCharacterRef Character) {
    if (!((Character->SyncState.PendingMask | Character->SyncMask) & RUNTIME_CHARACTER_SYNC_INVENTORY)) return false;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    return true;
}

/* Grava e, no sucesso, troca o estado em memoria. Inventory = NULL quando a acao nao mexe nele. 1 = gravado, 0 = recusado, -1 = incerto:
 * pode ter gravado ou nao, entao a sessao e encerrada para o estado certo vir do banco. */
static Int32 DispatchSave(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTCharacterRef Character, struct _RTDispatchInfo* State, struct _RTCharacterInventoryInfo* Inventory, UInt16 Command) {
    Int32 Committed = DispatchStateCommit(Client->Account.AccountID, Client->CharacterDatabaseID, State,
        Inventory ? &Character->InventoryInfo : NULL, Inventory);
    if (Committed < 0) {
        Character->DispatchInfo.Loaded = false;
        LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch %u: uncertain commit, reconnect required: character=%d",
            (unsigned)Command, Client->CharacterDatabaseID);
        SocketDisconnect(Socket, Connection);
        return -1;
    }
    if (!Committed) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Dispatch %u: commit refused (inventory or revision mismatch): character=%d",
            (unsigned)Command, Client->CharacterDatabaseID);
        return 0;
    }
    /* O buff de atributos comecou, venceu ou mudou de valor por uma pesquisa concluida */
    const Bool StatsChanged = Character->DispatchInfo.StatBuffActive != State->StatBuffActive || (State->StatBuffActive &&
        memcmp(Character->DispatchInfo.LabLevels, State->LabLevels, sizeof(State->LabLevels)));
    Character->DispatchInfo = *State;
    if (Inventory) Character->InventoryInfo = *Inventory;
    if (StatsChanged) RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    return 1;
}

static Void DispatchHandle(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTCharacterRef Character, const Void* Packet, UInt16 Length, UInt16 Command) {
    struct _DispatchRequest Request;
    struct _RTDispatchReward Reward;
    struct _RTDispatchInfo State;
    struct _RTCharacterInventoryInfo Inventory;
    UInt32 Result = RUNTIME_DISPATCH_FAILED;
    UInt64 Cost = 0;
    Int64 Now = (Int64)time(NULL);
    Bool UsesItems = false;
    Int32 FirstNewMission = -1; /* missoes de um mapa que a pesquisa abriu */

    memset(&Reward, 0, sizeof(Reward));
    RTDispatchReset(&State);
    Bool Parsed = DispatchParseRequest(Packet, Length, Command, &Request);
    if (!Client || !Character || Client->ClientVersion != 681 || !(Client->Flags & CLIENT_FLAGS_VERIFIED) ||
        !Character->DispatchInfo.Loaded) goto reply;
    if (!Parsed) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Dispatch %u: unexpected layout character=%d length=%u",
            (unsigned)Command, Client->CharacterDatabaseID, (unsigned)Length);
        Result = RUNTIME_DISPATCH_INVALID;
        goto reply;
    }
    State = Character->DispatchInfo;
    RTDispatchUpdateTime(&State, Now);
    const struct _RTDispatchSource Source = DispatchSource();

    switch (Command) {
        case DISPATCH_OPCODE_REFRESH:
            Cost = RTDispatchRefreshCost(&State);
            Result = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Cost
                ? RUNTIME_DISPATCH_NOT_ENOUGH_ALZ
                : RTDispatchRefresh(&State, Request.Map, &Source);
            break;
        case DISPATCH_OPCODE_SEND: {
            Result = RTDispatchSend(Runtime, &State, Request.Map, Request.Slot, Request.Pets, Now);
            if (Result != RUNTIME_DISPATCH_SUCCESS) break;
            Int32 Owned = DispatchStateOwnsPets(Client->Account.AccountID, Request.Pets);
            if (Owned != 1) Result = Owned ? RUNTIME_DISPATCH_FAILED : RUNTIME_DISPATCH_PET_NOT_OWNED;
            break;
        }
        case DISPATCH_OPCODE_CANCEL:
            Result = RTDispatchCancel(&State, Request.Map, Request.Slot, Now);
            break;
        case DISPATCH_OPCODE_COLLECT:
            Inventory = Character->InventoryInfo;
            Result = RTDispatchCollect(Runtime, &State, &Inventory, Request.Map, Request.Slot, Request.InventorySlot, Now, &Source, &Reward);
            UsesItems = Result == RUNTIME_DISPATCH_SUCCESS && Reward.Item.Item.Serial;
            /* A recusa vale sempre que ha gravacao pendente, mesmo sem item, para nao revelar o sorteio */
            if (Result == RUNTIME_DISPATCH_SUCCESS && DispatchInventoryIsPending(Character)) Result = RUNTIME_DISPATCH_FAILED;
            break;
        case DISPATCH_OPCODE_RESEARCH_START:
            Inventory = Character->InventoryInfo;
            Result = RTDispatchResearchStart(Runtime, &State, &Inventory, Request.Map, Request.Slot, Request.InventorySlots,
                Request.InventorySlotCount, Now, &UsesItems);
            if (Result == RUNTIME_DISPATCH_SUCCESS && UsesItems && DispatchInventoryIsPending(Character)) Result = RUNTIME_DISPATCH_FAILED;
            break;
        case DISPATCH_OPCODE_RESEARCH_CANCEL:
            Result = RTDispatchResearchCancel(&State, Request.Map, Request.Slot);
            break;
        case DISPATCH_OPCODE_RESEARCH_COMPLETE:
            Result = RTDispatchResearchComplete(&State, Request.Map, Request.Slot, Now, &Source);
            break;
        case DISPATCH_OPCODE_SUPPORT_ADD: {
            Result = RTDispatchSupportPetAdd(&State, Request.Map, Request.Pets[0], Now);
            if (Result != RUNTIME_DISPATCH_SUCCESS) break;
            Int32 Owned = DispatchStateOwnsPets(Client->Account.AccountID, Request.Pets);
            if (Owned != 1) Result = Owned ? RUNTIME_DISPATCH_FAILED : RUNTIME_DISPATCH_PET_NOT_OWNED;
            break;
        }
        case DISPATCH_OPCODE_SUPPORT_REMOVE:
            Result = RTDispatchSupportPetRemove(&State, Request.Map, Request.Pets[0], Now);
            break;
        case DISPATCH_OPCODE_BUFF_BUY:
            Result = RTDispatchBuffBuy(&State, Request.Map, Now);
            break;
        case DISPATCH_OPCODE_BUFF_AUTO_RENEW:
            Result = RTDispatchBuffSetAutoRenew(&State, Request.Map, Request.AutoRenew != 0);
            break;
        case DISPATCH_OPCODE_BUFF_POTION:
            Result = RTDispatchBuffSetPotion(Runtime, &State, Request.Slot, Request.PotionItem);
            break;
        default:
            break;
    }
    if (Result != RUNTIME_DISPATCH_SUCCESS) goto reply;

    const Int32 MissionsBefore = Character->DispatchInfo.MissionCount;
    const Int32 Saved = DispatchSave(Socket, Client, Connection, Runtime, Character, &State, UsesItems ? &Inventory : NULL, Command);
    if (Saved < 0) return;
    if (!Saved) {
        Result = RUNTIME_DISPATCH_FAILED;
        goto reply;
    }
    if (Command == DISPATCH_OPCODE_RESEARCH_COMPLETE && State.MissionCount > MissionsBefore) FirstNewMission = MissionsBefore;
    if (Cost) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Cost;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    }

reply:
    LogMessageFormat(LOG_LEVEL_INFO, "Dispatch %u: character=%d map=%u slot=%u result=%u grade=%d exp=%lld refresh=%d cost=%llu",
        (unsigned)Command, Client ? Client->CharacterDatabaseID : 0, (unsigned)Request.Map, (unsigned)Request.Slot, (unsigned)Result,
        State.Grade, (long long)State.Exp, State.RefreshCount, (unsigned long long)Cost);
    if (Command >= DISPATCH_OPCODE_BUFF_BUY) {
        const Int32* C = State.Crystals;
        LogMessageFormat(LOG_LEVEL_INFO, "Dispatch %u: ease_end=%lld auto=%d stat_end=%lld auto=%d stat_active=%d potions=%d,%d,%d,%d crystals=%d,%d,%d,%d",
            (unsigned)Command, (long long)State.BuffEndTimes[RUNTIME_DISPATCH_BUFF_EASE], (Int32)State.BuffAutoRenew[RUNTIME_DISPATCH_BUFF_EASE],
            (long long)State.BuffEndTimes[RUNTIME_DISPATCH_BUFF_STAT], (Int32)State.BuffAutoRenew[RUNTIME_DISPATCH_BUFF_STAT],
            (Int32)State.StatBuffActive, State.PotionItems[0], State.PotionItems[1], State.PotionItems[2], State.PotionItems[3],
            C[0], C[1], C[2], C[3]);
    }
    if (Result == RUNTIME_DISPATCH_SUCCESS && Command == DISPATCH_OPCODE_COLLECT) {
        const Int32* C = Reward.Crystals;
        LogMessageFormat(LOG_LEVEL_INFO, "Dispatch 3073: character=%d gained exp=%lld crystals=%d,%d,%d,%d,%d,%d item=%llu options=%llu",
            Client->CharacterDatabaseID, (long long)Reward.Exp, C[0], C[1], C[2], C[3], C[4], C[5],
            (unsigned long long)Reward.Item.Item.Serial, (unsigned long long)Reward.Item.ItemOptions);
    }
    {
        UInt8* Response = (UInt8*)_PacketInit(DispatchResponseSize(Command, Result, &Request, &State), true);
        DispatchBuildResponse(Response, Command, Result, &Request, &State, &Reward);
        SocketSend(Socket, Connection, Response);
    }
    if (FirstNewMission >= 0) {
        UInt8* Notice = (UInt8*)_PacketInit(DispatchNewMissionsSize(&State, FirstNewMission), true);
        DispatchBuildNewMissions(Notice, &State, FirstNewMission);
        SocketSend(Socket, Connection, Notice);
    }
}

Int32 DispatchUseTimeItem(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    RTCharacterRef Character, UInt32 ItemID, const Void* Packet, UInt16 Length) {
    struct _DispatchRequest Request;
    if (!Client || !Character || Client->ClientVersion != 681 || !Character->DispatchInfo.Loaded) return 0;
    if (!DispatchParseLabRequest(Packet, Length, DISPATCH_OPCODE_USE_ITEM, &Request)) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Dispatch time item: unexpected layout character=%d item=%u length=%u",
            Client->CharacterDatabaseID, ItemID, (unsigned)Length);
        return 0;
    }
    struct _RTDispatchInfo State = Character->DispatchInfo;
    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    const Int64 Now = (Int64)time(NULL);
    RTDispatchUpdateTime(&State, Now);
    UInt32 Result = RTDispatchResearchAddItems(Runtime, &State, &Inventory, Request.Map, Request.Slot, ItemID, Request.Quantity,
        Request.InventorySlots, Request.InventorySlotCount, Now);
    if (Result == RUNTIME_DISPATCH_SUCCESS && DispatchInventoryIsPending(Character)) Result = RUNTIME_DISPATCH_FAILED;
    Int32 Saved = 0;
    if (Result == RUNTIME_DISPATCH_SUCCESS) {
        Saved = DispatchSave(Socket, Client, Connection, Runtime, Character, &State, &Inventory, DISPATCH_OPCODE_USE_ITEM);
    }
    LogMessageFormat(LOG_LEVEL_INFO, "Dispatch time item: character=%d item=%u quantity=%d category=%u slot=%u result=%u saved=%d",
        Client->CharacterDatabaseID, ItemID, Request.Quantity, (unsigned)Request.Map, (unsigned)Request.Slot, (unsigned)Result, Saved);
    return Saved;
}

Void DispatchUpdateResearch(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTCharacterRef Character) {
    struct _RTDispatchInfo* Info = &Character->DispatchInfo;
    if (!Info->Loaded || !Info->ResearchCount || Client->ClientVersion != 681) return;
    const Int64 Now = (Int64)time(NULL);
    if (Now == Info->ResearchCheckTime) return;
    Info->ResearchCheckTime = Now;
    const Bool ProgressDue = Now >= Info->ResearchNotifyTime;
    if (ProgressDue) Info->ResearchNotifyTime = Now + 60;
    for (Int32 Index = 0; Index < Info->ResearchCount; Index++) {
        struct _RTDispatchResearch* Research = &Info->Researches[Index];
        if (Research->ReadyNotified) continue;
        const Int64 Points = RTDispatchResearchPoints(Info, Index, Now);
        const Bool Ready = Points >= RTDispatchResearchCost(Info, Index);
        if (!Ready && !ProgressDue) continue;
        const UInt16 Command = Ready ? DISPATCH_OPCODE_RESEARCH_READY : DISPATCH_OPCODE_RESEARCH_PROGRESS;
        UInt8* Notice = (UInt8*)_PacketInit(Ready ? DISPATCH_RESEARCH_READY_SIZE : DISPATCH_RESEARCH_PROGRESS_SIZE, true);
        DispatchBuildResearchNotice(Notice, Command, Research, Points);
        SocketSend(Socket, Connection, Notice);
        Research->ReadyNotified = Ready;
        if (Ready) {
            LogMessageFormat(LOG_LEVEL_INFO, "Dispatch 3077: character=%d category=%u slot=%u ready",
                Client->CharacterDatabaseID, (unsigned)Research->Category, (unsigned)Research->Slot);
        }
    }
}

Void DispatchUpdateStatBuff(RTRuntimeRef Runtime, RTCharacterRef Character) {
    struct _RTDispatchInfo* Info = &Character->DispatchInfo;
    if (!Info->StatBuffActive) return;
    RTDispatchBuffUpdateTime(Info, (Int64)time(NULL));
    if (Info->StatBuffActive) return;
    RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    LogMessageFormat(LOG_LEVEL_INFO, "Dispatch stat buff ended: character=%d", Character->CharacterIndex);
}

Void DispatchUpdateShop(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTCharacterRef Character) {
    struct _RTDispatchInfo* Info = &Character->DispatchInfo;
    if (!Info->Loaded) return;
    const Int64 Now = (Int64)time(NULL);
    for (Int32 Tab = 0; Tab < RUNTIME_DISPATCH_SHOP_TAB_COUNT; Tab++) {
        if (!Info->ShopResetNotices[Tab] || Now < Info->ShopResetNotices[Tab]) continue;
        Info->ShopResetNotices[Tab] = RTDispatchShopNextReset(Tab, Now);
        UInt8* Notice = (UInt8*)_PacketInit(DISPATCH_SHOP_RESET_SIZE, true);
        DispatchBuildShopReset(Notice, (UInt16)Tab, Info->ShopResetNotices[Tab]);
        SocketSend(Socket, Connection, Notice);
        LogMessageFormat(LOG_LEVEL_INFO, "Dispatch 3100: character=%d tab=%d next=%lld", Client->CharacterDatabaseID, Tab,
            (long long)Info->ShopResetNotices[Tab]);
    }
}

/* O cliente pede a loja uma vez, no login. Sem resposta, ele fecha ao abrir a aba. */
CLIENT_PROCEDURE_BINDING(DISPATCH_SHOP_LIST) {
    if (!Client || !(Client->Flags & CLIENT_FLAGS_VERIFIED)) return;
    const struct _RTDispatchOffer* Offers = NULL;
    const Int32 Count = DispatchShopOffers(&Offers);
    if (!Count) {
        UInt8* Response = (UInt8*)_PacketInit(DISPATCH_SHOP_LIST_SIZE, true);
        DispatchBuildShopList(Response);
        SocketSend(Socket, Connection, Response);
        return;
    }
    UInt8* Response = (UInt8*)_PacketInit((Int32)DispatchShopOffersSize(Offers, Count), true);
    DispatchBuildShopOffers(Response, Offers, Count);
    SocketSend(Socket, Connection, Response);

    const Bool Loaded = Character && Character->DispatchInfo.Loaded;
    if (Loaded) {
        struct _RTDispatchInfo* Info = &Character->DispatchInfo;
        const Int64 Now = (Int64)time(NULL);
        UInt8* Status = (UInt8*)_PacketInit((Int32)DispatchBuildShopStatus(NULL, Offers, Count, Info, Now), true);
        DispatchBuildShopStatus(Status, Offers, Count, Info, Now);
        SocketSend(Socket, Connection, Status);
        for (Int32 Tab = 0; Tab < RUNTIME_DISPATCH_SHOP_TAB_COUNT; Tab++) {
            Info->ShopResetNotices[Tab] = DispatchCountShopTab(Offers, Count, (UInt32)Tab) ? RTDispatchShopNextReset(Tab, Now) : 0;
        }
    }
    LogMessageFormat(LOG_LEVEL_INFO, "Dispatch 3098: character=%d offers=%d status_sent=%d", Client->CharacterDatabaseID, Count, (Int32)Loaded);
}

CLIENT_PROCEDURE_BINDING(DISPATCH_SHOP_BUY) {
    struct _DispatchShopRequest Request;
    const struct _RTDispatchOffer* Offers = NULL;
    const struct _RTDispatchOffer* Offer = NULL;
    const Int32 Count = DispatchShopOffers(&Offers);
    UInt32 Result = RUNTIME_DISPATCH_FAILED;
    UInt64 AlzCost = 0;
    const Bool Parsed = DispatchParseShopRequest(Packet, Packet->Signature.Length, &Request);
    if (!Client || !Character || Client->ClientVersion != 681 || !(Client->Flags & CLIENT_FLAGS_VERIFIED) ||
        !Character->DispatchInfo.Loaded) goto reply;

    /* O item tem de ser o mesmo que o cliente mostrou */
    for (Int32 Index = 0; Parsed && Index < Count; Index++) {
        if (Offers[Index].Tab == Request.Tab && Offers[Index].Slot == Request.Slot) Offer = &Offers[Index];
    }
    if (!Offer || Offer->Item != Request.Item || Offer->Options != Request.Options || Request.Duration) {
        LogMessageFormat(LOG_LEVEL_WARNING, "Dispatch 3099: unexpected request character=%d length=%u parsed=%d item=%llu options=%llu duration=%u",
            Client->CharacterDatabaseID, (unsigned)Packet->Signature.Length, (Int32)Parsed, (unsigned long long)Request.Item,
            (unsigned long long)Request.Options, (unsigned)Request.Duration);
        Result = RUNTIME_DISPATCH_INVALID;
        goto reply;
    }

    struct _RTDispatchInfo State = Character->DispatchInfo;
    struct _RTCharacterInventoryInfo Inventory = Character->InventoryInfo;
    const Int64 Now = (Int64)time(NULL);
    RTDispatchUpdateTime(&State, Now);
    Result = RTDispatchShopBuy(Runtime, &State, &Inventory, Offer, Request.Quantity, Request.CostSlots, Request.CostSlotCount,
        Request.Destinations, Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ], Now, &AlzCost);
    if (Result == RUNTIME_DISPATCH_SUCCESS && DispatchInventoryIsPending(Character)) Result = RUNTIME_DISPATCH_FAILED;
    if (Result == RUNTIME_DISPATCH_SUCCESS) {
        const Int32 Saved = DispatchSave(Socket, Client, Connection, Runtime, Character, &State, &Inventory, DISPATCH_OPCODE_SHOP_BUY);
        if (Saved < 0) return;
        if (!Saved) Result = RUNTIME_DISPATCH_FAILED;
    }
    if (Result == RUNTIME_DISPATCH_SUCCESS && AlzCost) {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= AlzCost;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    }

reply:
    LogMessageFormat(LOG_LEVEL_INFO, "Dispatch 3099: character=%d offer=%d tab=%u slot=%u quantity=%d result=%u alz=%llu",
        Client ? Client->CharacterDatabaseID : 0, Offer ? Offer->ID : 0, (unsigned)Request.Tab, (unsigned)Request.Slot, Request.Quantity,
        (unsigned)Result, Result == RUNTIME_DISPATCH_SUCCESS ? (unsigned long long)AlzCost : 0ULL);
    UInt8* Response = (UInt8*)_PacketInit(DISPATCH_RESULT_RESPONSE_SIZE, true);
    DispatchBuildResponse(Response, DISPATCH_OPCODE_SHOP_BUY, Result, NULL, NULL, NULL);
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(DISPATCH_REFRESH) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_REFRESH);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_SEND) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_SEND);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_CANCEL) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_CANCEL);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_COLLECT) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_COLLECT);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_RESEARCH_START) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_RESEARCH_START);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_RESEARCH_CANCEL) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_RESEARCH_CANCEL);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_RESEARCH_COMPLETE) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_RESEARCH_COMPLETE);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_SUPPORT_ADD) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_SUPPORT_ADD);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_SUPPORT_REMOVE) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_SUPPORT_REMOVE);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_BUFF_BUY) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_BUFF_BUY);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_BUFF_AUTO_RENEW) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_BUFF_AUTO_RENEW);
}
CLIENT_PROCEDURE_BINDING(DISPATCH_BUFF_POTION) {
    DispatchHandle(Socket, Client, Connection, Runtime, Character, Packet, Packet->Signature.Length, DISPATCH_OPCODE_BUFF_POTION);
}
