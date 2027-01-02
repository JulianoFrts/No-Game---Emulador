#include "NationWar.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "GMCommands.h"
#include "ItemLotto.h"
#include "CoreLib/Util.h"
#include "RuntimeLib/Item.h"
#include "RuntimeLib/PremiumBonus.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Missao de Guerra: lista de membros, pontos pessoais, abates, mortes e ranking.
 *
 * Cada jogador ve so os da propria nacao (o cliente ignora os outros). S2C 604 poe, atualiza ou tira um jogador, 607 muda o grupo e 623
 * manda os pontos. O total e a posicao quem calcula e o cliente.
 * Os pontos ficam guardados pelo personagem ate a proxima guerra: a ida do lobby para o campo troca de conexao.
 *
 * Ataque: 23% do dano em Barreira, Guardiao, Insignia, portao e torre (NPC_Damage_Score 23 do War_Default), mais um bonus por destruir ou
 * capturar. Defesa: 1400% do dano recebido (Score_Defense). Os arquivos nao dizem a unidade dos dois. Criacao: por torre, Guardiao e
 * Barreira feitos (valores do servidor em NationWar.h). Cura: a vida devolvida por tecnicas, a si ou a aliados, com o mesmo peso da
 * defesa (o peso oficial nao esta nos arquivos). */

#define WAR_ROSTER_MAX 512
#define WAR_SCORE_NPC_DAMAGE_PERCENT 23
#define WAR_SCORE_DEFENSE_PERCENT 1400
#define WAR_SCORE_HEAL_PERCENT 1400
#define WAR_SCORE_MAX_TOTAL 2000000000LL /* o cliente soma em Int32 */

/* Premios (regras do servidor). Vencedor com mais de 100 pontos: o que gastou na guerra + 1 milhao + a parte dele nas taxas do inimigo.
 * Tkt: 1 a cada 500 pontos, acima de 500. Quem perde so recebe WEXP. */
#define WAR_REWARD_ALZ_MIN_POINTS 100
/* Recompensa de Ranking: War_Default [Reward_Multiple] Reward_Winner_Ranker 27 (% do Alz gasto na guerra) para a melhor metade dos
 * vencedores (Reward_Winner_Ranker_Percentage 50). O arquivo nao diz como dividir: aqui e pela proporcao dos pontos. Os 9% dos
 * melhores da nacao derrotada ficam de fora: regra do servidor, quem perde so recebe WEXP. */
#define WAR_REWARD_RANKING_PERCENT 27
#define WAR_REWARD_RANKING_TOP_PERCENT 50
#define WAR_REWARD_ALZ 1000000LL
#define WAR_REWARD_TICKET 33554961 /* Tkt Troca Medalha de Merito: empilha ate 999, opcoes = quantidade */
#define WAR_REWARD_POINTS_PER_TICKET 500
#define WAR_REWARD_MAX_TICKETS 15
#define WAR_REWARD_WEXP_PER_POINT 1
#define WAR_REWARD_MAX_WEXP 99999999999ULL
/* AXP: 100.000 por ponto a partir do nivel 120 (help_id 172 do cliente), ate o maximo da tabela oficial do EP36 (War.scp [ScoreBonus_AXP]).
 * So para os vencedores, como os outros premios (regra do servidor). */
#define WAR_REWARD_AXP_PER_POINT 100000LL
#define WAR_REWARD_MAX_AXP 100000000LL
#define WAR_REWARD_CORE_CUBE 1301 /* Cubo do Nucleo, um por vencedor com mais de WAR_REWARD_ALZ_MIN_POINTS pontos (help_id 171) */

_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, EntryOrder) == 14, "S2C 604 order");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Attack) == 34, "S2C 604 attack");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Bonus) == 70, "S2C 604 bonus");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Level) == 82, "S2C 604 level");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, PartyNumber) == 98, "S2C 604 party");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, HasName) == 103, "S2C 604 has name");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, NameLength) == 115, "S2C 604 name");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_MEMBER_PARTY) == 13, "S2C 607 size");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_MEMBER_SCORE, Kills) == 50, "S2C 623 kills");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_MEMBER_SCORE) == 58, "S2C 623 size");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_REWARD, WarExp) == 31, "S2C 616 wexp");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_REWARD, Craft) == 63, "S2C 616 craft");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_REWARD, Kills) == 79, "S2C 616 kills");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_REWARD, AP) == 95, "S2C 616 ap");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_REWARD, ItemID) == 101, "S2C 616 item");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_REWARD) == 125, "S2C 616 size");

typedef struct {
    Int32 CharacterID;    /* 0 = livre */
    UInt32 Serial;        /* entidade da conexao atual; 0 = fora do canal */
    UInt32 CharacterIndex;
    UInt8 Nation;
    UInt8 WorldID;
    Int32 Level;
    Int64 Exp;
    UInt32 Style;
    UInt16 PartyNumber;
    UInt8 IsLeader;
    Char Name[17];
    Bool Seen;
    /* Ultima leitura de Character->WarCounters */
    Int64 LastDealt;
    Int64 LastTaken;
    Int64 LastCraft;
    Int64 LastBonus;
    Int32 LastDeaths;
    Int32 LastKills;
    Int64 LastHealed;
    Int64 Attack;
    Int64 Defense;
    Int64 Heal;
    Int64 Craft;
    Int32 Kills;
    Int32 Deaths;
    Int64 Expense;
    Int64 PendingAlz;     /* premio calculado, ainda nao enviado pelo correio */
    Int32 PendingTickets;
    Bool PendingCube;
    Int64 WarExp;         /* WEXP ganho nesta guerra, para o "Aumento WEXP" com Gems */
    Bool WarExpBoosted;
} WarRosterEntry;

static WarRosterEntry Roster[WAR_ROSTER_MAX];
static Int32 RosterCount = 0;

static ClientContextRef RosterClientAt(ServerContextRef Server, Int32 Index, RTCharacterRef* OutCharacter) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    *OutCharacter = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    return *OutCharacter ? Client : NULL;
}

static WarRosterEntry* RosterFind(Int32 CharacterID) {
    for (Int32 Index = 0; Index < RosterCount; Index++) if (Roster[Index].CharacterID == CharacterID) return &Roster[Index];
    return NULL;
}

static Int64 RosterPoints(Int64 Points) {
    return Points > WAR_SCORE_MAX_TOTAL / 4 ? WAR_SCORE_MAX_TOTAL / 4 : Points;
}

/* Linha do jogador e, junto, os pontos dele: o 604 nao leva abates e mortes. Present false = tirar da lista. */
static Void RosterSendRow(ServerContextRef Server, ClientContextRef Client, const WarRosterEntry* Entry, Bool Present) {
    UInt32 Participants[2];
    Int32 Vacancies[2];
    NationWarFieldFillParticipants(Server, Participants, Vacancies);
    S2C_DATA_NFY_WAR_SCORE* Row = PacketInit(S2C_DATA_NFY_WAR_SCORE);
    Row->Command = S2C_NFY_WAR_SCORE;
    memcpy(Row->Participants, Participants, sizeof(Participants));
    memcpy(Row->Vacancies, Vacancies, sizeof(Vacancies));
    Row->CharacterIndex = Entry->CharacterIndex;
    Row->PartyNumber = Entry->PartyNumber;
    Row->Nation = Entry->Nation;
    if (Present) {
        Row->HasName = 1;
        Row->EntryOrder = (Int32)(Entry - Roster) + 1;
        Row->Attack = RosterPoints(Entry->Attack);
        Row->Defense = RosterPoints(Entry->Defense);
        Row->Heal = RosterPoints(Entry->Heal);
        Row->Craft = (Int32)RosterPoints(Entry->Craft);
        Row->Level = Entry->Level;
        Row->Exp = Entry->Exp;
        Row->Style = Entry->Style;
        Row->IsLeader = Entry->IsLeader;
        Row->WorldID = Entry->WorldID;
        Row->NameLength = (UInt8)strnlen(Entry->Name, sizeof(Row->Name));
        memcpy(Row->Name, Entry->Name, Row->NameLength);
    }
    SocketSend(Server->ClientSocket, Client->Connection, Row);
}

static Void RosterSendPoints(ServerContextRef Server, ClientContextRef Client, const WarRosterEntry* Entry) {
    S2C_DATA_NFY_WAR_MEMBER_SCORE* Packet = PacketInit(S2C_DATA_NFY_WAR_MEMBER_SCORE);
    Packet->Command = S2C_NFY_WAR_MEMBER_SCORE;
    Packet->CharacterIndex = Entry->CharacterIndex;
    Packet->Attack = RosterPoints(Entry->Attack);
    Packet->Defense = RosterPoints(Entry->Defense);
    Packet->Heal = RosterPoints(Entry->Heal);
    Packet->Craft = (Int32)RosterPoints(Entry->Craft);
    Packet->Deaths = Entry->Deaths;
    Packet->Kills = Entry->Kills;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void RosterSendParty(ServerContextRef Server, ClientContextRef Client, const WarRosterEntry* Entry) {
    S2C_DATA_NFY_WAR_MEMBER_PARTY* Packet = PacketInit(S2C_DATA_NFY_WAR_MEMBER_PARTY);
    Packet->Command = S2C_NFY_WAR_MEMBER_PARTY;
    Packet->CharacterIndex = Entry->CharacterIndex;
    Packet->PartyNumber = Entry->PartyNumber;
    Packet->IsLeader = Entry->IsLeader;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

enum { ROSTER_ROW, ROSTER_REMOVE, ROSTER_POINTS, ROSTER_PARTY };

static Void RosterBroadcast(ServerContextRef Server, const WarRosterEntry* Entry, Int32 Kind) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = RosterClientAt(Server, Index, &Character);
        if (!Client || Character->Nation != Entry->Nation) continue;
        if (Kind == ROSTER_PARTY) RosterSendParty(Server, Client, Entry);
        else if (Kind != ROSTER_POINTS) RosterSendRow(Server, Client, Entry, Kind == ROSTER_ROW);
        if (Kind == ROSTER_ROW || Kind == ROSTER_POINTS) RosterSendPoints(Server, Client, Entry);
    }
}

Void NationWarRosterSendAll(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Server->Runtime || !Server->ClientSocket || !Client || !Client->Connection) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character) return;
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        const WarRosterEntry* Entry = &Roster[Index];
        if (!Entry->Serial || Entry->Nation != Character->Nation) continue;
        RosterSendRow(Server, Client, Entry, true);
        RosterSendPoints(Server, Client, Entry);
    }
}

static Void RosterReadCounters(WarRosterEntry* Entry, RTCharacterRef Character) {
    Entry->LastDealt = Character->WarCounters.DamageDealt;
    Entry->LastTaken = Character->WarCounters.DamageTaken;
    Entry->LastCraft = Character->WarCounters.Craft;
    Entry->LastBonus = Character->WarCounters.AttackBonus;
    Entry->LastDeaths = Character->WarCounters.Deaths;
    Entry->LastKills = Character->WarCounters.Kills;
    Entry->LastHealed = Character->WarCounters.Healed;
}

/* Soma o que mudou desde a ultima leitura. MobHpPercent muda a vida dos monstros, entao o dano volta para a escala oficial. */
static Bool RosterAddPoints(ServerContextRef Server, WarRosterEntry* Entry, RTCharacterRef Character) {
    Int64 HPPercent = Server->Config->NationWar.MobHpPercent;
    if (HPPercent < 1) HPPercent = 1;
    if (HPPercent > 1000) HPPercent = 1000;
    Int64 Dealt = Character->WarCounters.DamageDealt - Entry->LastDealt;
    Int64 Taken = Character->WarCounters.DamageTaken - Entry->LastTaken;
    Int64 Craft = Character->WarCounters.Craft - Entry->LastCraft;
    Int64 Bonus = Character->WarCounters.AttackBonus - Entry->LastBonus;
    Int32 Deaths = Character->WarCounters.Deaths - Entry->LastDeaths;
    Int32 Kills = Character->WarCounters.Kills - Entry->LastKills;
    Int64 Healed = Character->WarCounters.Healed - Entry->LastHealed;
    RosterReadCounters(Entry, Character);
    if (Dealt <= 0 && Taken <= 0 && Craft <= 0 && Bonus <= 0 && Deaths <= 0 && Kills <= 0 && Healed <= 0) return false;
    Entry->Heal += Healed * WAR_SCORE_HEAL_PERCENT / 100;
    Entry->Attack += Dealt * WAR_SCORE_NPC_DAMAGE_PERCENT / HPPercent + Bonus;
    Entry->Defense += Taken * WAR_SCORE_DEFENSE_PERCENT / 100;
    Entry->Craft += Craft;
    Entry->Deaths += Deaths;
    Entry->Kills += Kills;
    return true;
}

Void NationWarRosterAward(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 Points, Bool Craft, const Char* Action) {
    if (!Client || !Character || Points <= 0) return;
    if (Craft) Character->WarCounters.Craft += (Int64)Points * WAR_SCORE_DIVISOR;
    else Character->WarCounters.AttackBonus += (Int64)Points * WAR_SCORE_DIVISOR;
    (Void)Server;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR score: character=%d points=%d craft=%d action=\"%s\"", Client->CharacterDatabaseID, Points,
        (Int32)Craft, Action);
}

Void NationWarRosterReset(Void) {
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        WarRosterEntry* Entry = &Roster[Index];
        Entry->Attack = Entry->Defense = Entry->Heal = Entry->Craft = 0;
        Entry->Kills = Entry->Deaths = 0;
        Entry->Expense = 0;
        Entry->WarExp = 0;
        Entry->WarExpBoosted = false;
        Entry->Serial = 0; /* a proxima volta manda a lista de novo, zerada */
    }
}

static Void RosterUpdatePlayer(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    WarRosterEntry* Entry = RosterFind(Client->CharacterDatabaseID);
    if (!Entry) {
        if (RosterCount >= WAR_ROSTER_MAX) return;
        Entry = &Roster[RosterCount++];
        memset(Entry, 0, sizeof(*Entry));
        Entry->CharacterID = Client->CharacterDatabaseID;
    }
    Entry->Seen = true;

    UInt16 PartyNumber = (UInt16)Client->PartyID;
    if (Client->PartyID && !PartyNumber) PartyNumber = UINT16_MAX; /* 0 quer dizer sem grupo */
    UInt8 IsLeader = Client->PartyID && Client->PartyLeaderIndex == Client->CharacterIndex ? 1 : 0;
    UInt8 WorldID = (UInt8)Character->Info.Position.WorldID;
    Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    UInt32 Style = SwapUInt32(Character->Info.Style.RawValue);

    Bool Entered = Entry->Serial != Client->CharacterEntity.Serial;
    if (Entered && Entry->Serial) RosterBroadcast(Server, Entry, ROSTER_REMOVE); /* voltou com outro indice */
    Bool RowChanged = Entered || Entry->WorldID != WorldID || Entry->Level != Level || Entry->Style != Style;
    Bool PartyChanged = !Entered && (Entry->PartyNumber != PartyNumber || Entry->IsLeader != IsLeader);

    Entry->CharacterIndex = (UInt32)Client->CharacterIndex;
    Entry->Nation = Character->Nation;
    Entry->WorldID = WorldID;
    Entry->Level = Level;
    Entry->Exp = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Exp;
    Entry->Style = Style;
    Entry->PartyNumber = PartyNumber;
    Entry->IsLeader = IsLeader;
    if (Entered) {
        Entry->Serial = Client->CharacterEntity.Serial;
        memset(Entry->Name, 0, sizeof(Entry->Name));
        memcpy(Entry->Name, Client->CharacterName, strnlen(Client->CharacterName, sizeof(Entry->Name) - 1));
        RosterReadCounters(Entry, Character);
    }

    Bool Scored = false;
    if (NationWarFieldIsActive() && Character->Info.Position.WorldID == Server->Config->NationWar.EntryWorldID) {
        Scored = RosterAddPoints(Server, Entry, Character);
    } else {
        RosterReadCounters(Entry, Character); /* fora da guerra nao conta */
    }

    /* O grupo muda antes da linha: com o jogador ainda no grupo antigo, a linha criaria um repetido no novo */
    if (PartyChanged) RosterBroadcast(Server, Entry, ROSTER_PARTY);
    if (RowChanged) RosterBroadcast(Server, Entry, ROSTER_ROW);
    else if (Scored) RosterBroadcast(Server, Entry, ROSTER_POINTS);
    if (Entered) NationWarRosterSendAll(Server, Client);
}

Void NationWarRosterUpdate(ServerContextRef Server) {
    if (!Server || !Server->Runtime || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < RosterCount; Index++) Roster[Index].Seen = false;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = RosterClientAt(Server, Index, &Character);
        if (Client && (Character->Nation == 1 || Character->Nation == 2)) RosterUpdatePlayer(Server, Client, Character);
    }
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        WarRosterEntry* Entry = &Roster[Index];
        if (Entry->Seen || !Entry->Serial) continue;
        RosterBroadcast(Server, Entry, ROSTER_REMOVE);
        Entry->Serial = 0;
    }
}

Void NationWarRosterAddExpense(Int32 CharacterID, Int64 Amount) {
    WarRosterEntry* Entry = RosterFind(CharacterID);
    if (Entry && Amount > 0) Entry->Expense += Amount;
}

Int64 NationWarRosterNationExpense(UInt8 Nation) {
    Int64 Total = 0;
    for (Int32 Index = 0; Index < RosterCount; Index++) if (Roster[Index].Nation == Nation) Total += Roster[Index].Expense;
    return Total;
}

/* Pontuacao Pessoal como o cliente mostra (sub_1405FE0C8) */
static Int32 RosterTotalPoints(const WarRosterEntry* Entry) {
    return (Int32)((RosterPoints(Entry->Attack) + RosterPoints(Entry->Defense) + RosterPoints(Entry->Heal) + RosterPoints(Entry->Craft)) /
        WAR_SCORE_DIVISOR);
}

/* O Cubo do Nucleo existe e abre neste servidor? Sem tabela de sorteio ele ficaria preso no inventario: nao manda. */
static Bool RosterCubeOpens(RTRuntimeRef Runtime) {
    Int32 Pools[ITEM_LOTTO_MAX_DRAWS], Seed = (Int32)GetTimestamp();
    const Int32 Count = ItemLottoPools(RTRuntimeGetItemDataByIndex(Runtime, WAR_REWARD_CORE_CUBE), Pools, ITEM_LOTTO_MAX_DRAWS);
    for (Int32 Index = 0; Index < Count; Index++) {
        struct _RTItemSlot Drawn;
        if (!ItemLottoDraw(Runtime, Pools[Index], &Seed, &Drawn)) return false;
    }
    return Count > 0;
}

static Int64 RosterWarAbilityExp(RTCharacterRef Character, Int32 Points) {
    if (Points <= 0 || Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < RUNTIME_CHARACTER_AXP_MIN_LEVEL) return 0;
    const Int64 Axp = Points * WAR_REWARD_AXP_PER_POINT;
    return Axp > WAR_REWARD_MAX_AXP ? WAR_REWARD_MAX_AXP : Axp;
}

static Int64 RosterWarExp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 Points) {
    Timestamp Now = GetTimestamp();
    UInt32 Bonus = (Character->PremiumExpiredAt > Now ? Character->PremiumWarExpPercent : 0) +
        RTCharacterGetBlessingBeadBonus(Character, BLESSING_BEAD_EFFECT_WAR_EXP, Now) +
        (UInt32)MAX(0, Runtime->Config.EventWarExpPercent);
    UInt64 Current = Character->Info.Honor.Exp;
    if (Points <= 0 || Current >= WAR_REWARD_MAX_WEXP) return 0;
    return (Int64)PremiumBonusApply((UInt64)Points * WAR_REWARD_WEXP_PER_POINT, Bonus, Now, Now, WAR_REWARD_MAX_WEXP - Current);
}

Int64 NationWarRosterBoostAmount(Int32 CharacterID, RTCharacterRef Character, Int32 Percent) {
    const WarRosterEntry* Entry = RosterFind(CharacterID);
    if (!Entry || !Character || Entry->WarExp <= 0 || Percent <= 0) return 0;
    if (Entry->WarExpBoosted) return -1;
    UInt64 Current = Character->Info.Honor.Exp;
    if (Current >= WAR_REWARD_MAX_WEXP) return 0;
    return MIN(Entry->WarExp * Percent / 100, (Int64)(WAR_REWARD_MAX_WEXP - Current));
}

Void NationWarRosterBoostApply(Int32 CharacterID, RTCharacterRef Character, Int64 Amount) {
    WarRosterEntry* Entry = RosterFind(CharacterID);
    if (!Entry || !Character || Amount <= 0) return;
    Entry->WarExpBoosted = true;
    Character->Info.Honor.Exp += (UInt64)Amount;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
}

/* Uma carta por jogador: o Alz, a pilha de Tkt e o Cubo do Nucleo. So sai da conta o que o banco gravou: chamar de novo tenta quem faltou, sem repetir, e quem
 * ja saiu do jogo tambem recebe. */
Void NationWarRosterMailRewards(ServerContextRef Server) {
    if (!Server || !Server->OnSendSystemMail) return;
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        WarRosterEntry* Entry = &Roster[Index];
        if (Entry->PendingAlz <= 0 && Entry->PendingTickets <= 0 && !Entry->PendingCube) continue;
        struct _RTItemSlot Items[2];
        Int32 ItemCount = 0;
        memset(Items, 0, sizeof(Items));
        if (Entry->PendingTickets > 0) {
            Items[ItemCount].Item.Serial = WAR_REWARD_TICKET;
            Items[ItemCount].ItemOptions = (UInt64)Entry->PendingTickets; /* quantidade da pilha */
            Items[ItemCount++].ItemDuration.Serial = RTItemDurationWord(31, 0);
        }
        if (Entry->PendingCube) {
            RTItemDataRef Cube = RTRuntimeGetItemDataByIndex(Server->Runtime, WAR_REWARD_CORE_CUBE);
            Items[ItemCount].Item.Serial = WAR_REWARD_CORE_CUBE;
            Items[ItemCount].ItemOptions = Cube && Cube->MaxStackSize > 1 ? 1 : 0;
            Items[ItemCount++].ItemDuration.Serial = RTItemDurationWord(31, 0);
        }
        /* So ASCII: o banco recusa Windows-1252 */
        Bool Sent = Server->OnSendSystemMail(MAIL_KIND_NATION_WAR, "Sistema", Entry->Name, "Missao de Guerra", "Premio pela vitoria na Missao de Guerra.",
            (UInt64)Entry->PendingAlz, Items, ItemCount);
        LogMessageFormat(Sent ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "NATION_WAR reward mail: character=%d alz=%lld tickets=%d cube=%d sent=%d",
            Entry->CharacterID, (long long)Entry->PendingAlz, Entry->PendingTickets, (Int32)Entry->PendingCube, (Int32)Sent);
        if (!Sent) continue;
        Entry->PendingAlz = 0;
        Entry->PendingTickets = 0;
        Entry->PendingCube = false;
    }
}

static Bool RosterCanRank(const WarRosterEntry* Entry, UInt8 Winner) {
    return Winner && Entry->Nation == Winner && Entry->Serial && RosterTotalPoints(Entry) > WAR_REWARD_ALZ_MIN_POINTS;
}

/* Colocacao entre os vencedores que podem receber: 0 = primeiro. Empate: quem entrou antes. */
static Int32 RosterRank(const WarRosterEntry* Entry, UInt8 Winner) {
    Int32 Rank = 0, Points = RosterTotalPoints(Entry), Self = (Int32)(Entry - Roster);
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        if (Index == Self || !RosterCanRank(&Roster[Index], Winner)) continue;
        Int32 Other = RosterTotalPoints(&Roster[Index]);
        if (Other > Points || (Other == Points && Index < Self)) Rank++;
    }
    return Rank;
}

Void NationWarRosterReward(ServerContextRef Server, UInt8 Winner, Int64 EntryFee) {
    if (!Server || !Server->Runtime || !Server->ClientSocket) return;
    /* Bonus: as taxas de quem entrou pela nacao derrotada, divididas pelos vencedores que ficaram ate o fim */
    Int64 Losers = 0, Winners = 0;
    for (Int32 Index = 0; Winner && Index < RosterCount; Index++) {
        if (Roster[Index].Nation != Winner) Losers++;
        else if (Roster[Index].Serial) Winners++;
    }
    Int64 Share = Winners > 0 ? Losers * MAX(0, EntryFee) / Winners : 0;

    Int32 Ranked = 0;
    for (Int32 Index = 0; Index < RosterCount; Index++) if (RosterCanRank(&Roster[Index], Winner)) Ranked++;
    const Int32 Top = (Ranked * WAR_REWARD_RANKING_TOP_PERCENT + 99) / 100;
    Int64 TopPoints = 0;
    for (Int32 Index = 0; Index < RosterCount; Index++) {
        if (RosterCanRank(&Roster[Index], Winner) && RosterRank(&Roster[Index], Winner) < Top) TopPoints += RosterTotalPoints(&Roster[Index]);
    }
    const Bool CubeOpens = RosterCubeOpens(Server->Runtime);
    if (!CubeOpens) LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR reward: item %d has no lottery table, not sent", WAR_REWARD_CORE_CUBE);
    const Int64 RankingPool =(NationWarRosterNationExpense(1) + NationWarRosterNationExpense(2)) * WAR_REWARD_RANKING_PERCENT / 100;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = RosterClientAt(Server, Index, &Character);
        WarRosterEntry* Entry = Client ? RosterFind(Client->CharacterDatabaseID) : NULL;
        if (!Entry || Entry->Serial != Client->CharacterEntity.Serial) continue;

        Int32 Points = RosterTotalPoints(Entry);
        Bool Won = Winner && Entry->Nation == Winner;
        Int64 WarExp = RosterWarExp(Server->Runtime, Character, Points);
        Character->Info.Honor.Exp += (UInt64)WarExp;
        Entry->WarExp = WarExp;
        Entry->WarExpBoosted = false;

        Int64 Refund = 0, Bonus = 0;
        if (Won && Points > WAR_REWARD_ALZ_MIN_POINTS) {
            Refund = Entry->Expense + WAR_REWARD_ALZ;
            Bonus = Share;
        }
        Int32 Rank = RosterCanRank(Entry, Winner) ? RosterRank(Entry, Winner) : -1;
        Int64 Ranking = Rank >= 0 && Rank < Top && TopPoints > 0 ? (Int64)((double)RankingPool * Points / (double)TopPoints) : 0;
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;

        Int32 Tickets = Won && Points > WAR_REWARD_POINTS_PER_TICKET ? MIN(WAR_REWARD_MAX_TICKETS, Points / WAR_REWARD_POINTS_PER_TICKET) : 0;
        Entry->PendingAlz = Refund + Bonus + Ranking;
        Entry->PendingTickets = Tickets;
        Entry->PendingCube = CubeOpens && Won && Points > WAR_REWARD_ALZ_MIN_POINTS;
        /* Antes do S2C 616: o cliente mostra a diferenca entre o AXP que ele tem e o do pacote */
        const Int64 AbilityExp = Won ? RosterWarAbilityExp(Character, Points) : 0;
        if (AbilityExp > 0) RTCharacterAddAbilityExp(Server->Runtime, Character, (UInt32)AbilityExp);

        S2C_DATA_NFY_WAR_EXPENSE* Expense = PacketInit(S2C_DATA_NFY_WAR_EXPENSE);
        Expense->Command = S2C_NFY_WAR_EXPENSE;
        Expense->Expense = Entry->Expense;
        SocketSend(Server->ClientSocket, Client->Connection, Expense);

        S2C_DATA_NFY_WAR_REWARD* Packet = PacketInit(S2C_DATA_NFY_WAR_REWARD);
        Packet->Command = S2C_NFY_WAR_REWARD;
        Packet->RankingAlz = Ranking;
        Packet->VictoryAlz = Refund + Bonus;
        Packet->WarExp = WarExp;
        Packet->Attack = RosterPoints(Entry->Attack);
        Packet->Defense = RosterPoints(Entry->Defense);
        Packet->Heal = RosterPoints(Entry->Heal);
        Packet->Craft = (UInt32)RosterPoints(Entry->Craft);
        Packet->Kills = Entry->Kills;
        Packet->Deaths = Entry->Deaths;
        Packet->AP = Character->Info.Ability.Point;
        Packet->AXP = Character->Info.Ability.Exp;
        if (Tickets > 0) {
            Packet->ItemID = WAR_REWARD_TICKET;
            Packet->ItemOptions = (UInt64)Tickets;
        }
        Packet->MedalScore = Character->HonorMedalInfo.Score;
        SocketSend(Server->ClientSocket, Client->Connection, Packet);

        LogMessageFormat(LOG_LEVEL_CONNECTION,
            "NATION_WAR reward: character=%d nation=%u won=%d points=%d expense=%lld refund=%lld bonus=%lld rank=%d ranking=%lld wexp=%lld tickets=%d axp=%lld cube=%d heal=%lld",
            Entry->CharacterID, (UInt32)Entry->Nation, (Int32)Won, Points, (long long)Entry->Expense, (long long)Refund, (long long)Bonus,
            Rank + 1, (long long)Ranking, (long long)WarExp, Tickets, (long long)AbilityExp, (Int32)Entry->PendingCube, (long long)Entry->Heal);
    }
}

/* Fim da guerra: esquece todos (a posicao na lista e a ordem de entrada) */
Void NationWarRosterClear(Void) {
    memset(Roster, 0, sizeof(Roster));
    RosterCount = 0;
}
