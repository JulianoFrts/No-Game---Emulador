#include "WarExpTrade.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "Server.h"
#include "CoreLib/Archive.h"
#include <string.h>

/*
 * Janela "Troca de WEXP". Cada unidade custa o preco do exchange_npc (pelo nivel do personagem) e da o ganho da linha do nivel, da
 * classe de honra ou do grau de tecnica atual. Sem linha na tabela nao ha troca: EXP vai ate o nivel 199 e honra ate a classe 19.
 */

#define WAR_EXP_TRADE_MAX_COUNT 50      /* limite de cada campo da janela (cliente 0x1406013B8) */
#define WAR_EXP_TRADE_DEFAULT_PRICE 100 /* nivel fora das faixas (cliente 0x14060124C) */
#define WAR_EXP_TRADE_MAX_PRICES 32
#define WAR_EXP_TRADE_MAX_KEY 256

enum {
    WAR_EXP_TRADE_EXP = 1,
    WAR_EXP_TRADE_HONOR = 2,
    WAR_EXP_TRADE_SKILL_EXP = 3,
};

typedef struct {
    Int32 Type;
    Int32 MinLevel;
    Int32 MaxLevel;
    Int32 Value;
} WarExpTradePrice;

static WarExpTradePrice TradePrices[WAR_EXP_TRADE_MAX_PRICES];
static Int32 TradePriceCount = 0;
static Int64 TradeExp[WAR_EXP_TRADE_MAX_KEY];      /* por nivel */
static Int64 TradeHonor[WAR_EXP_TRADE_MAX_KEY];    /* por classe de honra */
static Int64 TradeSkillExp[WAR_EXP_TRADE_MAX_KEY]; /* por grau de tecnica */

_Static_assert(sizeof(C2S_DATA_TRADE_WEXP) == 18, "C2S 750 size");
_Static_assert(sizeof(S2C_DATA_TRADE_WEXP) == 12, "S2C 750 size");

static Int32 TradeLoadTable(Archive* Data, Int32 Root, CString Name, CString KeyName, Int64* Table) {
    Int32 Count = 0;
    Int32 Parent = ArchiveNodeGetChildByPath(Data, Root, Name);
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(Data, Parent, "con") : NULL; Row;
        Row = ArchiveQueryNodeIteratorNext(Data, Row)) {
        Int32 Key = 0;
        Int64 Value = 0;
        if (!ParseAttributeInt32(Data, Row->Index, KeyName, &Key) || Key < 0 || Key >= WAR_EXP_TRADE_MAX_KEY ||
            !ParseAttributeInt64(Data, Row->Index, Name, &Value) || Value <= 0 || Value > INT32_MAX) continue;
        Table[Key] = Value;
        Count++;
    }
    return Count;
}

Void WarExpTradeLoadData(CString RuntimeDataPath) {
    TradePriceCount = 0;
    memset(TradeExp, 0, sizeof(TradeExp));
    memset(TradeHonor, 0, sizeof(TradeHonor));
    memset(TradeSkillExp, 0, sizeof(TradeSkillExp));

    Int32 ExpCount = 0, HonorCount = 0, SkillExpCount = 0;
    Char Path[MAX_PATH];
    PathCombine(RuntimeDataPath, "War.enc", Path);
    Archive Data;
    if (ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
        Int32 Root = ArchiveNodeGetChildByPath(&Data, -1, "cabal_war.wexp");
        if (Root >= 0) {
            ExpCount = TradeLoadTable(&Data, Root, "reward_exp", "level", TradeExp);
            HonorCount = TradeLoadTable(&Data, Root, "reward_reputation", "reputation_class", TradeHonor);
            SkillExpCount = TradeLoadTable(&Data, Root, "reward_sxp", "rank", TradeSkillExp);
            Int32 Npc = ArchiveNodeGetChildByPath(&Data, Root, "exchange_npc");
            for (ArchiveIterator* Reward = Npc >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Npc, "reward") : NULL; Reward;
                Reward = ArchiveQueryNodeIteratorNext(&Data, Reward)) {
                WarExpTradePrice Price = { 0 };
                if (!ParseAttributeInt32(&Data, Reward->Index, "type", &Price.Type)) continue;
                for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Data, Reward->Index, "con");
                    Row && TradePriceCount < WAR_EXP_TRADE_MAX_PRICES; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
                    if (!ParseAttributeInt32(&Data, Row->Index, "minlv", &Price.MinLevel) ||
                        !ParseAttributeInt32(&Data, Row->Index, "maxlv", &Price.MaxLevel) ||
                        !ParseAttributeInt32(&Data, Row->Index, "value", &Price.Value) || Price.Value <= 0) continue;
                    TradePrices[TradePriceCount++] = Price;
                }
            }
        }
    }
    ArchiveUnload(&Data);
    Bool Complete = ExpCount > 0 && HonorCount > 0 && SkillExpCount > 0 && TradePriceCount > 0;
    LogMessageFormat(Complete ? LOG_LEVEL_CONNECTION : LOG_LEVEL_WARNING, "WEXP_TRADE loaded: exp=%d honor=%d skill_exp=%d prices=%d",
        ExpCount, HonorCount, SkillExpCount, TradePriceCount);
}

static UInt64 TradePrice(Int32 Type, Int32 Level) {
    for (Int32 Index = 0; Index < TradePriceCount; Index++) {
        const WarExpTradePrice* Price = &TradePrices[Index];
        if (Price->Type == Type && Level >= Price->MinLevel && Level <= Price->MaxLevel) return (UInt64)Price->Value;
    }
    return WAR_EXP_TRADE_DEFAULT_PRICE;
}

static Int64 TradeGain(const Int64* Table, Int32 Key) {
    return Key >= 0 && Key < WAR_EXP_TRADE_MAX_KEY ? Table[Key] : 0;
}

/* Quantas unidades de EXP cabem e o total: o nivel sobe no meio da troca e muda o ganho da unidade seguinte */
static Int32 TradePlanExp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Count, UInt64* Total) {
    Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    const UInt64 Current = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Int32 Accepted = 0;
    *Total = 0;
    while (Accepted < Count) {
        Int64 Gain = TradeGain(TradeExp, Level);
        if (!Gain) break;
        *Total += (UInt64)Gain;
        Accepted++;
        Level = RTRuntimeGetLevelByExp(Runtime, Current + *Total);
    }
    return Accepted;
}

/* A honra entra na hora: o cliente soma a mesma tabela com a quantidade da resposta */
static Int32 TradeApplyHonor(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Count) {
    Int32 Accepted = 0;
    while (Accepted < Count) {
        Int64 Gain = TradeGain(TradeHonor, Character->Info.Honor.Rank);
        if (!Gain) break;
        RTCharacterAddHonorPoint(Runtime, Character, Gain);
        Accepted++;
    }
    return Accepted;
}

static Int32 TradeApplySkillExp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Count) {
    Int32 Accepted = 0;
    while (Accepted < Count) {
        Int64 Remaining = TradeGain(TradeSkillExp, Character->Info.Skill.Rank);
        Bool Gained = false;
        /* No fim de um grau o RTCharacterAddSkillExp para no limite dele e sobe o grau: o resto entra no grau novo */
        while (Remaining > 0) {
            const Int32 Rank = Character->Info.Skill.Rank;
            Int32 Received = RTCharacterAddSkillExp(Runtime, Character, (UInt32)Remaining);
            if (Received > 0) {
                Gained = true;
                Remaining -= Received;
            } else if (Character->Info.Skill.Rank == Rank) {
                break;
            }
        }
        if (!Gained) break;
        Accepted++;
    }
    return Accepted;
}

CLIENT_PROCEDURE_BINDING(TRADE_WEXP) {
    if (!Character || !Client || Packet->Signature.Length != sizeof(*Packet)) return;

    const Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    const UInt64 ExpPrice = TradePrice(WAR_EXP_TRADE_EXP, Level);
    const UInt64 HonorPrice = TradePrice(WAR_EXP_TRADE_HONOR, Level);
    const UInt64 SkillExpPrice = TradePrice(WAR_EXP_TRADE_SKILL_EXP, Level);
    const UInt64 Before = Character->Info.Honor.Exp;
    const Bool Allowed = Packet->ExpCount <= WAR_EXP_TRADE_MAX_COUNT && Packet->HonorCount <= WAR_EXP_TRADE_MAX_COUNT &&
        Packet->SkillExpCount <= WAR_EXP_TRADE_MAX_COUNT && RTCharacterIsAlive(Runtime, Character) &&
        Packet->ExpCount * ExpPrice + Packet->HonorCount * HonorPrice + Packet->SkillExpCount * SkillExpPrice <= Before;

    Int32 ExpCount = 0, HonorCount = 0, SkillExpCount = 0;
    UInt64 ExpTotal = 0;
    if (Allowed) {
        ExpCount = TradePlanExp(Runtime, Character, Packet->ExpCount, &ExpTotal);
        HonorCount = TradeApplyHonor(Runtime, Character, Packet->HonorCount);
        SkillExpCount = TradeApplySkillExp(Runtime, Character, Packet->SkillExpCount);
        Character->Info.Honor.Exp -= (UInt64)ExpCount * ExpPrice + (UInt64)HonorCount * HonorPrice + (UInt64)SkillExpCount * SkillExpPrice;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "WEXP_TRADE: character=%d npc=%u level=%d honor_rank=%d asked=%u/%u/%u accepted=%d/%d/%d wexp=%llu->%llu",
        Client->CharacterDatabaseID, (UInt32)Packet->NpcID, Level, (Int32)Character->Info.Honor.Rank, (UInt32)Packet->ExpCount,
        (UInt32)Packet->HonorCount, (UInt32)Packet->SkillExpCount, ExpCount, HonorCount, SkillExpCount, (unsigned long long)Before,
        (unsigned long long)Character->Info.Honor.Exp);

    S2C_DATA_TRADE_WEXP* Response = PacketInit(S2C_DATA_TRADE_WEXP);
    Response->Command = S2C_TRADE_WEXP;
    Response->ExpCount = (UInt16)ExpCount;
    Response->HonorCount = (UInt16)HonorCount;
    Response->SkillExpCount = (UInt16)SkillExpCount;
    SocketSend(Socket, Connection, Response);

    /* Depois da resposta: o cliente soma a EXP sozinho, e o aviso daqui leva o total (antes dela ele somaria duas vezes) */
    if (ExpTotal) RTCharacterAddExp(Runtime, Character, ExpTotal);
    if (SkillExpCount) {
        RTRuntimeBroadcastEvent(Runtime, RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS, RTRuntimeGetWorldByCharacter(Runtime, Character),
            kEntityNull, Character->ID, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
    }
}
