#include "GMCharacter.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "GMCommands.h"
#include "Notification.h"
#include "Server.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define GM_CHARACTER_MAX_WORDS 3
#define GM_CHARACTER_MAX_GEMS INT32_MAX /* o cliente mostra as Gems em um Int32 */
#define GM_CHARACTER_MAX_HONOR 99999999999ULL
#define GM_CHARACTER_MAX_WEXP 99999999999ULL
#define GM_CHARACTER_MAX_DP 10000 /* o mesmo teto dos calaboucos (OnDungeon.c) */
#define GM_CHARACTER_MAX_STAT 9999
#define GM_CHARACTER_STAT_PER_LEVEL 5   /* como no RTCharacterAddExp */
#define GM_CHARACTER_GEM_NOTIFY_SERVICE 14 /* S2C 2569: este servico so troca o numero de Gems na tela (cliente 0x1408A7374) */

extern Bool WalletReadGems(Int32 AccountID, UInt64* Gems);
extern Bool WalletAddGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);
extern Bool WalletSpendGems(Int32 AccountID, UInt64 Amount, UInt64* Balance);

enum {
    GM_FIELD_LEVEL,
    GM_FIELD_ALZ,
    GM_FIELD_GEMS,
    GM_FIELD_STAT,
    GM_FIELD_SKILL,
    GM_FIELD_ABILITY,
    GM_FIELD_MYTH,
    GM_FIELD_HONOR,
    GM_FIELD_CLASS_RANK,
    GM_FIELD_SKILL_RANK,
    GM_FIELD_SKILL_LEVEL,
    GM_FIELD_WEXP,
    GM_FIELD_DP,
    GM_FIELD_STR,
    GM_FIELD_DEX,
    GM_FIELD_INT,
    GM_FIELD_OVERLORD,
    GM_FIELD_OVERLORD_POINT,
    GM_FIELD_COUNT
};
_Static_assert(GM_FIELD_COUNT == sizeof(((S2C_DATA_GM_PANEL_CHARACTER*)0)->Values) / sizeof(UInt64), "S2C 4004 fields");

static const struct { const Char* Name; const Char* Label; } kGMFields[GM_FIELD_COUNT] = {
    { "nivel", "Nivel" },
    { "alz", "Alz" },
    { "gems", "Gems" },
    { "atributos", "Pontos de atributo" },
    { "tecnica", "Pontos de tecnica" },
    { "ap", "AP" },
    { "miticos", "Pontos Miticos" },
    { "honra", "Honra" },
    { "classe", "Grau da classe" },
    { "grau", "Grau de tecnica" },
    { "niveltec", "Nivel de tecnica" },
    { "wexp", "WEXP" },
    { "pc", "Pontos de PC" },
    { "for", "FOR" },
    { "des", "DES" },
    { "int", "INT" },
    { "overlord", "Nivel Overlord" },
    { "ptoverlord", "Pontos de Overlord" },
};

static const Char kGMCharacterUsage[] =
    "Uso: !char ver|transcendente [jogador] | !char <nivel|alz|gems|atributos|tecnica|ap|miticos|honra|classe|grau|niveltec|wexp|pc|"
    "for|des|int|overlord|ptoverlord> <valor> [jogador]";

static Int32 GMCharacterMaxLevel(RTRuntimeRef Runtime) {
    return Runtime->LevelCount > 0 ? Runtime->Levels[Runtime->LevelCount - 1].Level : 0;
}

static Int32 GMCharacterMaxMythPoints(RTRuntimeRef Runtime) {
    RTRuntimeDataContextRef Data = Runtime->Context;
    return Data && Data->MythMaxInfoCount > 0 && Data->MythMaxInfoList[0].MaxPoint > 0 ? Data->MythMaxInfoList[0].MaxPoint : 1000;
}

static Int32 GMCharacterBattleStyle(RTCharacterRef Character) {
    return Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3);
}

/* rank.enc: mastery_levelup, 1 a 21 */
static Int32 GMCharacterMaxClassRank(RTRuntimeRef Runtime, RTCharacterRef Character) {
    Int32 Rank = 0;
    while (RTRuntimeGetBattleStyleRankData(Runtime, GMCharacterBattleStyle(Character), Rank + 1)) Rank++;
    return Rank;
}

/* rank.enc: exp_for_point, 1 a 10 (10 = Transcendente) */
static Int32 GMCharacterMaxSkillRank(RTRuntimeRef Runtime, RTCharacterRef Character) {
    Int32 Rank = 0;
    while (RTRuntimeGetBattleStyleSkillRankData(Runtime, GMCharacterBattleStyle(Character), Rank + 1)) Rank++;
    return Rank;
}

/* Ultimo nivel dentro do grau de tecnica (32 no primeiro, 540 no Transcendente); 0 = grau fora da tabela */
static Int32 GMCharacterMaxSkillLevel(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Rank) {
    if (Rank < 1 || Rank > GMCharacterMaxSkillRank(Runtime, Character)) return 0;
    return RTRuntimeDataCharacterRankUpConditionGet(Runtime->Context, Rank, GMCharacterBattleStyle(Character));
}

static UInt64 GMCharacterMaximum(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Field) {
    switch (Field) {
    case GM_FIELD_CLASS_RANK: return (UInt64)GMCharacterMaxClassRank(Runtime, Character);
    case GM_FIELD_SKILL_RANK: return (UInt64)GMCharacterMaxSkillRank(Runtime, Character);
    case GM_FIELD_SKILL_LEVEL: return (UInt64)GMCharacterMaxSkillLevel(Runtime, Character, Character->Info.Skill.Rank);
    case GM_FIELD_WEXP: return GM_CHARACTER_MAX_WEXP;
    case GM_FIELD_DP: return GM_CHARACTER_MAX_DP;
    case GM_FIELD_STR:
    case GM_FIELD_DEX:
    case GM_FIELD_INT: return GM_CHARACTER_MAX_STAT;
    case GM_FIELD_OVERLORD: return RUNTIME_CHARACTER_MAX_OVERLORD_LEVEL;
    case GM_FIELD_LEVEL: return (UInt64)GMCharacterMaxLevel(Runtime);
    case GM_FIELD_ALZ: return RUNTIME_CHARACTER_MAX_ALZ;
    case GM_FIELD_GEMS: return GM_CHARACTER_MAX_GEMS;
    case GM_FIELD_ABILITY: return RUNTIME_CHARACTER_MAX_ABILITY_POINT;
    case GM_FIELD_MYTH: return (UInt64)GMCharacterMaxMythPoints(Runtime);
    case GM_FIELD_HONOR: return GM_CHARACTER_MAX_HONOR;
    default: return UINT16_MAX;
    }
}

/* As Gems sao da conta: vale o que esta no banco, nao a copia do personagem */
static UInt64 GMCharacterValue(ClientContextRef Target, RTCharacterRef Character, Int32 Field) {
    UInt64 Gems = 0;
    switch (Field) {
    case GM_FIELD_LEVEL: return Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    case GM_FIELD_ALZ: return Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    case GM_FIELD_GEMS:
        return WalletReadGems(Target->Account.AccountID, &Gems) ? Gems : Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM];
    case GM_FIELD_STAT: return Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT];
    case GM_FIELD_SKILL: return Character->Info.Skill.Point;
    case GM_FIELD_ABILITY: return Character->Info.Ability.Point;
    case GM_FIELD_MYTH: return (UInt64)MAX(0, Character->MythInfo.Points);
    case GM_FIELD_CLASS_RANK: return Character->Info.Style.BattleRank;
    case GM_FIELD_SKILL_RANK: return Character->Info.Skill.Rank;
    case GM_FIELD_SKILL_LEVEL: return Character->Info.Skill.Level;
    case GM_FIELD_WEXP: return Character->Info.Honor.Exp;
    case GM_FIELD_DP: return (UInt64)MAX(0, Character->Info.Resource.DP);
    case GM_FIELD_STR: return Character->Info.Stat[RUNTIME_CHARACTER_STAT_STR];
    case GM_FIELD_DEX: return Character->Info.Stat[RUNTIME_CHARACTER_STAT_DEX];
    case GM_FIELD_INT: return Character->Info.Stat[RUNTIME_CHARACTER_STAT_INT];
    case GM_FIELD_OVERLORD: return Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
    case GM_FIELD_OVERLORD_POINT: return Character->OverlordData.Point;
    default: return (UInt64)MAX(0, Character->Info.Honor.Point);
    }
}

static Bool GMCharacterLog(ClientContextRef GM, ClientContextRef Target, Int32 Field, UInt64 Before, UInt64 After) {
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "GM_CHARACTER %s: gm_account=%d gm_character=%d target_account=%d target=%d value=%llu->%llu", kGMFields[Field].Name,
        GM->Account.AccountID, GM->CharacterDatabaseID, Target->Account.AccountID, Target->CharacterDatabaseID,
        (unsigned long long)Before, (unsigned long long)After);
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = ServerOptionsConnectDatabase("cabal-gm-character");
    if (!DB || PQstatus(DB) != CONNECTION_OK) return false;
    Char Account[16], Character[16], TargetAccount[16], TargetID[16], OldValue[24], NewValue[24];
    snprintf(Account, sizeof(Account), "%d", GM->Account.AccountID);
    snprintf(Character, sizeof(Character), "%d", GM->CharacterDatabaseID);
    snprintf(TargetAccount, sizeof(TargetAccount), "%d", Target->Account.AccountID);
    snprintf(TargetID, sizeof(TargetID), "%d", Target->CharacterDatabaseID);
    snprintf(OldValue, sizeof(OldValue), "%llu", (unsigned long long)Before);
    snprintf(NewValue, sizeof(NewValue), "%llu", (unsigned long long)After);
    const char* Values[] = { Account, Character, TargetAccount, TargetID, kGMFields[Field].Name, OldValue, NewValue };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO gm_character_log (gm_account_id, gm_character_id, target_account_id, target_character_id, field, value_before, "
        "value_after) VALUES ($1::int, $2::int, $3::int, $4::int, $5::text, $6::numeric, $7::numeric)",
        7, NULL, Values, NULL, NULL, 0);
    Bool Saved = PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (!Saved) LogMessageFormat(LOG_LEVEL_ERROR, "GM_CHARACTER log failed (migration 0099 required): %s", PQerrorMessage(DB));
    PQclear(Result);
    return Saved;
#else
    return true;
#endif
}

/* O que impede a mudanca, conferido antes de gravar o registro; NULL = pode */
static const Char* GMCharacterRefusal(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Field, UInt64 Before, UInt64 Value) {
    if (Before == Value) return "O valor ja e esse. Nada foi mudado.";
    if (Field == GM_FIELD_LEVEL) {
        if (Value < 1) return "O nivel comeca em 1.";
        if (RTRuntimeGetLevelByExp(Runtime, RTRuntimeGetExpByLevel(Runtime, (UInt8)(Value - 1))) != Value) return "Nivel fora da tabela de EXP.";
        if (Value < Before && Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level > 0) {
            return "Coloque antes o nivel Overlord em 0 para baixar de nivel.";
        }
    }
    if (Field == GM_FIELD_OVERLORD) {
        RTRuntimeDataContextRef Data = Runtime->Context;
        if (!Data || Data->OverlordMasteryStartCount != 1) return "Tabela de Overlord indisponivel.";
        if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Data->OverlordMasteryStartList[0].RequiredLevel) {
            return "Este personagem ainda nao tem nivel para o Overlord.";
        }
        if (Value < Before && Character->MythInfo.Level > 0) return "Personagem com Dominio Mitico nao pode baixar de Overlord.";
    }
    if (Field == GM_FIELD_OVERLORD_POINT && Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level < 1) {
        return "Este personagem ainda nao tem nivel Overlord.";
    }
    if ((Field == GM_FIELD_CLASS_RANK || Field == GM_FIELD_SKILL_RANK) && Value < 1) return "O grau comeca em 1.";
    if (Field == GM_FIELD_MYTH && Character->MythInfo.Level < 1) return "Este personagem ainda nao liberou o Dominio Mitico.";
    return NULL;
}

static Void GMCharacterSetLevel(RTRuntimeRef Runtime, RTCharacterRef Character, UInt8 Level) {
    struct _RTCharacterLevel* Basic = &Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC];
    const UInt64 TargetExp = RTRuntimeGetExpByLevel(Runtime, Level - 1);
    if (Level > Basic->Level) {
        /* O caminho normal: avisa o cliente, da os pontos de cada nivel e enche HP e MP */
        RTCharacterAddExp(Runtime, Character, TargetExp > Basic->Exp ? TargetExp - Basic->Exp : 0);
        return;
    }
    const Int32 Lost = ((Int32)Basic->Level - (Int32)Level) * GM_CHARACTER_STAT_PER_LEVEL;
    Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] = (UInt16)MAX(0, (Int32)Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] - Lost);
    Basic->Exp = TargetExp;
    Basic->Level = Level;
    RTCharacterInitializeAttributes(Runtime, Character);
}

static Void GMCharacterSetOverlord(ServerContextRef Server, ClientContextRef Target, RTCharacterRef Character, UInt8 Level) {
    RTRuntimeRef Runtime = Server->Runtime;
    struct _RTCharacterLevel* Overlord = &Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD];
    /* A linha N da tabela e o custo do nivel N ao N + 1, somado desde o comeco */
    RTDataOverlordMasteryExpRef Row = Level > 1 ? RTRuntimeDataOverlordMasteryExpGet(Runtime->Context, Level - 1) : NULL;
    const UInt64 TargetExp = Row ? Row->AccumulatedExp : 0;
    if (Level > Overlord->Level) {
        /* O caminho normal: avisa o cliente, da os pontos de cada nivel e, no 100, libera o Dominio Mitico de quem ja fez a missao */
        RTCharacterAddOverlordExp(Runtime, Character, TargetExp > Overlord->Exp ? TargetExp - Overlord->Exp : 1);
        RTCharacterInitializeAttributes(Runtime, Character);
        return;
    }
    /* Ao baixar, as maestrias voltam a zero e sobram os pontos do nivel novo */
    Overlord->Level = Level;
    Overlord->Exp = TargetExp;
    if (!RTCharacterResetOverlordMastery(Runtime, Character)) {
        memset(&Character->OverlordData, 0, sizeof(Character->OverlordData));
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_OVERLORD_LEVEL);
    S2C_DATA_OVERLORD_POINT_SET* Points = PacketInit(S2C_DATA_OVERLORD_POINT_SET);
    Points->Command = S2C_OVERLORD_POINT_SET; /* limpa as maestrias na tela e troca os pontos */
    Points->OverlordPoint = Character->OverlordData.Point;
    SocketSend(Server->ClientSocket, Target->Connection, Points);
}

/* Mexe tambem nos pontos de tecnica: cada nivel vale 1, como ao treinar (RTCharacterAddSkillExp) */
static Void GMCharacterSetSkillGrade(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Rank, Int32 Level) {
    Int32 Change = Level - (Int32)Character->Info.Skill.Level;
    for (Int32 Index = Character->Info.Skill.Rank; Index < Rank; Index++) Change += GMCharacterMaxSkillLevel(Runtime, Character, Index);
    for (Int32 Index = Rank; Index < (Int32)Character->Info.Skill.Rank; Index++) Change -= GMCharacterMaxSkillLevel(Runtime, Character, Index);
    Character->Info.Skill.Rank = (UInt8)Rank;
    Character->Info.Skill.Level = (UInt16)Level;
    Character->Info.Skill.Exp = 0;
    Character->Info.Skill.Point = (UInt16)MIN(UINT16_MAX, MAX(0, (Int32)Character->Info.Skill.Point + Change));
    RTCharacterInitializeAttributes(Runtime, Character); /* o grau soma HP e MP */
    RTRuntimeBroadcastEvent(Runtime, RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS, RTRuntimeGetWorldByCharacter(Runtime, Character),
        kEntityNull, Character->ID, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
}

static Void GMCharacterSetClassRank(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Rank) {
    const Int32 Before = Character->Info.Style.BattleRank;
    /* As tecnicas de cada grau que passou; ao baixar de grau elas ficam */
    for (Int32 Index = Before; Index < Rank; Index++) {
        RTBattleStyleRankDataRef Data = RTRuntimeGetBattleStyleRankData(Runtime, GMCharacterBattleStyle(Character), Index);
        if (Data) RTCharacterGrantRankSkills(Runtime, Character, Data);
    }
    Character->Info.Style.BattleRank = (UInt32)Rank;
    RTCharacterInitializeAttributes(Runtime, Character);
    /* O cliente soma 1 a cada S2C 276, seja qual for o grau no pacote (0x14060FEFC): so serve para subir um */
    if (Rank == Before + 1) {
        RTRuntimeBroadcastEvent(Runtime, RUNTIME_EVENT_CHARACTER_BATTLE_RANK_UP, RTRuntimeGetWorldByCharacter(Runtime, Character),
            kEntityNull, Character->ID, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
    }
}

static Bool GMCharacterApply(ServerContextRef Server, ClientContextRef Target, RTCharacterRef Character, Int32 Field, UInt64 Before, UInt64 Value) {
    RTRuntimeRef Runtime = Server->Runtime;
    switch (Field) {
    case GM_FIELD_LEVEL:
        GMCharacterSetLevel(Runtime, Character, (UInt8)Value);
        break;

    case GM_FIELD_ALZ: {
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] = Value;
        /* Com a quantia em 0 o cliente so grava o total, sem mensagem (0x1408D8DCC) */
        S2C_DATA_PARTY_ALZ_NOTIFY* Alz = PacketInit(S2C_DATA_PARTY_ALZ_NOTIFY);
        Alz->Command = S2C_PARTY_ALZ_NOTIFY;
        Alz->TotalCurrency = Value;
        Alz->Unknown1 = 1;
        SocketSend(Server->ClientSocket, Target->Connection, Alz);
        break;
    }

    case GM_FIELD_GEMS: {
        UInt64 Balance = 0;
        Bool Saved = Value > Before ? WalletAddGems(Target->Account.AccountID, Value - Before, &Balance)
            : WalletSpendGems(Target->Account.AccountID, Before - Value, &Balance);
        if (!Saved) return false;
        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_GEM] = Balance;
        S2C_DATA_PURCHASE_PREMIUM_SERVICE* Gems = PacketInit(S2C_DATA_PURCHASE_PREMIUM_SERVICE);
        Gems->Command = S2C_OVERLORD_MASTERY_RESET;
        Gems->Result = 0;
        Gems->ServiceType = GM_CHARACTER_GEM_NOTIFY_SERVICE;
        Gems->ForceGemCount = (Int32)MIN(Balance, (UInt64)INT32_MAX);
        SocketSend(Server->ClientSocket, Target->Connection, Gems);
        break;
    }

    case GM_FIELD_STAT:
        Character->Info.Stat[RUNTIME_CHARACTER_STAT_PNT] = (UInt16)Value;
        break;

    case GM_FIELD_OVERLORD:
        GMCharacterSetOverlord(Server, Target, Character, (UInt8)Value);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_OVERLORD;
        break;

    case GM_FIELD_OVERLORD_POINT:
        /* O S2C 2764 apagaria as maestrias da tela: o total novo aparece no proximo login */
        Character->OverlordData.Point = (UInt16)Value;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_OVERLORD;
        break;

    case GM_FIELD_CLASS_RANK:
        GMCharacterSetClassRank(Runtime, Character, (Int32)Value);
        break;

    case GM_FIELD_SKILL_RANK:
        GMCharacterSetSkillGrade(Runtime, Character, (Int32)Value, 0);
        break;

    case GM_FIELD_SKILL_LEVEL:
        GMCharacterSetSkillGrade(Runtime, Character, Character->Info.Skill.Rank, (Int32)Value);
        break;

    case GM_FIELD_WEXP:
        Character->Info.Honor.Exp = Value;
        break;

    case GM_FIELD_DP: {
        Character->Info.Resource.DP = (Int32)Value;
        S2C_DATA_NFY_CHANGE_DP* Points = PacketInit(S2C_DATA_NFY_CHANGE_DP);
        Points->Command = S2C_NFY_CHANGE_DP;
        Points->DP = Character->Info.Resource.DP;
        Points->DPDuration = Value > 0 ? (UInt64)GetTimestamp() + 86400ULL : 0ULL;
        SocketSend(Server->ClientSocket, Target->Connection, Points);
        break;
    }

    case GM_FIELD_STR:
    case GM_FIELD_DEX:
    case GM_FIELD_INT: {
        Int32 Stat = Field == GM_FIELD_STR ? RUNTIME_CHARACTER_STAT_STR : Field == GM_FIELD_DEX ? RUNTIME_CHARACTER_STAT_DEX : RUNTIME_CHARACTER_STAT_INT;
        Character->Info.Stat[Stat] = (UInt16)Value;
        RTCharacterInitializeAttributes(Runtime, Character);
        /* O cliente troca os tres totais e desconta a diferenca dos pontos livres dele (0x14090978C). Aqui os pontos nao mudam: a tela
           acerta no proximo login */
        S2C_DATA_ADD_CHARACTER_STATS* Stats = PacketInit(S2C_DATA_ADD_CHARACTER_STATS);
        Stats->Command = S2C_ADD_CHARACTER_STATS;
        Stats->Result = 0;
        for (Int32 Index = 0; Index < 3; Index++) Stats->Stats[Index] = Character->Info.Stat[Index];
        SocketSend(Server->ClientSocket, Target->Connection, Stats);
        break;
    }

    case GM_FIELD_SKILL:
        Character->Info.Skill.Point = (UInt16)Value;
        RTRuntimeBroadcastEvent(Runtime, RUNTIME_EVENT_CHARACTER_UPDATE_SKILL_STATUS, RTRuntimeGetWorldByCharacter(Runtime, Character),
            kEntityNull, Character->ID, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
        break;

    case GM_FIELD_ABILITY:
        Character->Info.Ability.Point = (UInt16)Value;
        ServerSendPartyExp(Server, Target, Character); /* 287 tipo 8 com os mesmos totais de EXP: so muda o AP */
        break;

    case GM_FIELD_MYTH: {
        Character->MythInfo.Points = (Int32)Value;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_MYTH;
        S2C_DATA_NFY_MYTH_POINTS* Points = PacketInit(S2C_DATA_NFY_MYTH_POINTS);
        Points->Command = S2C_NFY_MYTH_POINTS;
        Points->Points = Character->MythInfo.Points;
        SocketSend(Server->ClientSocket, Target->Connection, Points);
        break;
    }

    case GM_FIELD_HONOR: {
        RTCharacterAddHonorPoint(Runtime, Character, (Int64)Value - Character->Info.Honor.Point);
        S2C_DATA_NFY_CHARACTER_DATA* Honor = PacketInit(S2C_DATA_NFY_CHARACTER_DATA);
        Honor->Command = S2C_NFY_CHARACTER_DATA;
        Honor->Type = S2C_DATA_CHARACTER_UPDATE_TYPE_REPUTATION;
        Honor->Exp = (UInt64)Character->Info.Honor.Point;
        SocketSend(Server->ClientSocket, Target->Connection, Honor);
        break;
    }

    default:
        return false;
    }
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    return true;
}

Void GMCharacterSendInfo(ServerContextRef Server, ClientContextRef GM, ClientContextRef Target) {
    RTCharacterRef Character = Target ? RTRuntimeGetCharacter(Server->Runtime, Target->CharacterEntity) : NULL;
    UInt64 Values[GM_FIELD_COUNT] = { 0 };
    /* Le tudo antes do PacketInit: a consulta das Gems vai ao banco */
    for (Int32 Field = 0; Character && Field < GM_FIELD_COUNT; Field++) Values[Field] = GMCharacterValue(Target, Character, Field);

    S2C_DATA_GM_PANEL_CHARACTER* Info = PacketInit(S2C_DATA_GM_PANEL_CHARACTER);
    Info->Command = S2C_GM_PANEL_CHARACTER;
    Info->Found = Character != NULL;
    if (Character) {
        snprintf(Info->Name, sizeof(Info->Name), "%s", Target->CharacterName);
        Info->OverlordLevel = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_OVERLORD].Level;
        for (Int32 Field = 0; Field < GM_FIELD_COUNT; Field++) {
            Info->Values[Field] = Values[Field];
            Info->Maximums[Field] = GMCharacterMaximum(Server->Runtime, Character, Field);
        }
    }
    SocketSend(Server->ClientSocket, GM->Connection, Info);
}

static Void GMCharacterCommand(ServerContextRef Server, ClientContextRef GM, const Char* Args, UInt16 ArgsLength) {
    if (!Server || !GM || !Args) return;
    RTCharacterRef GMCharacter = RTRuntimeGetCharacter(Server->Runtime, GM->CharacterEntity);
    if (!GMCharacter || !RTCharacterIsGM(GMCharacter)) return;

    Char Buffer[96] = { 0 };
    if (ArgsLength >= sizeof(Buffer)) return GMSendErrorNotice(Server, GM, kGMCharacterUsage);
    memcpy(Buffer, Args, ArgsLength);
    Char* Words[GM_CHARACTER_MAX_WORDS] = { 0 };
    Int32 Count = 0;
    char* Cursor = NULL;
    for (Char* Word = strtok_r(Buffer, " \t", &Cursor); Word; Word = strtok_r(NULL, " \t", &Cursor)) {
        if (Count >= GM_CHARACTER_MAX_WORDS) return GMSendErrorNotice(Server, GM, kGMCharacterUsage);
        Words[Count++] = Word;
    }

    Bool Show = Count > 0 && strcasecmp(Words[0], "ver") == 0;
    Bool Transcend = Count > 0 && strcasecmp(Words[0], "transcendente") == 0;
    Int32 Fixed = Show || Transcend ? 1 : 2; /* palavras antes do nome do jogador */
    if (Count < Fixed || Count > Fixed + 1) return GMSendErrorNotice(Server, GM, kGMCharacterUsage);
    ClientContextRef Target = Count > Fixed ? GMFindLocalClientByName(Server, Words[Fixed]) : GM;
    RTCharacterRef Character = Target ? RTRuntimeGetCharacter(Server->Runtime, Target->CharacterEntity) : NULL;
    if (!Character) return GMSendErrorNotice(Server, GM, "Jogador nao encontrado online neste canal.");

    Char Text[230];
    if (Show) {
        /* Duas mensagens: tudo em uma nao cabe */
        for (Int32 First = 0; First < GM_FIELD_COUNT; First += GM_FIELD_COUNT / 2) {
            const Int32 End = First + GM_FIELD_COUNT / 2;
            Int32 Length = snprintf(Text, sizeof(Text), "%s:", Target->CharacterName);
            for (Int32 Field = First; Field < End && Length < (Int32)sizeof(Text); Field++) {
                Length += snprintf(Text + Length, sizeof(Text) - (size_t)Length, " %s %llu%s", kGMFields[Field].Name,
                    (unsigned long long)GMCharacterValue(Target, Character, Field), Field + 1 < End ? "," : "");
            }
            GMSendNotice(Server, GM, Text);
        }
        return;
    }

    if (Transcend) {
        /* Ultimo grau de tecnica, no ultimo nivel */
        const Int32 Rank = GMCharacterMaxSkillRank(Server->Runtime, Character);
        const Int32 Level = GMCharacterMaxSkillLevel(Server->Runtime, Character, Rank);
        const UInt64 RankBefore = Character->Info.Skill.Rank, LevelBefore = Character->Info.Skill.Level;
        if (Rank < 1 || Level < 1) return GMSendErrorNotice(Server, GM, "Tabela de graus de tecnica indisponivel.");
        if (RankBefore == (UInt64)Rank && LevelBefore == (UInt64)Level) {
            return GMSendErrorNotice(Server, GM, "Este personagem ja esta no Transcendente completo.");
        }
        if (!GMCharacterLog(GM, Target, GM_FIELD_SKILL_RANK, RankBefore, (UInt64)Rank) ||
            !GMCharacterLog(GM, Target, GM_FIELD_SKILL_LEVEL, LevelBefore, (UInt64)Level)) {
            return GMSendErrorNotice(Server, GM, "Nao foi possivel gravar o registro. Nada foi mudado.");
        }
        GMCharacterSetSkillGrade(Server->Runtime, Character, Rank, Level);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        snprintf(Text, sizeof(Text), "%s: Transcendente completo (grau %d, nivel %d), com %u pontos de tecnica.", Target->CharacterName,
            Rank, Level, (UInt32)Character->Info.Skill.Point);
        GMSendNotice(Server, GM, Text);
        if (GM->GMPanelReady) GMCharacterSendInfo(Server, GM, Target);
        return;
    }

    Int32 Field = 0;
    while (Field < GM_FIELD_COUNT && strcasecmp(Words[0], kGMFields[Field].Name) != 0) Field++;
    if (Field == GM_FIELD_COUNT) return GMSendErrorNotice(Server, GM, kGMCharacterUsage);

    const UInt64 Maximum = GMCharacterMaximum(Server->Runtime, Character, Field);
    char* End = NULL;
    errno = 0;
    const UInt64 Value = (UInt64)strtoull(Words[1], &End, 10);
    if (Words[1][0] < '0' || Words[1][0] > '9' || errno || *End || Value > Maximum) {
        snprintf(Text, sizeof(Text), "%s: use de 0 a %llu.", kGMFields[Field].Label, (unsigned long long)Maximum);
        return GMSendErrorNotice(Server, GM, Text);
    }

    const UInt64 Before = GMCharacterValue(Target, Character, Field);
    const Char* Refusal = GMCharacterRefusal(Server->Runtime, Character, Field, Before, Value);
    if (Refusal) return GMSendErrorNotice(Server, GM, Refusal);
    if (!GMCharacterLog(GM, Target, Field, Before, Value)) {
        return GMSendErrorNotice(Server, GM, "Nao foi possivel gravar o registro. Nada foi mudado.");
    }
    if (!GMCharacterApply(Server, Target, Character, Field, Before, Value)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "GM_CHARACTER %s not applied: target=%d", kGMFields[Field].Name, Target->CharacterDatabaseID);
        return GMSendErrorNotice(Server, GM, "A mudanca falhou no banco. O valor antigo continua.");
    }

    /* O cliente nao tem aviso para estes: so le ao entrar no canal */
    Bool NeedsRelog = Field == GM_FIELD_STAT || Field == GM_FIELD_WEXP || Field == GM_FIELD_OVERLORD_POINT || (Field == GM_FIELD_LEVEL && Value < Before) ||
        (Field == GM_FIELD_CLASS_RANK && Value != Before + 1);
    snprintf(Text, sizeof(Text), "%s de %s: %llu -> %llu.%s", kGMFields[Field].Label, Target->CharacterName, (unsigned long long)Before,
        (unsigned long long)GMCharacterValue(Target, Character, Field), NeedsRelog ? " Aparece ao trocar de canal ou entrar de novo." : "");
    GMSendNotice(Server, GM, Text);
    if (GM->GMPanelReady) GMCharacterSendInfo(Server, GM, Target);
}

Void GMCharacterRegister(ServerContextRef Server) {
    if (Server) Server->OnGMCharacterCommand = GMCharacterCommand;
}
