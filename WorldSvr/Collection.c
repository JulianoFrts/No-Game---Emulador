#include "Collection.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include "WarehouseState.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(S2C_DATA_COLLECTION_SLOT) == 17, "registro da Colecao: 17 bytes (login e S2C 2830)");
_Static_assert(sizeof(S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM) == 30, "item da recompensa da Colecao: 30 bytes");
_Static_assert(sizeof(S2C_DATA_RECEIVE_COLLECTION_REWARD) == 15, "S2C 2831: itens em +0x0F");

enum {
    COLLECTION_ITEM_TYPE_INDEX = 1,
    COLLECTION_ITEM_TYPE_UPGRADE = 2,
    COLLECTION_ITEM_TYPE_QUEST = 4,
    COLLECTION_REWARD_GEMS = 1,
    COLLECTION_REWARD_ITEM = 2,
    COLLECTION_MAX_SLOTS = 6,
    COLLECTION_MAX_ACCOUNT_SLOTS = 4096,
};

struct _CollectionMissionReward { Int32 MissionID, RewardType, RewardID; };
struct _CollectionInfo { Int32 Type, ID, RewardID, MissionStart, MissionCount; };
struct _CollectionMissionSlot { Int32 SlotID, ItemType, ItemID, Need; };
struct _CollectionMission { Int32 Type, CollectionID, MissionID, SlotCount; struct _CollectionMissionSlot Slots[COLLECTION_MAX_SLOTS]; };
struct _CollectionItemList { Int32 ItemType, ListID, Start, Count; };
struct _CollectionItemRule { UInt32 Index; UInt64 Option; UInt64 Kind; Int32 Grade; };
struct _CollectionGemReward { Int32 RewardID, Quantity; };
struct _CollectionItemReward { Int32 RewardID; UInt64 ItemKind; UInt64 ItemOption; UInt32 Duration; };
struct _CollectionAttribute { Int32 RewardID, ForceID, ValueType, Values[3]; };

#define COLLECTION_ARRAY(Type, Name) static Type* Name; static Int32 Name##Count; static Int32 Name##Capacity;
COLLECTION_ARRAY(struct _CollectionInfo, CollectionInfos)
COLLECTION_ARRAY(struct _CollectionMissionReward, CollectionMissionRewards)
COLLECTION_ARRAY(struct _CollectionMission, CollectionMissions)
COLLECTION_ARRAY(struct _CollectionItemList, CollectionItemLists)
COLLECTION_ARRAY(struct _CollectionItemRule, CollectionItemRules)
COLLECTION_ARRAY(struct _CollectionGemReward, CollectionGemRewards)
COLLECTION_ARRAY(struct _CollectionItemReward, CollectionItemRewards)
COLLECTION_ARRAY(struct _CollectionAttribute, CollectionAttributes)
static Int32 CollectionOpenQuest = -1;

static Void* CollectionGrow(Void** Array, Int32* Count, Int32* Capacity, size_t Size) {
    if (*Count >= *Capacity) {
        Int32 NewCapacity = *Capacity ? *Capacity * 2 : 64;
        Void* Grown = realloc(*Array, Size * NewCapacity);
        if (!Grown) return NULL;
        *Array = Grown;
        *Capacity = NewCapacity;
    }
    UInt8* Row = (UInt8*)*Array + Size * (*Count);
    memset(Row, 0, Size);
    *Count += 1;
    return Row;
}
#define COLLECTION_PUSH(Name) ((__typeof__(Name))CollectionGrow((Void**)&Name, &Name##Count, &Name##Capacity, sizeof(*Name)))

static Int32 CollectionAttr(Archive* Data, Int32 Node, CString Name) {
    Int32 Value = 0;
    ParseAttributeInt32(Data, Node, Name, &Value);
    return Value;
}

static UInt64 CollectionAttr64(Archive* Data, Int32 Node, CString Name) {
    UInt64 Value = 0;
    ParseAttributeUInt64(Data, Node, Name, &Value);
    return Value;
}

static Void CollectionLoadItemLists(Archive* Data, CString Path, Int32 ItemType) {
    Int32 Parent = ArchiveNodeGetChildByPath(Data, -1, Path);
    for (ArchiveIterator* Info = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(Data, Parent, "item_info") : NULL; Info;
        Info = ArchiveQueryNodeIteratorNext(Data, Info)) {
        struct _CollectionItemList* List = COLLECTION_PUSH(CollectionItemLists);
        if (!List) return;
        List->ItemType = ItemType;
        List->ListID = CollectionAttr(Data, Info->Index, "m_item_id");
        List->Start = CollectionItemRulesCount;
        for (ArchiveIterator* Detail = ArchiveQueryNodeIteratorFirst(Data, Info->Index, "item_detail"); Detail;
            Detail = ArchiveQueryNodeIteratorNext(Data, Detail)) {
            struct _CollectionItemRule* Rule = COLLECTION_PUSH(CollectionItemRules);
            if (!Rule) return;
            Rule->Index = (UInt32)CollectionAttr(Data, Detail->Index, "item_index");
            Rule->Option = CollectionAttr64(Data, Detail->Index, "item_option");
            Rule->Kind = CollectionAttr64(Data, Detail->Index, "item_kind");
            Rule->Grade = CollectionAttr(Data, Detail->Index, "item_grade");
            List->Count += 1;
        }
    }
}

Bool CollectionLoadData(CString RuntimeDataPath) {
    Archive Data = { 0 };
    CString FilePath = PathCombineNoAlloc(RuntimeDataPath, "Collection.enc");
    if (!ArchiveLoadFromFileEncrypted(&Data, FilePath, true)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Collection data unavailable: path=%s", FilePath);
        return false;
    }

    Int32 Open = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Collection_open");
    ArchiveIterator* Quest = Open >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Open, "collection_quest") : NULL;
    if (Quest) CollectionOpenQuest = CollectionAttr(&Data, Quest->Index, "quest_id");

    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Collection_type");
    for (ArchiveIterator* Kind = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "collection_kind") : NULL; Kind;
        Kind = ArchiveQueryNodeIteratorNext(&Data, Kind)) {
        Int32 Type = CollectionAttr(&Data, Kind->Index, "type");
        for (ArchiveIterator* Info = ArchiveQueryNodeIteratorFirst(&Data, Kind->Index, "collection_info"); Info;
            Info = ArchiveQueryNodeIteratorNext(&Data, Info)) {
            struct _CollectionInfo* Row = COLLECTION_PUSH(CollectionInfos);
            if (!Row) break;
            Row->Type = Type;
            Row->ID = CollectionAttr(&Data, Info->Index, "c_id");
            Row->RewardID = CollectionAttr(&Data, Info->Index, "c_reward_id");
            Row->MissionStart = CollectionMissionRewardsCount;
            for (ArchiveIterator* Detail = ArchiveQueryNodeIteratorFirst(&Data, Info->Index, "collection_detail"); Detail;
                Detail = ArchiveQueryNodeIteratorNext(&Data, Detail)) {
                struct _CollectionMissionReward* Reward = COLLECTION_PUSH(CollectionMissionRewards);
                if (!Reward) break;
                Reward->MissionID = CollectionAttr(&Data, Detail->Index, "mission_id");
                Reward->RewardType = CollectionAttr(&Data, Detail->Index, "m_reward_type");
                Reward->RewardID = CollectionAttr(&Data, Detail->Index, "m_reward_id");
                Row->MissionCount += 1;
            }
        }
    }

    Parent = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Collection_mission");
    for (ArchiveIterator* Kind = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "collection_type") : NULL; Kind;
        Kind = ArchiveQueryNodeIteratorNext(&Data, Kind)) {
        Int32 Type = CollectionAttr(&Data, Kind->Index, "c_type");
        for (ArchiveIterator* Info = ArchiveQueryNodeIteratorFirst(&Data, Kind->Index, "mission_info"); Info;
            Info = ArchiveQueryNodeIteratorNext(&Data, Info)) {
            struct _CollectionMission* Mission = COLLECTION_PUSH(CollectionMissions);
            if (!Mission) break;
            Mission->Type = Type;
            Mission->CollectionID = CollectionAttr(&Data, Info->Index, "c_id");
            Mission->MissionID = CollectionAttr(&Data, Info->Index, "mission_id");
            for (ArchiveIterator* Detail = ArchiveQueryNodeIteratorFirst(&Data, Info->Index, "mission_detail");
                Detail && Mission->SlotCount < COLLECTION_MAX_SLOTS; Detail = ArchiveQueryNodeIteratorNext(&Data, Detail)) {
                struct _CollectionMissionSlot* Slot = &Mission->Slots[Mission->SlotCount++];
                Slot->SlotID = CollectionAttr(&Data, Detail->Index, "slot_id");
                Slot->ItemType = CollectionAttr(&Data, Detail->Index, "m_item_type");
                Slot->ItemID = CollectionAttr(&Data, Detail->Index, "m_item_id");
                Slot->Need = CollectionAttr(&Data, Detail->Index, "m_item_need");
            }
        }
    }

    CollectionLoadItemLists(&Data, "Collection.Missionitem_type_index", COLLECTION_ITEM_TYPE_INDEX);
    CollectionLoadItemLists(&Data, "Collection.Missionitem_type_upgrade", COLLECTION_ITEM_TYPE_UPGRADE);
    CollectionLoadItemLists(&Data, "Collection.Missionitem_type_quest", COLLECTION_ITEM_TYPE_QUEST);

    Parent = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Reward_forcegem");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "reward_info") : NULL; Row;
        Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        struct _CollectionGemReward* Reward = COLLECTION_PUSH(CollectionGemRewards);
        if (!Reward) break;
        Reward->RewardID = CollectionAttr(&Data, Row->Index, "reward_id");
        Reward->Quantity = CollectionAttr(&Data, Row->Index, "zem_qty");
    }
    Parent = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Reward_item");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "reward_info") : NULL; Row;
        Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        struct _CollectionItemReward* Reward = COLLECTION_PUSH(CollectionItemRewards);
        if (!Reward) break;
        Reward->RewardID = CollectionAttr(&Data, Row->Index, "reward_id");
        Reward->ItemKind = CollectionAttr64(&Data, Row->Index, "item_kind");
        Reward->ItemOption = CollectionAttr64(&Data, Row->Index, "item_opt");
        Reward->Duration = (UInt32)CollectionAttr(&Data, Row->Index, "Duration");
    }
    Parent = ArchiveNodeGetChildByPath(&Data, -1, "Collection.Collection_reward");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "reward_info") : NULL; Row;
        Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        struct _CollectionAttribute* Reward = COLLECTION_PUSH(CollectionAttributes);
        if (!Reward) break;
        Reward->RewardID = CollectionAttr(&Data, Row->Index, "c_reward_id");
        Reward->ForceID = CollectionAttr(&Data, Row->Index, "reward_ability");
        Reward->ValueType = CollectionAttr(&Data, Row->Index, "value_type");
        Reward->Values[0] = CollectionAttr(&Data, Row->Index, "ability_value1");
        Reward->Values[1] = CollectionAttr(&Data, Row->Index, "ability_value2");
        Reward->Values[2] = CollectionAttr(&Data, Row->Index, "ability_value3");
    }
    ArchiveUnload(&Data);

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "Collection data ready: quest=%d collections=%d missions=%d item_lists=%d item_rules=%d gem_rewards=%d item_rewards=%d bonuses=%d",
        CollectionOpenQuest, CollectionInfosCount, CollectionMissionsCount, CollectionItemListsCount, CollectionItemRulesCount,
        CollectionGemRewardsCount, CollectionItemRewardsCount, CollectionAttributesCount);
    return CollectionInfosCount > 0 && CollectionMissionsCount > 0;
}

static const struct _CollectionInfo* CollectionFindInfo(Int32 Type, Int32 ID) {
    for (Int32 Index = 0; Index < CollectionInfosCount; Index++) {
        if (CollectionInfos[Index].Type == Type && CollectionInfos[Index].ID == ID) return &CollectionInfos[Index];
    }
    return NULL;
}

static const struct _CollectionMission* CollectionFindMission(Int32 Type, Int32 CollectionID, Int32 MissionID) {
    for (Int32 Index = 0; Index < CollectionMissionsCount; Index++) {
        const struct _CollectionMission* Mission = &CollectionMissions[Index];
        if (Mission->Type == Type && Mission->CollectionID == CollectionID && Mission->MissionID == MissionID) return Mission;
    }
    return NULL;
}

static const struct _CollectionItemList* CollectionFindItemList(Int32 ItemType, Int32 ListID) {
    for (Int32 Index = 0; Index < CollectionItemListsCount; Index++) {
        if (CollectionItemLists[Index].ItemType == ItemType && CollectionItemLists[Index].ListID == ListID) return &CollectionItemLists[Index];
    }
    return NULL;
}

static S2C_DATA_COLLECTION_SLOT* CollectionFindSlot(ClientContextRef Client, Int32 Type, Int32 CollectionID, Int32 MissionID, Bool Create) {
    for (Int32 Index = 0; Index < Client->CollectionCount; Index++) {
        S2C_DATA_COLLECTION_SLOT* Slot = &((S2C_DATA_COLLECTION_SLOT*)Client->CollectionSlots)[Index];
        if (Slot->TypeID == Type && Slot->CollectionID == CollectionID && Slot->MissionID == MissionID) return Slot;
    }
    if (!Create || Client->CollectionCount >= COLLECTION_MAX_ACCOUNT_SLOTS) return NULL;
    S2C_DATA_COLLECTION_SLOT* Grown = realloc(Client->CollectionSlots, sizeof(*Grown) * (Client->CollectionCount + 1));
    if (!Grown) return NULL;
    Client->CollectionSlots = Grown;
    S2C_DATA_COLLECTION_SLOT* Slot = &((S2C_DATA_COLLECTION_SLOT*)Client->CollectionSlots)[Client->CollectionCount++];
    memset(Slot, 0, sizeof(*Slot));
    Slot->TypeID = (UInt8)Type;
    Slot->CollectionID = (UInt8)CollectionID;
    Slot->MissionID = (UInt16)MissionID;
    return Slot;
}

/* Abertura: quest 3049 do Collection.enc, "Apontado como Estagiario Especial" (nivel 10, qualquer classe, oficial Dunhike no Deserto
   Lamentacao), ultimo passo da historia inicial: o cliente so a oferece com as anteriores do grupo feitas (quest_group 51 a 56, 73, 93, 96). O cliente so abre a janela com ela: flag no login (0x1408903D5) ou ao concluir. A antiga 3646 "Grande plano de Eite" foi
   aposentada no EP42 (pede grau de classe 31 e a receita da Mala de Luxo saiu do request.enc); quem ja a tinha feito mantem o bonus. */
#define COLLECTION_EITE_QUEST 3646
static Bool CollectionIsOpen(RTCharacterRef Character) {
    if (CollectionOpenQuest < 0) return true;
    return RTCharacterQuestFlagIsSet(Character, CollectionOpenQuest) || RTCharacterQuestFlagIsSet(Character, COLLECTION_EITE_QUEST);
}

static Bool CollectionMissionComplete(const struct _CollectionMission* Mission, const S2C_DATA_COLLECTION_SLOT* Slot) {
    if (!Mission || !Slot) return false;
    for (Int32 Index = 0; Index < Mission->SlotCount; Index++) {
        Int32 SlotID = Mission->Slots[Index].SlotID;
        if (SlotID < 0 || SlotID >= COLLECTION_MAX_SLOTS || Slot->Counts[SlotID] < Mission->Slots[Index].Need) return false;
    }
    return true;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* CollectionConnection;

static Bool CollectionConnectionReady(Void) {
    if (CollectionConnection && PQstatus(CollectionConnection) == CONNECTION_OK) return true;
    if (CollectionConnection) { PQfinish(CollectionConnection); CollectionConnection = NULL; }
    CollectionConnection = ServerOptionsConnectDatabase("cabal-collection");
    return CollectionConnection && PQstatus(CollectionConnection) == CONNECTION_OK;
}
#endif

Void CollectionUnload(ClientContextRef Client) {
    if (!Client) return;
    free(Client->CollectionSlots);
    Client->CollectionSlots = NULL;
    Client->CollectionCount = 0;
    Client->CollectionLoaded = false;
}

Bool CollectionLoad(ClientContextRef Client) {
    CollectionUnload(Client);
    if (!Client || Client->Account.AccountID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!CollectionConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", Client->Account.AccountID);
    const char* Params[1] = { Id };
    PGresult* Result = PQexecParams(CollectionConnection, "SELECT payload FROM account_collection WHERE account_id = $1::int",
        1, NULL, Params, NULL, NULL, 1);
    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK) { PQclear(Result); return false; }
    if (PQntuples(Result) == 1) {
        Int32 Length = PQgetlength(Result, 0, 0);
        Int32 Count = Length / (Int32)sizeof(S2C_DATA_COLLECTION_SLOT);
        if (Length % (Int32)sizeof(S2C_DATA_COLLECTION_SLOT) || Count > COLLECTION_MAX_ACCOUNT_SLOTS) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Collection payload invalid: account=%d length=%d", Client->Account.AccountID, Length);
        } else if (Count > 0 && (Client->CollectionSlots = malloc(Length))) {
            memcpy(Client->CollectionSlots, PQgetvalue(Result, 0, 0), Length);
            Client->CollectionCount = Count;
        }
    }
    PQclear(Result);
    Client->CollectionLoaded = true;
    return true;
#else
    return false;
#endif
}

static Bool CollectionSave(ClientContextRef Client) {
    if (!Client || !Client->CollectionLoaded || Client->Account.AccountID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!CollectionConnectionReady()) return false;
    char Id[16];
    snprintf(Id, sizeof(Id), "%d", Client->Account.AccountID);
    static const UInt8 Empty = 0;
    const char* Params[2] = { Id, Client->CollectionCount ? (const char*)Client->CollectionSlots : (const char*)&Empty };
    int Lengths[2] = { 0, (int)(sizeof(S2C_DATA_COLLECTION_SLOT) * Client->CollectionCount) };
    int Formats[2] = { 0, 1 };
    PGresult* Result = PQexecParams(CollectionConnection,
        "INSERT INTO account_collection (account_id, payload) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (account_id) DO UPDATE SET payload = EXCLUDED.payload, updated_at = CURRENT_TIMESTAMP",
        2, NULL, Params, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Ok) LogMessageFormat(LOG_LEVEL_ERROR, "Collection save failed: account=%d %s", Client->Account.AccountID,
        Result ? PQresultErrorMessage(Result) : "");
    PQclear(Result);
    return Ok;
#else
    return false;
#endif
}

UInt32 CollectionWriteInitialize(ClientContextRef Client, UInt8 *Frame, UInt32 Length, UInt32 Capacity) {
    if (!Client || !Frame || !Client->CollectionLoaded || !Client->CollectionCount) return Length;
    UInt32 Bytes = (UInt32)sizeof(S2C_DATA_COLLECTION_SLOT) * (UInt32)Client->CollectionCount;
    if (Length > Capacity || Bytes > Capacity - Length || Length + Bytes > 65535) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Collection omitted from login: account=%d records=%d frame=%u", Client->Account.AccountID,
            Client->CollectionCount, Length);
        return Length;
    }
    memcpy(Frame + Length, Client->CollectionSlots, Bytes);
    UInt16 Count = (UInt16)Client->CollectionCount;
    memcpy(Frame + 0x2280, &Count, 2);
    ((PacketRef)Frame)->Length = (UInt16)(Length + Bytes);
    return Length + Bytes;
}

Bool CollectionApplyForces(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character) {
    if (!Client || !Character) return false;
    Int32 OldCount = Character->CollectionForceCount;
    Character->CollectionForceCount = 0;
    Bool Open = CollectionIsOpen(Character);
    for (Int32 Index = 0; Open && Client->CollectionLoaded && Index < CollectionInfosCount; Index++) {
        const struct _CollectionInfo* Info = &CollectionInfos[Index];
        if (!Info->MissionCount || !Info->RewardID) continue;
        Int32 Done = 0;
        for (Int32 M = 0; M < Info->MissionCount; M++) {
            Int32 MissionID = CollectionMissionRewards[Info->MissionStart + M].MissionID;
            const S2C_DATA_COLLECTION_SLOT* Slot = CollectionFindSlot(Client, Info->Type, Info->ID, MissionID, false);
            if (Slot && CollectionMissionComplete(CollectionFindMission(Info->Type, Info->ID, MissionID), Slot)) Done += 1;
        }
        Int32 Percent = Done * 100 / Info->MissionCount;
        Int32 Step = Percent >= 100 ? 2 : (Percent >= 60 ? 1 : (Percent >= 30 ? 0 : -1));
        if (Step < 0) continue;
        for (Int32 A = 0; A < CollectionAttributesCount; A++) {
            const struct _CollectionAttribute* Bonus = &CollectionAttributes[A];
            if (Bonus->RewardID != Info->RewardID || !Bonus->ForceID || !Bonus->Values[Step]) continue;
            Int32 Slot = 0;
            while (Slot < Character->CollectionForceCount && Character->CollectionForces[Slot].ForceID != Bonus->ForceID) Slot++;
            if (Slot == Character->CollectionForceCount) {
                if (Slot >= RUNTIME_CHARACTER_MAX_COLLECTION_FORCES) continue;
                Character->CollectionForces[Slot].ForceID = Bonus->ForceID;
                Character->CollectionForces[Slot].Value = 0;
                Character->CollectionForceCount += 1;
            }
            Character->CollectionForces[Slot].Value += Bonus->Values[Step];
        }
    }
    (void)Runtime;
    return OldCount || Character->CollectionForceCount;
}

/* Item com prazo de validade: o item permanente (indice 31, palavra 0xF8000000) e o sem prazo (0) valem; so os de tempo limitado nao.
   Antes qualquer palavra diferente de 0 recusava tudo, e todo item do inventario e permanente (0xF8000000): "Falha ao registrar". */
static Bool CollectionItemHasExpiry(const struct _RTItemSlot* Slot) {
    UInt32 Index = Slot->ItemDuration.DurationIndex;
    return Slot->ItemDuration.Serial && Index != 0 && Index != 30 && Index != 31;
}

/* Quantidade que o item vale nesta regra (0 = nao serve). Indice: item igual (item_kind, quando existe, fixa tambem aprimoramento e
   extensao) e, sem pilha, opcoes iguais; Aprimoramento: item e nivel; Quest: item. Itens com prazo nao entram. */
static Int32 CollectionItemValue(RTRuntimeRef Runtime, RTItemSlotRef Slot, const struct _CollectionMissionSlot* Rule) {
    const struct _CollectionItemList* List = CollectionFindItemList(Rule->ItemType, Rule->ItemID);
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
    if (!List || !Data || CollectionItemHasExpiry(Slot)) return 0;
    UInt32 Index = (UInt32)(Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX);
    Bool Stackable = Data->MaxStackSize > 1;
    for (Int32 R = 0; R < List->Count; R++) {
        const struct _CollectionItemRule* Item = &CollectionItemRules[List->Start + R];
        if (Rule->ItemType == COLLECTION_ITEM_TYPE_QUEST) {
            if (Index != Item->Index && (Index & 0x7FFF) != Item->Index) continue;
            return (Int32)MAX(1, RTQuestItemGetCount(Slot->ItemOptions));
        }
        if (Index != Item->Index) continue;
        if (Rule->ItemType == COLLECTION_ITEM_TYPE_UPGRADE) {
            if ((Int32)Slot->Item.UpgradeLevel != Item->Grade) continue;
            return 1;
        }
        if (Item->Kind) {
            RTItem Expected = { 0 }, Actual = Slot->Item;
            Expected.Serial = Item->Kind | Item->Index;
            Actual.IsAccountBinding = 0;
            Actual.IsCharacterBinding = 0;
            Actual.IsTradableBinding = 0;
            if (Actual.Serial != Expected.Serial) continue;
        }
        if (!Stackable && Item->Option && Slot->ItemOptions != Item->Option) continue;
        return Stackable ? (Int32)MIN(INT32_MAX, MAX(1, (Int64)RTItemGetStackCount(Data->ItemType, Slot->ItemOptions))) : 1;
    }
    return 0;
}

static Void CollectionRefresh(RTRuntimeRef Runtime, ClientContextRef Client, RTCharacterRef Character) {
    CollectionApplyForces(Runtime, Client, Character);
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
}

#define COLLECTION_REFUSE(Name, Reason) do { LogMessageFormat(LOG_LEVEL_ERROR, "COLLECTION %s refused: account=%d type=%u collection=%u mission=%u reason=%s", \
    Name, Client ? Client->Account.AccountID : -1, (UInt32)Packet->TypeID, (UInt32)Packet->CollectionID, (UInt32)Packet->MissionID, Reason); goto refused; } while (0)

CLIENT_PROCEDURE_BINDING(REGISTER_COLLECTION_ITEM) {
    S2C_DATA_REGISTER_COLLECTION_ITEM* Response = PacketInit(S2C_DATA_REGISTER_COLLECTION_ITEM);
    Response->Command = S2C_REGISTER_COLLECTION_ITEM;
    Response->MissionID = Packet->MissionID;
    if (Packet->Signature.Length < sizeof(*Packet) || Packet->InventorySlotCount > 256 ||
        Packet->Signature.Length < sizeof(*Packet) + Packet->InventorySlotCount * sizeof(UInt16)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "COLLECTION register packet: length=%u count=%u", (UInt32)Packet->Signature.Length,
            Packet->Signature.Length >= sizeof(*Packet) ? Packet->InventorySlotCount : 0);
        return SocketSend(Socket, Connection, Response);
    }
    if (!Client || !Character || !Client->CollectionLoaded) COLLECTION_REFUSE("register", "not_loaded");
    if (!CollectionIsOpen(Character)) COLLECTION_REFUSE("register", "quest");
    const struct _CollectionMission* Mission = CollectionFindMission(Packet->TypeID, Packet->CollectionID, Packet->MissionID);
    if (!Mission) COLLECTION_REFUSE("register", "unknown_mission");
    const struct _CollectionMissionSlot* Rule = NULL;
    for (Int32 Index = 0; Index < Mission->SlotCount; Index++) {
        if (Mission->Slots[Index].SlotID == Packet->MissionSlotIndex) Rule = &Mission->Slots[Index];
    }
    if (!Rule || Packet->MissionSlotIndex >= COLLECTION_MAX_SLOTS) COLLECTION_REFUSE("register", "unknown_slot");
    S2C_DATA_COLLECTION_SLOT* State = CollectionFindSlot(Client, Packet->TypeID, Packet->CollectionID, Packet->MissionID, true);
    if (!State) COLLECTION_REFUSE("register", "account_full");

    /* Valida tudo antes de consumir */
    Int32 Remaining = MAX(0, Rule->Need - State->Counts[Packet->MissionSlotIndex]);
    if (!Remaining) COLLECTION_REFUSE("register", "slot_complete");
    for (UInt32 Index = 0; Index < Packet->InventorySlotCount; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex[Index]);
        if (!Slot || !CollectionItemValue(Runtime, Slot, Rule)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "COLLECTION register item: slot=%u item=0x%llx options=0x%llx duration=0x%x need_list=%d/%d",
                (UInt32)Packet->InventorySlotIndex[Index], Slot ? (unsigned long long)Slot->Item.Serial : 0ULL,
                Slot ? (unsigned long long)Slot->ItemOptions : 0ULL, Slot ? Slot->ItemDuration.Serial : 0U, Rule->ItemType, Rule->ItemID);
            COLLECTION_REFUSE("register", "item");
        }
    }
    Int32 Registered = 0;
    for (UInt32 Index = 0; Index < Packet->InventorySlotCount && Remaining > 0; Index++) {
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Packet->InventorySlotIndex[Index]);
        Int32 Value = Slot ? CollectionItemValue(Runtime, Slot, Rule) : 0;
        Int32 Used = MIN(Value, Remaining);
        if (Used <= 0) continue;
        RTItemDataRef UsedData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
        if (Used < Value && Rule->ItemType != COLLECTION_ITEM_TYPE_QUEST)
            Slot->ItemOptions = RTItemWithStackCount(UsedData ? UsedData->ItemType : 0, Slot->ItemOptions, (UInt64)(Value - Used));
        else if (Used < Value) Slot->ItemOptions = RTQuestItemOptions(RTQuestItemGetOptions(Slot->ItemOptions), (UInt64)(Value - Used));
        else RTInventoryClearSlot(Runtime, &Character->InventoryInfo, Slot->SlotIndex);
        Remaining -= Used;
        Registered += Used;
    }
    State->Counts[Packet->MissionSlotIndex] = (UInt16)MIN(Rule->Need, State->Counts[Packet->MissionSlotIndex] + Registered);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    CollectionSave(Client);
    CollectionRefresh(Runtime, Client, Character);
    Response->Success = 1;
    Response->Slot = *State;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "COLLECTION registered: account=%d type=%u collection=%u mission=%u slot=%u added=%d count=%u/%d",
        Client->Account.AccountID, (UInt32)Packet->TypeID, (UInt32)Packet->CollectionID, (UInt32)Packet->MissionID,
        (UInt32)Packet->MissionSlotIndex, Registered, (UInt32)State->Counts[Packet->MissionSlotIndex], Rule->Need);
    return SocketSend(Socket, Connection, Response);

refused:
    if (Client && Client->CollectionLoaded) {
        S2C_DATA_COLLECTION_SLOT* State = CollectionFindSlot(Client, Packet->TypeID, Packet->CollectionID, Packet->MissionID, false);
        if (State) Response->Slot = *State;
    }
    return SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(RECEIVE_COLLECTION_REWARD) {
    S2C_DATA_RECEIVE_COLLECTION_REWARD* Response = PacketInit(S2C_DATA_RECEIVE_COLLECTION_REWARD);
    Response->Command = S2C_RECEIVE_COLLECTION_REWARD;
    if (Packet->Signature.Length < sizeof(*Packet) || Packet->Signature.Length < sizeof(*Packet) + Packet->InventorySlotCount * sizeof(UInt16)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "COLLECTION reward packet: length=%u", (UInt32)Packet->Signature.Length);
        return SocketSend(Socket, Connection, Response);
    }
    if (!Client || !Character || !Client->CollectionLoaded) COLLECTION_REFUSE("reward", "not_loaded");
    const struct _CollectionInfo* Info = CollectionFindInfo(Packet->TypeID, Packet->CollectionID);
    const struct _CollectionMissionReward* Reward = NULL;
    for (Int32 Index = 0; Info && Index < Info->MissionCount; Index++) {
        if (CollectionMissionRewards[Info->MissionStart + Index].MissionID == Packet->MissionID) Reward = &CollectionMissionRewards[Info->MissionStart + Index];
    }
    if (!Reward) COLLECTION_REFUSE("reward", "unknown_mission");
    S2C_DATA_COLLECTION_SLOT* State = CollectionFindSlot(Client, Packet->TypeID, Packet->CollectionID, Packet->MissionID, false);
    if (!State || !CollectionMissionComplete(CollectionFindMission(Packet->TypeID, Packet->CollectionID, Packet->MissionID), State))
        COLLECTION_REFUSE("reward", "incomplete");
    if (State->ReceivedReward) COLLECTION_REFUSE("reward", "already_received");

    if (Reward->RewardType == COLLECTION_REWARD_GEMS) {
        Int32 Quantity = 0;
        for (Int32 Index = 0; Index < CollectionGemRewardsCount; Index++) {
            if (CollectionGemRewards[Index].RewardID == Reward->RewardID) Quantity = CollectionGemRewards[Index].Quantity;
        }
        UInt64 Balance = 0;
        if (Quantity <= 0 || !WalletAddGems(Client->Account.AccountID, (UInt64)Quantity, &Balance)) COLLECTION_REFUSE("reward", "gems");
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Response->RewardType = COLLECTION_REWARD_GEMS;
        PacketAppendValue(UInt32, Balance > 0xFFFFFFFFULL ? 0xFFFFFFFFU : (UInt32)Balance);
    } else if (Reward->RewardType == COLLECTION_REWARD_ITEM) {
        const struct _CollectionItemReward* Item = NULL;
        for (Int32 Index = 0; Index < CollectionItemRewardsCount; Index++) {
            if (CollectionItemRewards[Index].RewardID == Reward->RewardID) Item = &CollectionItemRewards[Index];
        }
        if (!Item || Packet->InventorySlotCount < 1) COLLECTION_REFUSE("reward", "item_reward");
        struct _RTItemSlot Slot = { 0 };
        Slot.Item.Serial = Item->ItemKind;
        Slot.ItemOptions = Item->ItemOption;
        Slot.ItemDuration.Serial = Item->Duration;
        Slot.SlotIndex = Packet->InventorySlotIndex[0];
        if (RTInventoryGetSlot(Runtime, &Character->InventoryInfo, Slot.SlotIndex) ||
            !RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Slot)) COLLECTION_REFUSE("reward", "inventory");
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Response->RewardType = COLLECTION_REWARD_ITEM;
        Response->InventorySlotCount = 1;
        S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM* Row = PacketAppendStruct(S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM);
        Row->ItemID = Slot.Item.Serial;
        Row->ItemOptions = Slot.ItemOptions;
        Row->InventorySlotIndex = Slot.SlotIndex;
        Row->ItemDuration = Slot.ItemDuration.Serial;
    } else {
        COLLECTION_REFUSE("reward", "reward_type");
    }
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
    State->ReceivedReward = 1;
    CollectionSave(Client);
    Response->Success = 1;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "COLLECTION reward: account=%d type=%u collection=%u mission=%u reward_type=%d reward=%d",
        Client->Account.AccountID, (UInt32)Packet->TypeID, (UInt32)Packet->CollectionID, (UInt32)Packet->MissionID, Reward->RewardType,
        Reward->RewardID);
    return SocketSend(Socket, Connection, Response);

refused:
    return SocketSend(Socket, Connection, Response);
}
