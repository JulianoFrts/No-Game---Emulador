#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "EventPass.h"
#include "ForceGemPrices.h"
#include "Notification.h"
#include "Server.h"
#include <stddef.h>
#include <string.h>

/* Tamanhos do fio conferidos em tempo de compilacao (docs/eventpass/analise/20261225-protocolo-eventpass-cliente.md) */
_Static_assert(sizeof(C2S_DATA_EVENT_PASS_REQUEST) == 10, "C2S 2999 deve ter 10 bytes");
_Static_assert(sizeof(C2S_DATA_EVENT_PASS_SELECTION) == 25, "C2S 2998 fixo deve ter 25 bytes");
_Static_assert(offsetof(C2S_DATA_EVENT_PASS_SELECTION, TargetSlots) == 25, "C2S 2998 TargetSlots em +25");
_Static_assert(sizeof(S2C_DATA_EVENT_PASS_SELECTION) == 20, "S2C 2998 fixo deve ter 20 bytes");
_Static_assert(sizeof(S2C_DATA_EVENT_PASS_SELECTION_REWARD) == 38, "S2C 2998 registro de recompensa deve ter 38 bytes");
_Static_assert(sizeof(S2C_DATA_RECEIVE_COLLECTION_REWARD_ITEM) == 30, "item nativo S2C deve ter 30 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_EVENT_PASS_PROGRESS) == 22, "S2C 3001 deve ter 22 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_EVENT_PASS_RESUME) == 22, "S2C 3002 deve ter 22 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_EVENT_PASS_SPECIAL) == 22, "S2C 3003 deve ter 22 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_EVENT_PASS_UPDATE) == 60, "S2C 3004 deve ter 60 bytes");
_Static_assert(sizeof(S2C_DATA_NFY_EVENT_PASS_PREMIUM) == 14, "S2C 3005 deve ter 14 bytes");

static UInt16 EventPassRead16(const UInt8* Data) {
    UInt16 Value;
    memcpy(&Value, Data, sizeof(Value));
    return Value;
}

static UInt32 EventPassRead32(const UInt8* Data) {
    UInt32 Value;
    memcpy(&Value, Data, sizeof(Value));
    return Value;
}

static Void EventPassSendSelectionResult(SocketRef Socket, SocketConnectionRef Connection,
    UInt32 EventPassId, UInt32 Result, UInt32 Grade) {
    S2C_DATA_EVENT_PASS_SELECTION* Response = PacketInit(S2C_DATA_EVENT_PASS_SELECTION);
    Response->Command = S2C_EVENT_PASS_SELECTION;
    Response->EventPassId = EventPassId;
    Response->Result = Result;
    Response->Grade = Grade;
    Response->RewardCount = 0;
    SocketSend(Socket, Connection, Response);
}

/* Item entregue pela recompensa (sem o slot de destino); false se o item nao existe nos dados do servidor */
static Bool EventPassBuildRewardItem(RTRuntimeRef Runtime, const EventPassReward* Reward, struct _RTItemSlot* Slot) {
    RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, (Int32)(Reward->ItemIdx & RUNTIME_ITEM_MASK_INDEX));
    if (!ItemData) return false;
    memset(Slot, 0, sizeof(*Slot));
    Slot->Item.Serial = (UInt64)Reward->ItemIdx | ((UInt64)Reward->ItemOpt << 32);
    Slot->ItemOptions = (UInt64)Reward->ItemDataLow | ((UInt64)Reward->ItemDataHigh << 32);
    Slot->ItemOptions = RTItemNormalizeOptions(ItemData, Slot->ItemOptions);
    if (ItemData->MaxStackSize > 1 && RTItemGetStackCount(ItemData->ItemType, Slot->ItemOptions) < 1) {
        Slot->ItemOptions = RTItemWithStackCount(ItemData->ItemType, Slot->ItemOptions, 1);
    }
    Slot->ItemDuration.Serial = Reward->DurationIdx > 0 ? RTItemDurationWord((Int32)Reward->DurationIdx, 0) : 0;
    return true;
}

/* Depois de resgatar um efeito especial: soma os bonus no servidor e liga a tecnica no cliente (S2C 3003 Kind 0) */
static Void EventPassRefreshEffect(SocketRef Socket, SocketConnectionRef Connection, RTRuntimeRef Runtime,
    ClientContextRef Client, RTCharacterRef Character) {
    UInt32 EventPassId = 0;
    UInt32 Effect = EventPassActiveEffect(Client->CharacterDatabaseID, &EventPassId);
    if (!Effect) return;
    Character->EventPassEffectSkillID = (Int32)Effect;
    RTCharacterInitializeAttributes(Runtime, Character);
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    S2C_DATA_NFY_EVENT_PASS_SPECIAL* Notification = PacketInit(S2C_DATA_NFY_EVENT_PASS_SPECIAL);
    Notification->Command = S2C_NFY_EVENT_PASS_SPECIAL;
    Notification->EventPassId = EventPassId;
    Notification->Kind = 0;
    Notification->Id = Effect;
    Notification->Arg = EVENT_PASS_EFFECT_LEVEL;
    SocketSend(Socket, Connection, Notification);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS effect active: character=%d pass=%u skill=%u",
        Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)Effect);
}

/* Slot zerado (ItemID 0) = efeito especial: no S2C 2998 o cliente so marca como recebido */
typedef struct {
    UInt32 Grade;
    UInt32 Track;
    struct _RTItemSlot Slot;
} EventPassGrant;

/* Efeitos especiais nao ocupam slot, mas ocupam um registro da resposta */
#define EVENT_PASS_MAX_GRANTS (EVENT_PASS_SELECTION_MAX_SLOTS + 64)

/* "Receber tudo" (C2S 2998 SelectionType 1, emissor EP42 0x14017F9C8): o cliente percorre os niveis em ordem, faixa gratis
 * e depois premium, soma os slots de cada recompensa pendente e para na primeira que nao couber no inventario. Aqui a mesma
 * ordem consome os slots recebidos. Reservas no banco em uma transacao: ou grava e entrega tudo, ou nada.
 * Devolve o Result do S2C 2998; em caso de sucesso a resposta ja foi enviada. */
static UInt32 EventPassClaimAll(SocketRef Socket, SocketConnectionRef Connection, RTRuntimeRef Runtime, ClientContextRef Client,
    RTCharacterRef Character, const EventPassSeason* Season, const EventPassState* State,
    const UInt16* TargetSlots, UInt32 SlotCount) {
    static EventPassGrant Grants[EVENT_PASS_MAX_GRANTS];
    static struct _RTCharacterInventoryInfo InventoryBackup;
    UInt32 EventPassId = Season->EventPassId;
    UInt64 SeasonKey = Season->Times[0];

    UInt8 Claims[EVENT_PASS_GRADE_LIMIT + 1];
    if (!EventPassLoadClaims(Client->CharacterDatabaseID, EventPassId, SeasonKey, Claims)) return EVENT_PASS_CLAIM_RESULT_INTERNAL;
    if (!EventPassBeginClaims()) return EVENT_PASS_CLAIM_RESULT_INTERNAL;

    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
    UInt32 MaxGrade = EventPassMaxGrade(EventPassId);
    UInt32 Used = 0, GrantCount = 0, RewardCount = 0, EffectCount = 0;
    Bool Full = false, Failed = false;
    for (UInt32 Grade = 1; Grade <= MaxGrade && Grade <= EVENT_PASS_GRADE_LIMIT && !Full && !Failed; Grade++) {
        if (!EventPassGradeUnlocked(EventPassId, State->Level, Grade)) break;
        for (UInt32 Track = 0; Track <= (State->Premium ? 1U : 0U) && !Full && !Failed; Track++) {
            if (Claims[Grade] & (1U << Track)) continue;
            const EventPassReward* Reward = EventPassFindReward(EventPassId, Grade, Track);
            if (!Reward) continue;
            if (Reward->SpecialReward != 0 && RTRuntimeGetCharacterSkillDataByID(Runtime, (Int32)Reward->SpecialReward) &&
                GrantCount < EVENT_PASS_MAX_GRANTS - EVENT_PASS_SELECTION_MAX_SLOTS + Used) {
                if (EventPassAcquireClaim(Client->CharacterDatabaseID, EventPassId, SeasonKey, Grade, Track) != 1) {
                    Failed = true;
                    break;
                }
                EventPassGrant* Grant = &Grants[GrantCount++];
                memset(Grant, 0, sizeof(*Grant));
                Grant->Grade = Grade;
                Grant->Track = Track;
                EffectCount++;
                RewardCount++;
                continue;
            }
            struct _RTItemSlot Item;
            if (Reward->SpecialReward != 0 || Reward->ItemIdx == 0 || Reward->ItemCount == 0 ||
                !EventPassBuildRewardItem(Runtime, Reward, &Item)) {
                LogMessageFormat(LOG_LEVEL_WARNING, "EVENT_PASS claim all: skipped pass=%u grade=%u track=%u item=%u count=%u special=%u",
                    (unsigned)EventPassId, (unsigned)Grade, (unsigned)Track, (unsigned)Reward->ItemIdx,
                    (unsigned)Reward->ItemCount, (unsigned)Reward->SpecialReward);
                continue;
            }
            if (Reward->ItemCount > SlotCount - Used) {
                Full = true;
                break;
            }
            if (EventPassAcquireClaim(Client->CharacterDatabaseID, EventPassId, SeasonKey, Grade, Track) != 1) {
                Failed = true;
                break;
            }
            for (UInt32 Index = 0; Index < Reward->ItemCount; Index++) {
                EventPassGrant* Grant = &Grants[GrantCount];
                Grant->Grade = Grade;
                Grant->Track = Track;
                Grant->Slot = Item;
                Grant->Slot.SlotIndex = TargetSlots[Used];
                if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &Grant->Slot)) {
                    Failed = true;
                    break;
                }
                Used++;
                GrantCount++;
            }
            RewardCount++;
        }
    }

    if (Failed || GrantCount == 0) {
        EventPassEndClaims(false);
        memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
        if (Failed) return EVENT_PASS_CLAIM_RESULT_INTERNAL;
        return Full ? EVENT_PASS_CLAIM_RESULT_INVENTORY : EVENT_PASS_CLAIM_RESULT_GENERIC;
    }
    if (!EventPassEndClaims(true)) {
        memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
        return EVENT_PASS_CLAIM_RESULT_INTERNAL;
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    for (UInt32 Index = 0; Index < GrantCount; Index++) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim all item: character=%d pass=%u grade=%u track=%u slot=%u item=%llu options=%llu",
            Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)Grants[Index].Grade, (unsigned)Grants[Index].Track,
            (unsigned)Grants[Index].Slot.SlotIndex, (unsigned long long)Grants[Index].Slot.Item.Serial,
            (unsigned long long)Grants[Index].Slot.ItemOptions);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "EVENT_PASS claim all ok: account=%d character=%d pass=%u level=%u rewards=%u effects=%u items=%u slots=%u partial=%d season_key=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)State->Level,
        (unsigned)RewardCount, (unsigned)EffectCount, (unsigned)Used, (unsigned)SlotCount, Full ? 1 : 0, (unsigned long long)SeasonKey);

    S2C_DATA_EVENT_PASS_SELECTION* Response = PacketInit(S2C_DATA_EVENT_PASS_SELECTION);
    Response->Command = S2C_EVENT_PASS_SELECTION;
    Response->EventPassId = EventPassId;
    Response->Result = EVENT_PASS_CLAIM_RESULT_OK;
    /* +14 so e lido em registros sem item, como o id do efeito daquele nivel; com varios no lote, 0 mantem o que veio no 2999 */
    Response->Grade = 0;
    Response->RewardCount = (UInt16)GrantCount;
    for (UInt32 Index = 0; Index < GrantCount; Index++) {
        const EventPassGrant* Grant = &Grants[Index];
        S2C_DATA_EVENT_PASS_SELECTION_REWARD* Record = PacketAppendStruct(S2C_DATA_EVENT_PASS_SELECTION_REWARD);
        Record->Grade = Grant->Grade;
        Record->Track = Grant->Track;
        Record->Item.ItemID = Grant->Slot.Item.Serial;
        Record->Item.Unknown1 = 0;
        Record->Item.ItemOptions = Grant->Slot.ItemOptions;
        Record->Item.InventorySlotIndex = (UInt16)Grant->Slot.SlotIndex;
        Record->Item.ItemDuration = Grant->Slot.ItemDuration.Serial;
    }
    SocketSend(Socket, Connection, Response);
    if (EffectCount > 0) EventPassRefreshEffect(Socket, Connection, Runtime, Client, Character);
    return EVENT_PASS_CLAIM_RESULT_OK;
}

/* Resgate individual ou em lote (C2S 2998): mesmas validacoes do EP39 (EventPass.cpp:4390-5086), com inventario/banco do servidor.
 * Slot alvo vazio + RTInventorySetSlot; reserva do claim em event_pass_claim antes da entrega e rollback se algo falhar. */
CLIENT_PROCEDURE_BINDING(EVENT_PASS_SELECTION) {
    if (!Runtime || !Character || !Client) return SocketDisconnect(Socket, Connection);

    const UInt8* Raw = (const UInt8*)Packet;
    UInt32 Length = Packet->Signature.Length;
    UInt32 EventPassId = 0;
    UInt32 SelectionLevel = 0;
    UInt32 Track = 0;
    if (Length >= 25) {
        EventPassId = EventPassRead32(Raw + 10);
        SelectionLevel = EventPassRead32(Raw + 14);
        Track = EventPassRead32(Raw + 18);
    }

    if (Length < 25 || Length > EVENT_PASS_SELECTION_MAX_PACKET) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim refused: character=%d length=%u (invalid) result=%u",
            Client->CharacterDatabaseID, (unsigned)Length, (unsigned)EVENT_PASS_CLAIM_RESULT_GENERIC);
        EventPassSendSelectionResult(Socket, Connection, EventPassId, EVENT_PASS_CLAIM_RESULT_GENERIC, SelectionLevel);
        return;
    }

    UInt8 SelectionType = Raw[22];
    UInt16 SelectionCount = EventPassRead16(Raw + 23);
    UInt64 ExpectedLength = 25ULL + (UInt64)SelectionCount * 2ULL;
    if (ExpectedLength != (UInt64)Length || ExpectedLength > EVENT_PASS_SELECTION_MAX_PACKET) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim refused: character=%d length=%u count=%u expected=%llu (size)",
            Client->CharacterDatabaseID, (unsigned)Length, (unsigned)SelectionCount, (unsigned long long)ExpectedLength);
        EventPassSendSelectionResult(Socket, Connection, EventPassId, EVENT_PASS_CLAIM_RESULT_GENERIC, SelectionLevel);
        return;
    }

    if (!EventPassEnabled()) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim refused: character=%d pass=%u disabled",
            Client->CharacterDatabaseID, (unsigned)EventPassId);
        EventPassSendSelectionResult(Socket, Connection, EventPassId, EVENT_PASS_CLAIM_RESULT_GENERIC, SelectionLevel);
        return;
    }

#define EVENT_PASS_REFUSE(Result) do { \
    LogMessageFormat(LOG_LEVEL_CONNECTION, \
        "EVENT_PASS claim refused: character=%d pass=%u grade=%u track=%u type=%u count=%u result=%u at line %d", \
        Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)SelectionLevel, (unsigned)Track, \
        (unsigned)SelectionType, (unsigned)SelectionCount, (unsigned)(Result), __LINE__); \
    EventPassSendSelectionResult(Socket, Connection, EventPassId, (Result), SelectionLevel); \
    return; \
} while (0)

    /* No lote (SelectionType 1) nivel e faixa sao so o que estava selecionado na janela: nao entram na validacao */
    if (SelectionType > 1) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    if (SelectionType == 0 && (SelectionLevel == 0 || SelectionLevel > 0xFFFFU || Track > 1)) {
        EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    }
    if (SelectionCount > EVENT_PASS_SELECTION_MAX_SLOTS) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);

    const EventPassSeason* Season = EventPassFindSeason(EventPassId);
    if (!Season) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    UInt64 SeasonKey = Season->Times[0];
    if (SeasonKey == 0) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INTERNAL);

    EventPassState State;
    if (!EventPassLoadState(Client->CharacterDatabaseID, EventPassId, SeasonKey, &State)) {
        EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INTERNAL);
    }

    UInt16 TargetSlots[EVENT_PASS_SELECTION_MAX_SLOTS];
    for (Int32 Index = 0; Index < SelectionCount; Index++) {
        TargetSlots[Index] = EventPassRead16(Raw + 25 + Index * 2);
        if (TargetSlots[Index] >= RUNTIME_INVENTORY_TOTAL_SIZE) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);
        for (Int32 Prev = 0; Prev < Index; Prev++) {
            if (TargetSlots[Prev] == TargetSlots[Index]) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);
        }
        if (RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetSlots[Index]) != NULL) {
            EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);
        }
    }

    if (SelectionType == 1) {
        UInt32 Result = EventPassClaimAll(Socket, Connection, Runtime, Client, Character, Season, &State, TargetSlots, SelectionCount);
        if (Result != EVENT_PASS_CLAIM_RESULT_OK) EVENT_PASS_REFUSE(Result);
        return;
    }

    if (!EventPassGradeUnlocked(EventPassId, State.Level, SelectionLevel)) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    if (Track == 1 && !State.Premium) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);

    const EventPassReward* Reward = EventPassFindReward(EventPassId, SelectionLevel, Track);
    if (!Reward) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    if (Reward->SpecialReward != 0 && RTRuntimeGetCharacterSkillDataByID(Runtime, (Int32)Reward->SpecialReward)) {
        Int32 EffectClaim = EventPassAcquireClaim(Client->CharacterDatabaseID, EventPassId, SeasonKey, SelectionLevel, Track);
        if (EffectClaim == 0) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
        if (EffectClaim < 0) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INTERNAL);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim ok: account=%d character=%d pass=%u grade=%u track=%u special=%u season_key=%llu",
            Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)SelectionLevel,
            (unsigned)Track, (unsigned)Reward->SpecialReward, (unsigned long long)SeasonKey);

        /* Sem item: um registro com ItemID 0 e o id do efeito em +14 (receptor EP42 0x140182FD0) */
        S2C_DATA_EVENT_PASS_SELECTION* EffectResponse = PacketInit(S2C_DATA_EVENT_PASS_SELECTION);
        EffectResponse->Command = S2C_EVENT_PASS_SELECTION;
        EffectResponse->EventPassId = EventPassId;
        EffectResponse->Result = EVENT_PASS_CLAIM_RESULT_OK;
        EffectResponse->Grade = Reward->SpecialReward;
        EffectResponse->RewardCount = 1;
        S2C_DATA_EVENT_PASS_SELECTION_REWARD* EffectRecord = PacketAppendStruct(S2C_DATA_EVENT_PASS_SELECTION_REWARD);
        EffectRecord->Grade = SelectionLevel;
        EffectRecord->Track = Track;
        SocketSend(Socket, Connection, EffectResponse);
        EventPassRefreshEffect(Socket, Connection, Runtime, Client, Character);
        return;
    }
    if (Reward->SpecialReward != 0 || Reward->ItemIdx == 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS claim refused: character=%d pass=%u grade=%u track=%u special=%u item=%u",
            Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)SelectionLevel, (unsigned)Track,
            (unsigned)Reward->SpecialReward, (unsigned)Reward->ItemIdx);
        EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    }
    if (Reward->ItemCount == 0 || Reward->ItemCount > 0xFFFFU || SelectionCount != Reward->ItemCount) {
        EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);
    }

    struct _RTItemSlot BaseSlot;
    if (!EventPassBuildRewardItem(Runtime, Reward, &BaseSlot)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS claim refused: item data not found pass=%u grade=%u track=%u item=%u",
            (unsigned)EventPassId, (unsigned)SelectionLevel, (unsigned)Track, (unsigned)Reward->ItemIdx);
        EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INTERNAL);
    }

    Int32 Acquire = EventPassAcquireClaim(Client->CharacterDatabaseID, EventPassId, SeasonKey, SelectionLevel, Track);
    if (Acquire == 0) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_GENERIC);
    if (Acquire < 0) EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INTERNAL);

    static struct _RTCharacterInventoryInfo InventoryBackup;
    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
    for (Int32 Index = 0; Index < SelectionCount; Index++) {
        struct _RTItemSlot NewSlot = BaseSlot;
        NewSlot.SlotIndex = TargetSlots[Index];
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &NewSlot)) {
            memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
            EventPassRollbackClaim(Client->CharacterDatabaseID, EventPassId, SeasonKey, SelectionLevel, Track);
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS claim: slot %u rejected item %llu options %llu",
                (unsigned)TargetSlots[Index], (unsigned long long)BaseSlot.Item.Serial,
                (unsigned long long)BaseSlot.ItemOptions);
            EVENT_PASS_REFUSE(EVENT_PASS_CLAIM_RESULT_INVENTORY);
        }
    }

    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;

    S2C_DATA_EVENT_PASS_SELECTION* Response = PacketInit(S2C_DATA_EVENT_PASS_SELECTION);
    Response->Command = S2C_EVENT_PASS_SELECTION;
    Response->EventPassId = EventPassId;
    Response->Result = EVENT_PASS_CLAIM_RESULT_OK;
    Response->Grade = SelectionLevel;
    Response->RewardCount = SelectionCount;
    for (Int32 Index = 0; Index < SelectionCount; Index++) {
        S2C_DATA_EVENT_PASS_SELECTION_REWARD* Record = PacketAppendStruct(S2C_DATA_EVENT_PASS_SELECTION_REWARD);
        RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, TargetSlots[Index]);
        Record->Grade = SelectionLevel;
        Record->Track = Track;
        Record->Item.ItemID = Slot ? Slot->Item.Serial : BaseSlot.Item.Serial;
        Record->Item.Unknown1 = 0;
        Record->Item.ItemOptions = Slot ? Slot->ItemOptions : BaseSlot.ItemOptions;
        Record->Item.InventorySlotIndex = TargetSlots[Index];
        Record->Item.ItemDuration = Slot ? Slot->ItemDuration.Serial : BaseSlot.ItemDuration.Serial;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "EVENT_PASS claim ok: account=%d character=%d pass=%u grade=%u track=%u items=%u season_key=%llu item=%llu options=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)SelectionLevel,
        (unsigned)Track, (unsigned)SelectionCount, (unsigned long long)SeasonKey,
        (unsigned long long)BaseSlot.Item.Serial, (unsigned long long)BaseSlot.ItemOptions);
    SocketSend(Socket, Connection, Response);
#undef EVENT_PASS_REFUSE
}

/* C2S 2999: somente cabecalho de 10 bytes; resposta = 2999 S2C (com EmptyTable, cabecalho de 30 bytes e contadores zero,
 * sem 3002/3005; com EmptyTable=0, a tabela montada do event_pass.xml + estado 3002/3005 das temporadas) */
CLIENT_PROCEDURE_BINDING(EVENT_PASS_REQUEST) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length != sizeof(C2S_DATA_EVENT_PASS_REQUEST)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS request ignored: character=%d length=%u (expected 10)",
            Client->CharacterDatabaseID, (unsigned)Packet->Signature.Length);
        return;
    }
    if (!EventPassEnabled()) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS request ignored: character=%d system disabled",
            Client->CharacterDatabaseID);
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS request: account=%d character=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID);
    EventPassRequestTable(Server, Client);
}

/* Gems da conta (editor_account_balances.force_gems), a mesma moeda azul gasta pela Loja Cash (WorldSvr/OnGetCashBalance.c) */
extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);
extern Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);

/* Preco do Premium em Gems (a janela "Compra Premium" do cliente mostra 500) */
#define EVENT_PASS_PREMIUM_PRICE 500

/* Monta o S2C 3005 (NFY_EVENT_PASS_PREMIUM) direto nesta conexao (o emissor de login fica em EventPass.c, static) */
static Void EventPassReplyPremium(SocketRef Socket, SocketConnectionRef Connection, UInt32 Result, UInt32 EventPassId) {
    S2C_DATA_NFY_EVENT_PASS_PREMIUM* Response = PacketInit(S2C_DATA_NFY_EVENT_PASS_PREMIUM);
    Response->Command = S2C_NFY_EVENT_PASS_PREMIUM;
    Response->Result = Result;
    Response->EventPassId = EventPassId;
    SocketSend(Socket, Connection, Response);
}

/* Resultados do S2C 2569 para os servicos 36 e 39 (receptor EP42 0x140187BC8): 0 = ok e atualiza as Gems do cliente,
 * 3 = Gems insuficientes (msg 1759); os demais nao mostram mensagem */
#define EVENT_PASS_SERVICE_RESULT_OK      0
#define EVENT_PASS_SERVICE_RESULT_GENERIC 1
#define EVENT_PASS_SERVICE_RESULT_GEMS    3

static Void EventPassReplyService(SocketRef Socket, SocketConnectionRef Connection, Int32 ServiceType, Int32 Result, UInt64 Gems) {
    S2C_DATA_PURCHASE_PREMIUM_SERVICE* Response = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
    Response->Command = S2C_OVERLORD_MASTERY_RESET;
    Response->Result = Result;
    Response->ServiceType = ServiceType;
    Response->ForceGemCount = Gems > 0x7fffffffULL ? 0x7fffffff : (Int32)Gems;
    SocketSend(Socket, Connection, Response);
}

/* C2S 2569 servico 36 (emissor EP42 0x14017F3B4, 18 bytes: servico + UInt32 EventPassId): compra do Premium do Passe.
 * Cobra Gems, grava premium=true no estado da temporada (event_pass_state; reenviado no login) e responde 2569 com o
 * saldo e 3005 Result=2, que ativa o premium no cliente (docs/eventpass/analise, secao 5). */
Void EventPassPremiumBuy(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
    RTCharacterRef Character, UInt32 EventPassId) {
    UInt64 CurrentGems = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];

    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS premium buy request: account=%d character=%d pass=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId);

    const EventPassSeason* Season = EventPassEnabled() ? EventPassFindSeason(EventPassId) : NULL;
    if (!Season) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS premium refused: unknown or disabled pass=%u character=%d",
            (unsigned)EventPassId, Client->CharacterDatabaseID);
        EventPassReplyService(Socket, Connection, EVENT_PASS_PREMIUM_SERVICE, EVENT_PASS_SERVICE_RESULT_GENERIC, CurrentGems);
        return;
    }

    EventPassState State;
    if (!EventPassLoadState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS premium refused: state unreadable pass=%u character=%d",
            (unsigned)Season->EventPassId, Client->CharacterDatabaseID);
        EventPassReplyService(Socket, Connection, EVENT_PASS_PREMIUM_SERVICE, EVENT_PASS_SERVICE_RESULT_GENERIC, CurrentGems);
        return;
    }

    if (State.Premium) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS premium already owned: pass=%u character=%d",
            (unsigned)Season->EventPassId, Client->CharacterDatabaseID);
        EventPassReplyPremium(Socket, Connection, 2, Season->EventPassId);
        return;
    }

    UInt64 Balance = 0;
    if (!WalletSpendGems(Client->Account.AccountID, (UInt64)EVENT_PASS_PREMIUM_PRICE, &Balance)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "EVENT_PASS premium refused: insufficient gems account=%d pass=%u price=%u",
            Client->Account.AccountID, (unsigned)Season->EventPassId, (unsigned)EVENT_PASS_PREMIUM_PRICE);
        EventPassReplyService(Socket, Connection, EVENT_PASS_PREMIUM_SERVICE, EVENT_PASS_SERVICE_RESULT_GEMS, CurrentGems);
        return;
    }

    State.Premium = true;
    if (!EventPassSaveState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State)) {
        UInt64 Back = 0;
        Bool Refunded = WalletAddGems(Client->Account.AccountID, (UInt64)EVENT_PASS_PREMIUM_PRICE, &Back);
        LogMessageFormat(LOG_LEVEL_ERROR,
            "EVENT_PASS premium refused: save failed account=%d pass=%u price=%u refunded=%d",
            Client->Account.AccountID, (unsigned)Season->EventPassId, (unsigned)EVENT_PASS_PREMIUM_PRICE, Refunded ? 1 : 0);
        EventPassReplyService(Socket, Connection, EVENT_PASS_PREMIUM_SERVICE, EVENT_PASS_SERVICE_RESULT_GENERIC, Refunded ? Back : Balance);
        return;
    }

    /* Sincroniza o personagem com o saldo da conta, como na Loja Cash */
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "EVENT_PASS premium bought: account=%d character=%d pass=%u price=%u gems_left=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)Season->EventPassId,
        (unsigned)EVENT_PASS_PREMIUM_PRICE, (unsigned long long)Balance);
    EventPassReplyService(Socket, Connection, EVENT_PASS_PREMIUM_SERVICE, EVENT_PASS_SERVICE_RESULT_OK, Balance);
    EventPassReplyPremium(Socket, Connection, 2, Season->EventPassId);
}

/* Gems por EVENT_PASS_POINT_STEP pontos: pool 39 da tabela 2571, indice = EventPassId; -1 se nao houver */
static Int32 EventPassPointPrice(UInt32 EventPassId) {
    for (Int32 Index = 0; Index < (Int32)(sizeof(kForceGemPrices) / sizeof(kForceGemPrices[0])); Index++) {
        if (kForceGemPrices[Index].Pool == EVENT_PASS_POINT_SERVICE && kForceGemPrices[Index].Index == (Int32)EventPassId) {
            return kForceGemPrices[Index].Price;
        }
    }
    return -1;
}

/* C2S 2569 servico 39 (emissor EP42 0x140181954): compra de pontos do Passe (botao UP). Cobra Gems, soma os pontos,
 * sobe os niveis, grava o estado e responde 2569 com o saldo e 3002 com nivel/pontos/pontos comprados no dia. */
Void EventPassPointBuy(SocketRef Socket, SocketConnectionRef Connection, ClientContextRef Client,
    RTCharacterRef Character, UInt32 EventPassId, UInt32 Points) {
    UInt64 CurrentGems = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    UInt32 Requested = Points;

#define EVENT_PASS_POINT_REFUSE(Reason) do { \
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS points refused: account=%d character=%d pass=%u points=%u reason=%s", \
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)Requested, (Reason)); \
    EventPassReplyService(Socket, Connection, EVENT_PASS_POINT_SERVICE, EVENT_PASS_SERVICE_RESULT_GENERIC, CurrentGems); \
    return; \
} while (0)

    const EventPassSeason* Season = EventPassEnabled() ? EventPassFindSeason(EventPassId) : NULL;
    if (!Season) EVENT_PASS_POINT_REFUSE("season");
    if (EventPassSeasonEnded(Season)) EVENT_PASS_POINT_REFUSE("ended");
    Int32 UnitPrice = EventPassPointPrice(EventPassId);
    if (UnitPrice <= 0) EVENT_PASS_POINT_REFUSE("price");

    /* O cliente mostra o preco de pontos / 5: a sobra digitada (ex.: 7) nao e cobrada nem somada */
    Points -= Points % EVENT_PASS_POINT_STEP;
    if (Points == 0) EVENT_PASS_POINT_REFUSE("points");

    EventPassState State;
    if (!EventPassLoadState(Client->CharacterDatabaseID, EventPassId, Season->Times[0], &State)) EVENT_PASS_POINT_REFUSE("state");

    UInt32 Limit = EventPassPointLimit(Season);
    if (State.PurchasedPoint >= Limit || Points > Limit - State.PurchasedPoint) EVENT_PASS_POINT_REFUSE("limit");

    /* So vende o que falta para o ultimo nivel (arredondado para cima no passo de 5) */
    UInt32 Missing = EventPassPointsToMaxLevel(EventPassId, &State);
    if (Missing == 0) EVENT_PASS_POINT_REFUSE("max_level");
    Missing = (Missing + EVENT_PASS_POINT_STEP - 1) / EVENT_PASS_POINT_STEP * EVENT_PASS_POINT_STEP;
    if (Points > Missing) Points = Missing;
#undef EVENT_PASS_POINT_REFUSE

    UInt64 Price = (UInt64)(Points / EVENT_PASS_POINT_STEP) * (UInt64)UnitPrice;
    UInt64 Balance = 0;
    if (!WalletSpendGems(Client->Account.AccountID, Price, &Balance)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS points refused: insufficient gems account=%d pass=%u points=%u price=%llu",
            Client->Account.AccountID, (unsigned)EventPassId, (unsigned)Points, (unsigned long long)Price);
        EventPassReplyService(Socket, Connection, EVENT_PASS_POINT_SERVICE, EVENT_PASS_SERVICE_RESULT_GEMS, CurrentGems);
        return;
    }

    UInt32 OldLevel = State.Level;
    EventPassAddPoints(EventPassId, &State, Points);
    State.PurchasedPoint += Points;
    if (!EventPassSaveState(Client->CharacterDatabaseID, EventPassId, Season->Times[0], &State)) {
        UInt64 Back = 0;
        Bool Refunded = WalletAddGems(Client->Account.AccountID, Price, &Back);
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS points refused: save failed account=%d pass=%u price=%llu refunded=%d",
            Client->Account.AccountID, (unsigned)EventPassId, (unsigned long long)Price, Refunded ? 1 : 0);
        EventPassReplyService(Socket, Connection, EVENT_PASS_POINT_SERVICE, EVENT_PASS_SERVICE_RESULT_GENERIC,
            Refunded ? Back : Balance);
        return;
    }

    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "EVENT_PASS points bought: account=%d character=%d pass=%u requested=%u points=%u price=%llu level=%u->%u point=%u purchased=%u/%u gems_left=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)EventPassId, (unsigned)Requested, (unsigned)Points,
        (unsigned long long)Price, (unsigned)OldLevel, (unsigned)State.Level, (unsigned)State.Point,
        (unsigned)State.PurchasedPoint, (unsigned)Limit, (unsigned long long)Balance);
    EventPassReplyService(Socket, Connection, EVENT_PASS_POINT_SERVICE, EVENT_PASS_SERVICE_RESULT_OK, Balance);

    S2C_DATA_NFY_EVENT_PASS_RESUME* Resume = PacketInit(S2C_DATA_NFY_EVENT_PASS_RESUME);
    Resume->Command = S2C_NFY_EVENT_PASS_RESUME;
    Resume->EventPassId = EventPassId;
    Resume->Level = State.Level;
    Resume->Point = State.Point;
    Resume->PurchasedPoint = State.PurchasedPoint;
    SocketSend(Socket, Connection, Resume);
}
