#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "EventBingo.h"
#include "Notification.h"
#include "Server.h"
#include "WarehouseState.h"

/* Resultados do C2S 1006 (receptor do cliente 0x1408A0E90 e as mensagens RC_FAIL_INVALID_BINGO_*) */
#define BINGO_RESULT_OK 0
#define BINGO_RESULT_INVALID_EVENT 0x82
#define BINGO_RESULT_DATETIME 0x20
#define BINGO_RESULT_ID 0x21
#define BINGO_RESULT_SLOT 0x30
#define BINGO_RESULT_SLOT_COUNT 0x31
#define BINGO_RESULT_LINE 0x40
#define BINGO_RESULT_REWARD_COUNT 0x50
#define BINGO_RESULT_USERSTATE 0x60

#define BINGO_ACTION_PERIOD 7
#define BINGO_ACTION_CLAIM 8
#define BINGO_ACTION_COMPLETE 11
#define BINGO_ACTION_REFRESH 9
#define BINGO_ACTION_CHANGE 10
#define BINGO_RESULT_LIMIT 0x12
#define BINGO_RESULT_COST 0x10
/* Posicoes no pedido de resgate (pacote inteiro, cabecalho de 10 bytes): u8 quadro, u16 n + u32[25] casas, u16 m + u32[13] linhas, u16 k + k x 28 B */
#define BINGO_REQ_CELL_COUNT 19
#define BINGO_REQ_CELLS 21
#define BINGO_REQ_LINE_COUNT 0x79
#define BINGO_REQ_LINES 0x7b
#define BINGO_REQ_ITEM_COUNT 0xaf
#define BINGO_REQ_ITEMS 0xb1
#define BINGO_REQ_ITEM_SIZE 28

static Void BingoReply(SocketRef Socket, SocketConnectionRef Connection, UInt32 EventID, UInt32 Action, UInt8 Result) {
    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EventID;
    Response->Action = Action;
    Response->Result = Result;
    SocketSend(Socket, Connection, Response);
}

static UInt16 BingoRead16(const UInt8* Data) { UInt16 Value; memcpy(&Value, Data, sizeof(Value)); return Value; }
static UInt32 BingoRead32(const UInt8* Data) { UInt32 Value; memcpy(&Value, Data, sizeof(Value)); return Value; }
static UInt64 BingoRead64(const UInt8* Data) { UInt64 Value; memcpy(&Value, Data, sizeof(Value)); return Value; }

/* Bits das opcoes que guardam a quantidade de um item empilhavel (0 se o item nao empilha) */
static UInt64 BingoCountMask(RTRuntimeRef Runtime, UInt64 Item) {
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(Item & RUNTIME_ITEM_MASK_INDEX));
    if (!Data || Data->MaxStackSize <= 1) return 0;
    return RTItemStackCountMask(Data->ItemType);
}

/* O cliente manda as opcoes de cada item sem a quantidade; a quantidade e a diferenca para as opcoes completas. Vale para qualquer item
 * (inclusive os que o servidor nao conhece): Base cabe em Full, a diferenca nao toca os bits de Base e e pequena. */
static Bool BingoLooseCount(UInt64 Base, UInt64 Full) {
    return Base <= Full && ((Full - Base) & Base) == 0 && (Full - Base) <= 0xFFFFF;
}

/* Diagnostico: item:opcoes do pedido do cliente (c) e da lista do servidor (s), seis por linha do log */
static Void BingoDumpLists(const UInt8* Raw, UInt16 ItemCount, const EventBingoReward* Rewards, Int32 RewardCount) {
    Char Line[256];
    for (Int32 Pass = 0; Pass < 2; Pass++) {
        Int32 Total = Pass == 0 ? (Int32)ItemCount : RewardCount;
        for (Int32 Start = 0; Start < Total; Start += 6) {
            Int32 Used = snprintf(Line, sizeof(Line), "EVENT_BINGO %s[%d..]:", Pass == 0 ? "client" : "server", Start);
            for (Int32 Index = Start; Index < Total && Index < Start + 6 && Used < (Int32)sizeof(Line) - 40; Index++) {
                unsigned long long Item, Options;
                if (Pass == 0) {
                    const UInt8* Entry = Raw + BINGO_REQ_ITEMS + Index * BINGO_REQ_ITEM_SIZE;
                    Item = BingoRead64(Entry + 4); Options = BingoRead64(Entry + 12);
                } else {
                    Item = Rewards[Index].Item; Options = Rewards[Index].Options;
                }
                Used += snprintf(Line + Used, sizeof(Line) - Used, " %llx:%llx", Item, Options);
            }
            LogMessage(LOG_LEVEL_CONNECTION, Line);
        }
    }
}

/* Recusa do resgate com o motivo (linha do codigo) no log: "Evento invalido" no cliente nao diz qual validacao falhou */
#define BINGO_REFUSE(Result) do { \
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim refused: character=%d result=0x%x at line %d cells=0x%x lines=0x%x", \
        Client->CharacterDatabaseID, (unsigned)(Result), __LINE__, (unsigned)Cells, (unsigned)Lines); \
    BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, (Result)); \
    return; \
} while (0)

/* Resgate (acao 8): casas concluidas e linhas completas viram os itens da cartela, nos espacos do inventario que o cliente escolheu */
static Void BingoClaim(ServerContextRef Server, SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection,
                       RTRuntimeRef Runtime, RTCharacterRef Character, C2S_DATA_EVENT_BINGO* Packet) {
    const UInt8* Raw = (const UInt8*)Packet;
    UInt32 Length = Packet->Signature.Length;
    UInt32 Action = Packet->Action;
    UInt32 Cells = 0, Lines = 0;
    (Void)Server;
    if (Length < BINGO_REQ_ITEMS) { BINGO_REFUSE(BINGO_RESULT_ID); }

    UInt32 Period = 0, Board = 0;
    if (!EventBingoActivePeriod(&Period, &Board)) { BINGO_REFUSE(BINGO_RESULT_DATETIME); }

    UInt16 CellCount = BingoRead16(Raw + BINGO_REQ_CELL_COUNT);
    UInt16 LineCount = BingoRead16(Raw + BINGO_REQ_LINE_COUNT);
    UInt16 ItemCount = BingoRead16(Raw + BINGO_REQ_ITEM_COUNT);
    if (CellCount > EVENT_BINGO_CELLS || LineCount > EVENT_BINGO_LINES || (CellCount + LineCount) == 0 ||
        Length < BINGO_REQ_ITEMS + (UInt32)ItemCount * BINGO_REQ_ITEM_SIZE || ItemCount > EVENT_BINGO_MAX_REWARDS) {
        BINGO_REFUSE(BINGO_RESULT_SLOT_COUNT);
    }

    EventBingoState State;
    if (!EventBingoLoadState(Client->CharacterDatabaseID, Period, &State)) {
        BINGO_REFUSE(BINGO_RESULT_USERSTATE);
    }
    Board = State.Board; /* quadro em uso (muda com "Mudar cartela") */

    for (UInt16 Index = 0; Index < CellCount; Index++) {
        UInt32 Cell = BingoRead32(Raw + BINGO_REQ_CELLS + 4 * Index);
        if (Cell >= EVENT_BINGO_CELLS || !(State.Completed & (1u << Cell)) || (State.ClaimedCells & (1u << Cell)) || (Cells & (1u << Cell))) {
            BINGO_REFUSE(BINGO_RESULT_USERSTATE);
        }
        Cells |= 1u << Cell;
    }
    for (UInt16 Index = 0; Index < LineCount; Index++) {
        /* O cliente manda o numero da linha somado a 25 (25..37) */
        UInt32 Value = BingoRead32(Raw + BINGO_REQ_LINES + 4 * Index);
        UInt32 Line = Value >= EVENT_BINGO_CELLS ? Value - EVENT_BINGO_CELLS : EVENT_BINGO_LINES;
        UInt32 Mask = EventBingoLineMask((Int32)Line);
        /* A linha vale quando todas as casas dela estao concluidas (resgatadas antes ou agora) */
        if (!Mask || (State.ClaimedLines & (1u << Line)) || (Lines & (1u << Line)) ||
            (Mask & (State.Completed | Cells)) != Mask) {
            BINGO_REFUSE(BINGO_RESULT_LINE);
        }
        Lines |= 1u << Line;
    }

    EventBingoReward Rewards[EVENT_BINGO_MAX_REWARDS];
    Int32 RewardCount = EventBingoCollectRewards(Board, Cells, Lines, Rewards, EVENT_BINGO_MAX_REWARDS);
    if (RewardCount < 0 || ItemCount == 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim refused: character=%d server_items=%d client_items=%u", Client->CharacterDatabaseID, RewardCount, (unsigned)ItemCount);
        BingoDumpLists(Raw, ItemCount, Rewards, RewardCount < 0 ? 0 : RewardCount);
        BINGO_REFUSE(BINGO_RESULT_REWARD_COUNT);
    }

    /* Cada item do servidor vai para o espaco que o cliente indicou para o mesmo item. O cliente manda as opcoes sem a quantidade
     * (200108b:7d00 para 7d05 do servidor), soma itens empilhaveis na pilha que ja mostra no espaco e pode juntar itens iguais em um
     * so espaco: por isso a comparacao ignora os bits da quantidade e um empilhavel pode reaproveitar a entrada do cliente. */
    Int32 EntryOf[EVENT_BINGO_MAX_REWARDS];
    Bool EntryUsed[EVENT_BINGO_MAX_REWARDS] = { false };
    UInt64 EntryBase[EVENT_BINGO_MAX_REWARDS] = { 0 };   /* opcoes do cliente (sem a quantidade) */
    for (Int32 Reward = 0; Reward < RewardCount; Reward++) {
        UInt64 CountMask = BingoCountMask(Runtime, Rewards[Reward].Item);
        UInt64 KeepMask = ~CountMask;
        Int32 Match = -1, Shared = -1;
        for (UInt16 Entry = 0; Entry < ItemCount && Match < 0; Entry++) {
            const UInt8* Item = Raw + BINGO_REQ_ITEMS + Entry * BINGO_REQ_ITEM_SIZE;
            UInt64 ClientOptions = BingoRead64(Item + 12);
            if (BingoRead64(Item + 4) != Rewards[Reward].Item) continue;
            if ((ClientOptions & KeepMask) != (Rewards[Reward].Options & KeepMask) && !BingoLooseCount(ClientOptions, Rewards[Reward].Options)) continue;
            if (!EntryUsed[Entry]) Match = Entry; else Shared = Entry;
        }
        if (Match < 0 && Shared >= 0) {
            /* Itens iguais que o cliente juntou num espaco so: soma quando ha quantidade (Base menor que as opcoes completas) */
            if (CountMask || BingoLooseCount(BingoRead64(Raw + BINGO_REQ_ITEMS + Shared * BINGO_REQ_ITEM_SIZE + 12), Rewards[Reward].Options)) Match = Shared;
        }
        if (Match < 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim: no client entry for server item %llx options %llx",
                (unsigned long long)Rewards[Reward].Item, (unsigned long long)Rewards[Reward].Options);
            BingoDumpLists(Raw, ItemCount, Rewards, RewardCount);
            BINGO_REFUSE(BINGO_RESULT_REWARD_COUNT);
        }
        EntryUsed[Match] = true;
        EntryOf[Reward] = Match;
        EntryBase[Match] = BingoRead64(Raw + BINGO_REQ_ITEMS + Match * BINGO_REQ_ITEM_SIZE + 12);
        UInt32 Slot = BingoRead32(Raw + BINGO_REQ_ITEMS + Match * BINGO_REQ_ITEM_SIZE);
        if (Slot >= RUNTIME_INVENTORY_TOTAL_SIZE) BINGO_REFUSE(BINGO_RESULT_SLOT);
    }
    for (UInt16 Entry = 0; Entry < ItemCount; Entry++) {
        if (!EntryUsed[Entry]) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim: client entry %u has no server item (server=%d client=%u)", (unsigned)Entry, RewardCount, (unsigned)ItemCount);
            BingoDumpLists(Raw, ItemCount, Rewards, RewardCount);
            BINGO_REFUSE(BINGO_RESULT_REWARD_COUNT);
        }
    }

    /* Entrega em memoria (espaco vazio ou soma na pilha igual); se algo falhar ou o banco recusar o resgate, o inventario volta como estava */
    static struct _RTCharacterInventoryInfo InventoryBackup;
    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
    UInt64 EntryUnits[EVENT_BINGO_MAX_REWARDS] = { 0 };
    UInt64 EntryAdd[EVENT_BINGO_MAX_REWARDS] = { 0 };    /* quantidade somada pela regra do cliente (opcoes completas - base) */
    Bool EntryLoose[EVENT_BINGO_MAX_REWARDS];
    Int32 EntryFirst[EVENT_BINGO_MAX_REWARDS];
    for (Int32 Entry = 0; Entry < EVENT_BINGO_MAX_REWARDS; Entry++) EntryLoose[Entry] = true;
    for (Int32 Entry = 0; Entry < EVENT_BINGO_MAX_REWARDS; Entry++) EntryFirst[Entry] = -1;

    for (Int32 Reward = 0; Reward < RewardCount; Reward++) {
        Int32 Entry = EntryOf[Reward];
        UInt32 SlotIndex = BingoRead32(Raw + BINGO_REQ_ITEMS + Entry * BINGO_REQ_ITEM_SIZE);
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(Rewards[Reward].Item & RUNTIME_ITEM_MASK_INDEX));
        Bool Stackable = Data && Data->MaxStackSize > 1;
        UInt64 CountMask = Stackable ? RTItemStackCountMask(Data->ItemType) : UINT64_MAX;
        UInt64 Options = RTItemNormalizeOptions(Data, Rewards[Reward].Options);
        if (Stackable && (Options & CountMask) < 1) Options = (Options & ~CountMask) | 1;
        UInt64 Units = Stackable ? (Options & CountMask) : 0;
        struct _RTItemSlot New = { 0 };
        New.SlotIndex = (UInt16)SlotIndex;
        New.Item.Serial = Rewards[Reward].Item;
        New.ItemOptions = Options;
        New.ItemDuration.Serial = Rewards[Reward].Duration > 0 ? RTItemDurationWord((Int32)Rewards[Reward].Duration, 0) : 0;

        RTItemSlotRef Existing = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
        Bool Placed = false;
        if (!Existing) {
            Placed = RTInventorySetSlot(Runtime, &Character->InventoryInfo, &New);
        } else if (Stackable) {
            UInt64 ExistingCount = Existing->ItemOptions & CountMask;
            UInt64 MaxCount = MIN((UInt64)Data->MaxStackSize, CountMask);
            Bool Same = Existing->Item.Serial == New.Item.Serial && Existing->ItemDuration.Serial == New.ItemDuration.Serial &&
                (Existing->ItemOptions & ~CountMask) == (Options & ~CountMask);
            if (Same && ExistingCount <= MaxCount && Units <= MaxCount - ExistingCount) {
                Existing->ItemOptions = (Options & ~CountMask) | (ExistingCount + Units);
                Placed = true;
            }
        }
        UInt64 Base = EntryBase[Entry];
        UInt64 Full = BingoLooseCount(Base, Options) ? Options : Rewards[Reward].Options;
        Bool Loose = BingoLooseCount(Base, Full);
        UInt64 Add = Loose ? Full - Base : 0;
        if (!Placed && Existing && Add > 0 && Existing->Item.Serial == New.Item.Serial && Existing->ItemDuration.Serial == New.ItemDuration.Serial &&
            Existing->ItemOptions >= Base && ((Existing->ItemOptions - Base) & Base) == 0) {
            /* Regra do cliente: a pilha do espaco escolhido e do mesmo item; soma a quantidade sem passar do que cabe nos bits livres */
            UInt64 Total = (Existing->ItemOptions - Base) + Add;
            if ((Total & Base) == 0 && Total <= 0xFFFFF) {
                Existing->ItemOptions = Base | Total;
                Placed = true;
            }
        }
        if (!Placed) {
            if (Existing) {
                LogMessageFormat(LOG_LEVEL_CONNECTION,
                    "EVENT_BINGO claim: slot %u has item %llx options %llx duration %x; reward serial %llx options %llx duration %x stackable=%d count_mask=%llx max_stack=%d units=%llu",
                    (unsigned)SlotIndex, (unsigned long long)Existing->Item.Serial, (unsigned long long)Existing->ItemOptions, (unsigned)Existing->ItemDuration.Serial,
                    (unsigned long long)New.Item.Serial, (unsigned long long)Options, (unsigned)New.ItemDuration.Serial,
                    Stackable ? 1 : 0, (unsigned long long)CountMask, Data ? (Int32)Data->MaxStackSize : -1, (unsigned long long)Units);
            }
            memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim: item %llx options %llx does not fit in slot %u (occupied=%d)",
                (unsigned long long)Rewards[Reward].Item, (unsigned long long)Options, (unsigned)SlotIndex, Existing ? 1 : 0);
            BINGO_REFUSE(BINGO_RESULT_SLOT);
        }
        if (EntryFirst[Entry] < 0) EntryFirst[Entry] = Reward;
        EntryUnits[Entry] += Units;
        EntryAdd[Entry] += Add;
        if (!Loose) EntryLoose[Entry] = false;
    }

    /* Resposta: um registro por entrada do cliente (u64 item, u64 opcoes com a quantidade acrescentada, u16 espaco, u32 duracao) */
    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EVENT_BINGO_ID;
    Response->Action = Action;
    Response->Result = BINGO_RESULT_OK;
    UInt8* Header = PacketAppendMemory(9);
    memcpy(Header, &Period, sizeof(Period));     /* u32 chave do periodo; u32 "Mudar cartela" usado (0x14009AED0) */
    memcpy(Header + 4, &State.CardShift, sizeof(State.CardShift));
    Header[8] = (UInt8)ItemCount;
    for (UInt16 Entry = 0; Entry < ItemCount; Entry++) {
        const EventBingoReward* First = &Rewards[EntryFirst[Entry]];
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(First->Item & RUNTIME_ITEM_MASK_INDEX));
        Bool Stackable = Data && Data->MaxStackSize > 1;
        UInt64 CountMask = Stackable ? RTItemStackCountMask(Data->ItemType) : UINT64_MAX;
        UInt64 Options = RTItemNormalizeOptions(Data, First->Options);
        if (EntryLoose[Entry]) Options = EntryBase[Entry] | EntryAdd[Entry];   /* base do cliente + quantidade acrescentada */
        else if (Stackable) Options = (Options & ~CountMask) | EntryUnits[Entry];
        UInt8* Out = PacketAppendMemory(22);
        memcpy(Out, &First->Item, 8);
        memcpy(Out + 8, &Options, 8);
        UInt16 SlotValue = (UInt16)BingoRead32(Raw + BINGO_REQ_ITEMS + Entry * BINGO_REQ_ITEM_SIZE);
        memcpy(Out + 16, &SlotValue, 2);
        UInt32 Duration = First->Duration > 0 ? RTItemDurationWord((Int32)First->Duration, 0) : 0;
        memcpy(Out + 18, &Duration, 4);
    }

    if (!EventBingoClaim(Client->CharacterDatabaseID, Period, Cells, Lines)) {
        memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup));
        BINGO_REFUSE(BINGO_RESULT_USERSTATE);
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO claim: account=%d character=%d period=%u board=%u cells=0x%x lines=0x%x items=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)Period, (unsigned)Board, (unsigned)Cells, (unsigned)Lines, RewardCount);
    SocketSend(Socket, Connection, Response);
}

/* Completar o slot selecionado (acao 11, pedido: u8 + u32 casa): o cliente mostra o custo em Gemas e, ao confirmar, manda a casa.
 * O servidor debita as Gemas da conta, grava a casa como concluida e responde result 0, u32 quadro, u32 0 (formato do receptor 0x14089FA50). */
static Void BingoCompleteCell(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, C2S_DATA_EVENT_BINGO* Packet) {
    const UInt8* Raw = (const UInt8*)Packet;
    UInt32 Action = Packet->Action;
    if (Packet->Signature.Length < 23) { BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_SLOT); return; }
    UInt32 Cell = BingoRead32(Raw + 19);
    UInt32 Period = 0, Board = 0;
    if (!EventBingoActivePeriod(&Period, &Board)) { BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_DATETIME); return; }
    EventBingoState State;
    if (Cell >= EVENT_BINGO_CELLS || !EventBingoLoadState(Client->CharacterDatabaseID, Period, &State) ||
        (State.Completed & (1u << Cell))) {
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_SLOT);
        return;
    }
    UInt64 Cost = EventBingoCompleteCost(), Balance = 0;
    if (Cost == 0 || !WalletSpendGems(Client->Account.AccountID, Cost, &Balance)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO complete refused: account=%d cell=%u cost=%llu (not enough gems)",
            Client->Account.AccountID, (unsigned)Cell, (unsigned long long)Cost);
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_COST);
        return;
    }
    if (!EventBingoCompleteCell(Client->CharacterDatabaseID, Period, Cell)) {
        UInt64 Back = 0;
        WalletAddGems(Client->Account.AccountID, Cost, &Back); /* devolve as Gemas se o banco recusou */
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_USERSTATE);
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO complete: account=%d character=%d period=%u board=%u cell=%u cost=%llu gems_left=%llu",
        Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)Period, (unsigned)State.Board, (unsigned)Cell,
        (unsigned long long)Cost, (unsigned long long)Balance);
    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EVENT_BINGO_ID;
    Response->Action = Action;
    Response->Result = BINGO_RESULT_OK;
    UInt8* Tail = PacketAppendMemory(8);
    memcpy(Tail, &Period, sizeof(Period));
    memcpy(Tail + 4, &State.CardShift, sizeof(State.CardShift));
    SocketSend(Socket, Connection, Response);
}

/* "Atualizar" (acao 9, linha 1 da tabela do cliente) e "Mudar cartela" (acao 10, linha 2): custo e limite do event_bingo.xml. Os dois
 * zeram casas, resgates e progresso do quadro; "Mudar cartela" tambem anda uma posicao no rodizio de quadros dos periodos. Pedido so com o
 * cabecalho; resposta: result 0, u32 chave do periodo, u32 "Mudar cartela" usado (o cliente soma o contador de "Atualizar" sozinho). */
static Void BingoResetCard(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, C2S_DATA_EVENT_BINGO* Packet, Bool ChangeCard) {
    UInt32 Action = Packet->Action;
    UInt32 Period = 0, Board = 0;
    if (!EventBingoActivePeriod(&Period, &Board)) { BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_DATETIME); return; }
    Int32 Row = ChangeCard ? 2 : 1;
    UInt64 Cost = EventBingoRowCost(Row), Balance = 0;
    UInt32 Limit = EventBingoRowLimit(Row);
    EventBingoState State;
    if (Cost == 0 || Limit == 0 || !EventBingoLoadState(Client->CharacterDatabaseID, Period, &State)) {
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_USERSTATE);
        return;
    }
    if ((ChangeCard ? State.CardShift : State.RefreshCount) >= Limit) {
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_LIMIT);
        return;
    }
    if (!WalletSpendGems(Client->Account.AccountID, Cost, &Balance)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO %s refused: account=%d cost=%llu (not enough gems)",
            ChangeCard ? "change card" : "refresh", Client->Account.AccountID, (unsigned long long)Cost);
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_COST);
        return;
    }
    EventBingoState After;
    if (!EventBingoResetCard(Client->CharacterDatabaseID, Period, ChangeCard, Limit, &After)) {
        UInt64 Back = 0;
        WalletAddGems(Client->Account.AccountID, Cost, &Back); /* devolve as Gemas se o banco recusou */
        BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_USERSTATE);
        return;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO %s: account=%d character=%d period=%u board=%u refresh=%u shift=%u cost=%llu gems_left=%llu",
        ChangeCard ? "change card" : "refresh", Client->Account.AccountID, Client->CharacterDatabaseID, (unsigned)Period, (unsigned)After.Board,
        (unsigned)After.RefreshCount, (unsigned)After.CardShift, (unsigned long long)Cost, (unsigned long long)Balance);
    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EVENT_BINGO_ID;
    Response->Action = Action;
    Response->Result = BINGO_RESULT_OK;
    UInt8* Tail = PacketAppendMemory(8);
    memcpy(Tail, &Period, sizeof(Period));
    memcpy(Tail + 4, &After.CardShift, sizeof(After.CardShift));
    SocketSend(Socket, Connection, Response);
}

/* Acao 7: o cliente pede a semana atual. Resposta (0x1408A0338): u32 chave do periodo, u32 "Mudar cartela" usado */
static Void BingoSendPeriod(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, UInt32 Action) {
    UInt32 Period = 0;
    EventBingoState State;
    if (!EventBingoActivePeriod(&Period, NULL)) { BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_DATETIME); return; }
    if (!EventBingoLoadState(Client->CharacterDatabaseID, Period, &State)) { BingoReply(Socket, Connection, EVENT_BINGO_ID, Action, BINGO_RESULT_USERSTATE); return; }
    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EVENT_BINGO_ID;
    Response->Action = Action;
    Response->Result = BINGO_RESULT_OK;
    UInt8* Tail = PacketAppendMemory(8);
    memcpy(Tail, &Period, sizeof(Period));
    memcpy(Tail + 4, &State.CardShift, sizeof(State.CardShift));
    SocketSend(Socket, Connection, Response);
}

/* Troca da Yul (evento 1966, acao 1; pedido montado em 0x1408A235C do cliente): u8 aba (18), u16 produto (19), u16 numero de precos (21),
 * u16 numero de destinos (23), depois, por preco, u16 n + n x u16 espaco de pagamento e, por fim, os u16 espacos de destino (todos com
 * o espaco do cliente menos 51). Resposta (0x1408A0F58): result (0 ok, 16 = sem o preco), u16 n e n x 22 B (u64 item, u64 opcoes, u16 espaco, u32 duracao). */
#define YUL_REQ_TAB 18
#define YUL_REQ_PRODUCT 19
#define YUL_REQ_PRICES 21
#define YUL_REQ_DESTS 23
#define YUL_REQ_LISTS 25
#define YUL_RESULT_FAIL 1
#define YUL_RESULT_PRICE 16
#define YUL_MAX_PAY_SLOTS 32
#define YUL_MAX_DEST_SLOTS 64

#define YUL_REFUSE(Result, ...) do { \
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy refused: character=%d result=%d at line %d: " __VA_ARGS__, Client->CharacterDatabaseID, (int)(Result), __LINE__); \
    BingoReply(Socket, Connection, EVENT_YUL_ID, Action, (Result)); \
    return; \
} while (0)

static Void YulBuy(SocketRef Socket, ClientContextRef Client, SocketConnectionRef Connection, RTRuntimeRef Runtime, RTCharacterRef Character,
                   C2S_DATA_EVENT_BINGO* Packet) {
    const UInt8* Raw = (const UInt8*)Packet;
    UInt32 Length = Packet->Signature.Length;
    UInt32 Action = Packet->Action;
    Char Hex[3 * 80 + 1] = { 0 };
    for (UInt32 Index = 0; Index < Length && Index < 80; Index++) snprintf(Hex + 3 * Index, 4, "%02x ", Raw[Index]);
    if (Length < YUL_REQ_LISTS) YUL_REFUSE(YUL_RESULT_FAIL, "short request length=%u hex=%s", (unsigned)Length, Hex);

    UInt32 Tab = Raw[YUL_REQ_TAB];
    UInt32 Selected = BingoRead16(Raw + YUL_REQ_PRODUCT);
    UInt32 PriceCount = BingoRead16(Raw + YUL_REQ_PRICES);
    UInt32 DestCount = BingoRead16(Raw + YUL_REQ_DESTS);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy request: character=%d length=%u tab=%u product=%u prices=%u dests=%u hex=%s",
        Client->CharacterDatabaseID, (unsigned)Length, Tab, Selected, PriceCount, DestCount, Hex);
    if (PriceCount > EVENT_YUL_MAX_PRICES || DestCount == 0 || DestCount > YUL_MAX_DEST_SLOTS) YUL_REFUSE(YUL_RESULT_FAIL, "bad counts");

    UInt16 Pay[EVENT_YUL_MAX_PRICES][YUL_MAX_PAY_SLOTS];
    UInt32 PayCount[EVENT_YUL_MAX_PRICES] = { 0 };
    UInt16 Dest[YUL_MAX_DEST_SLOTS];
    UInt32 Pos = YUL_REQ_LISTS;
    for (UInt32 Price = 0; Price < PriceCount; Price++) {
        if (Pos + 2 > Length) YUL_REFUSE(YUL_RESULT_FAIL, "price list %u cut", Price);
        UInt32 Count = BingoRead16(Raw + Pos);
        Pos += 2;
        if (Count > YUL_MAX_PAY_SLOTS || Pos + 2 * Count > Length) YUL_REFUSE(YUL_RESULT_FAIL, "price list %u size %u", Price, Count);
        for (UInt32 Index = 0; Index < Count; Index++) Pay[Price][Index] = BingoRead16(Raw + Pos + 2 * Index);
        PayCount[Price] = Count;
        Pos += 2 * Count;
    }
    if (Pos + 2 * DestCount > Length) YUL_REFUSE(YUL_RESULT_FAIL, "destination list cut");
    for (UInt32 Index = 0; Index < DestCount; Index++) Dest[Index] = BingoRead16(Raw + Pos + 2 * Index);

    if (!EventYulActive()) YUL_REFUSE(YUL_RESULT_FAIL, "event is over");
    /* O cliente manda o id do produto (conferido no jogo com os produtos 99 e 117) */
    const EventYulProduct* Product = EventYulProductById(Selected);
    if (!Product) YUL_REFUSE(YUL_RESULT_FAIL, "unknown product %u", Selected);
    if (Product->PriceCount != PriceCount) YUL_REFUSE(YUL_RESULT_FAIL, "product %u has %u prices, client sent %u", Product->Id, Product->PriceCount, PriceCount);

    /* Compra multipla: o cliente manda um espaco de destino por unidade comprada; preco e Alz valem por unidade */
    UInt32 Copies = DestCount;
    UInt64 TotalAlz = Product->Alz * Copies;
    if (TotalAlz > 0 && (UInt64)Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < TotalAlz) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: not enough Alz (%llu needed)", (unsigned long long)TotalAlz);
        BingoReply(Socket, Connection, EVENT_YUL_ID, Action, YUL_RESULT_PRICE);
        return;
    }
    static struct _RTCharacterInventoryInfo InventoryBackup;
    memcpy(&InventoryBackup, &Character->InventoryInfo, sizeof(InventoryBackup));
#define YUL_RESTORE() memcpy(&Character->InventoryInfo, &InventoryBackup, sizeof(InventoryBackup))

    /* Pagamento: os espacos listados pelo cliente precisam ter o item do preco, na quantidade exata (sem passar do que cada pilha tem) */
    for (UInt32 Price = 0; Price < PriceCount; Price++) {
        UInt64 Need = (UInt64)Product->Prices[Price].Quantity * Copies;
        UInt64 Wanted = Product->Prices[Price].Item & RUNTIME_ITEM_MASK_INDEX;
        for (UInt32 Index = 0; Index < PayCount[Price] && Need > 0; Index++) {
            UInt32 SlotIndex = Pay[Price][Index];
            RTItemSlotRef Slot = SlotIndex < RUNTIME_INVENTORY_TOTAL_SIZE ? RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex) : NULL;
            RTItemDataRef Data = Slot ? RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID) : NULL;
            /* Item de evento: varios usam o mesmo id (Guirlanda e Ornamentos) e so as opcoes, sem a quantidade, dizem qual e */
            Bool SameKind = Data && (!RTItemTypeHasEventCount(Data->ItemType) ||
                ((Slot->ItemOptions ^ Product->Prices[Price].Options) & ~RUNTIME_EVENT_ITEM_COUNT_FIELD) == 0);
            if (!SameKind || (Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX) != Wanted) {
                LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: payment slot %u holds item %llx, price item %llx",
                    SlotIndex, (unsigned long long)(Slot ? Slot->Item.Serial : 0), (unsigned long long)Product->Prices[Price].Item);
                YUL_RESTORE();
                BingoReply(Socket, Connection, EVENT_YUL_ID, Action, YUL_RESULT_PRICE);
                return;
            }
            Bool Stackable = RTItemClientMaxStackSize(Data) > 1;
            UInt64 Have = Stackable ? MAX(1, RTItemGetStackCount(Data->ItemType, Slot->ItemOptions)) : 1;
            UInt64 Take = MIN(Have, Need);
            if (Take == Have) {
                RTInventoryClearSlot(Runtime, &Character->InventoryInfo, (Int32)SlotIndex);
                memset(&Character->InventoryInfo.Slots[Character->InventoryInfo.Count], 0, sizeof(Character->InventoryInfo.Slots[0]));
            } else {
                Slot->ItemOptions = RTItemWithStackCount(Data->ItemType, Slot->ItemOptions, Have - Take);
            }
            Need -= Take;
        }
        if (Need > 0) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: price %llx x%u short by %llu", (unsigned long long)Product->Prices[Price].Item,
                (unsigned)Product->Prices[Price].Quantity, (unsigned long long)Need);
            YUL_RESTORE();
            BingoReply(Socket, Connection, EVENT_YUL_ID, Action, YUL_RESULT_PRICE);
            return;
        }
    }

    /* Entrega: uma unidade por espaco de destino; o que o servidor ve ocupado e pulado (o cliente pode ter a lista atrasada) */
    RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Runtime, (UInt32)(Product->Item & RUNTIME_ITEM_MASK_INDEX));
    if (!Data) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: unknown item %llx", (unsigned long long)Product->Item);
        YUL_RESTORE();
        BingoReply(Socket, Connection, EVENT_YUL_ID, Action, YUL_RESULT_FAIL);
        return;
    }
    Bool Stackable = Data->MaxStackSize > 1;
    UInt64 Options = RTItemNormalizeOptions(Data, Product->Options);
    if (Stackable) {
        if (RTItemGetStackCount(Data->ItemType, Options) < 1) Options = RTItemWithStackCount(Data->ItemType, Options, 1);
    }
    UInt16 Placed[YUL_MAX_DEST_SLOTS];
    UInt32 PlacedCount = 0;
    for (UInt32 Index = 0; Index < DestCount && PlacedCount < Copies; Index++) {
        UInt32 Target = Dest[Index];
        if (Target >= RUNTIME_INVENTORY_TOTAL_SIZE || RTInventoryGetSlot(Runtime, &Character->InventoryInfo, (Int32)Target)) continue;
        struct _RTItemSlot New = { 0 };
        New.SlotIndex = (UInt16)Target;
        New.Item.Serial = Product->Item;
        New.ItemOptions = Options;
        if (!RTInventorySetSlot(Runtime, &Character->InventoryInfo, &New)) continue;
        Placed[PlacedCount++] = (UInt16)Target;
    }
    if (PlacedCount < Copies) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: only %u of %u destinations usable for item %llx", PlacedCount, Copies, (unsigned long long)Product->Item);
        YUL_RESTORE();
        BingoReply(Socket, Connection, EVENT_YUL_ID, Action, YUL_RESULT_FAIL);
        return;
    }
    if (TotalAlz > 0) Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= TotalAlz;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY | RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    EventBingoCountYulBuy(Client, Copies);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_YUL buy: account=%d character=%d product=%u item=%llx options=%llx copies=%u first_slot=%u alz=%llu extra=%llx",
        Client->Account.AccountID, Client->CharacterDatabaseID, Product->Id, (unsigned long long)Product->Item, (unsigned long long)Options,
        Copies, (unsigned)Placed[0], (unsigned long long)TotalAlz, (unsigned long long)Product->Extra);

    S2C_DATA_EVENT_BINGO* Response = PacketInit(S2C_DATA_EVENT_BINGO);
    Response->Command = S2C_EVENT_BINGO;
    Response->EventID = EVENT_YUL_ID;
    Response->Action = Action;
    Response->Result = BINGO_RESULT_OK;
    UInt8* Out = PacketAppendMemory(2 + 22 * PlacedCount);
    UInt16 CountValue = (UInt16)PlacedCount;
    memcpy(Out, &CountValue, 2);
    for (UInt32 Index = 0; Index < PlacedCount; Index++) {
        UInt8* Record = Out + 2 + 22 * Index;
        memcpy(Record, &Product->Item, 8);
        memcpy(Record + 8, &Options, 8);
        memcpy(Record + 16, &Placed[Index], 2);
        memset(Record + 18, 0, 4);
    }
    SocketSend(Socket, Connection, Response);
#undef YUL_RESTORE
}

CLIENT_PROCEDURE_BINDING(EVENT_BINGO) {
    if (!Character || !Client) return SocketDisconnect(Socket, Connection);

    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_BINGO: account=%d character=%d event=%u action=%u length=%u enabled=%d",
        Client->Account.AccountID, Client->CharacterDatabaseID, Packet->EventID, Packet->Action,
        (unsigned)Packet->Signature.Length, (Int32)EventBingoEnabled());
    if (EventBingoEnabled() && Packet->EventID == EVENT_BINGO_ID && Packet->Action >= BINGO_ACTION_PERIOD && Packet->Action <= BINGO_ACTION_COMPLETE) {
        /* As acoes leem e mudam o estado no banco: o progresso da memoria vai antes, e a memoria e lida de novo depois */
        if (!EventBingoSaveProgress(Server, Client)) {
            BingoReply(Socket, Connection, EVENT_BINGO_ID, Packet->Action, BINGO_RESULT_USERSTATE);
            return;
        }
        switch (Packet->Action) {
            case BINGO_ACTION_PERIOD: BingoSendPeriod(Socket, Client, Connection, Packet->Action); break;
            case BINGO_ACTION_CLAIM: BingoClaim(Server, Socket, Client, Connection, Runtime, Character, Packet); break;
            case BINGO_ACTION_COMPLETE: BingoCompleteCell(Socket, Client, Connection, Packet); break;
            case BINGO_ACTION_REFRESH: BingoResetCard(Socket, Client, Connection, Packet, false); break;
            case BINGO_ACTION_CHANGE: BingoResetCard(Socket, Client, Connection, Packet, true); break;
        }
        EventBingoReloadProgress(Client);
        return;
    }
    if (EventBingoEnabled() && Packet->EventID == EVENT_YUL_ID && Packet->Action == 1) {
        YulBuy(Socket, Client, Connection, Runtime, Character, Packet);
        return;
    }
    /* Evento ou acao desconhecidos: "Evento invalido" tira o cliente da espera */
    BingoReply(Socket, Connection, Packet->EventID, Packet->Action, BINGO_RESULT_INVALID_EVENT);
}
