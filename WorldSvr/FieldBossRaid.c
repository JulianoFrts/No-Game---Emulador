#include "FieldBossRaid.h"
#include "ClientProtocol.h"
#include "GMCommands.h"
#include "CoreLib/Archive.h"
#include "Enumerations.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

_Static_assert(sizeof(S2C_DATA_NFY_FIELD_BOSS_RAID_SCORE) == 30, "S2C 2918 size");
_Static_assert(sizeof(S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY) == 26, "S2C 2920 rank entry size");
_Static_assert(sizeof(S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT) == 59, "S2C 2920 header size");
_Static_assert(sizeof(S2C_DATA_NFY_FIELD_BOSS_RAID_STATE) == 42, "S2C 2921 size");

#define FIELD_BOSS_RAID_ITEM_TOKEN 34081307ULL /* Token do Retaliador (BaseReward) */
#define FIELD_BOSS_RAID_ITEM_CORE_MEDIUM 33556513ULL
#define FIELD_BOSS_RAID_ITEM_CORE_HIGH 33556514ULL
#define FIELD_BOSS_RAID_ITEM_CORE_HIGHEST 33556515ULL
#define FIELD_BOSS_RAID_ITEM_CORE_EXTREME 33556516ULL

typedef struct {
    Int32 CharacterDatabaseID;
    UInt32 CharacterIndex;
    Char CharacterName[18];
    Int64 Score;
} FieldBossRaidParticipant;

static FieldBossRaidTime RaidTimes[FIELD_BOSS_RAID_MAX_TIMES];
static Int32 RaidTimeCount = 0;
static FieldBossRaidBoss RaidBosses[FIELD_BOSS_RAID_MAX_BOSSES];
static Int32 RaidBossCount = 0;
static Bool RaidLoaded = false;
static Bool RaidBossAlive[FIELD_BOSS_RAID_MAX_BOSSES];
static Bool RaidBossDefeated[FIELD_BOSS_RAID_MAX_BOSSES];
static UInt32 RaidState = FIELD_BOSS_RAID_NONE;
static UInt64 RaidStartTime = 0;
static UInt64 RaidSpawnTime = 0;
static UInt64 RaidEndTime = 0;
static FieldBossRaidParticipant RaidParticipants[FIELD_BOSS_RAID_MAX_BOSSES][FIELD_BOSS_RAID_MAX_PARTICIPANTS];
static Int32 RaidParticipantCounts[FIELD_BOSS_RAID_MAX_BOSSES];
/* Regra do usuario (22/11): a cada horario sai UM chefe, sorteado entre os 11, com o nome e o mapa anunciados. -1 = nenhum. */
static Int32 RaidActiveBoss = -1;

/* Nomes do cliente (cabal_msg.enc monster3420..3430 e world4..22), em cp1252 como o chat do cliente mostra */
static const Char* FieldBossRaidBossName(Int32 Species) {
    switch (Species) {
        case 3420: return "Cora\xE7\xE3o Vulc\xE2nico Margonos";
        case 3421: return "Atacante Ragno";
        case 3422: return "Chifre Mortal Urhorn";
        case 3423: return "Esp\xEDrito Errante Seth";
        case 3424: return "Marca da Destrui\xE7\xE3o Reims";
        case 3425: return "Guardi\xE3o do Altar Zaken";
        case 3426: return "Arma do Futuro Gustav-Zg";
        case 3427: return "Justiceiro das Chamas Hellrider";
        case 3428: return "Golem Arcano da Ira";
        case 3429: return "Destruidor Antigo Kelosus";
        case 3430: return "Vanguarda Antiga Kargos";
        default: return "Chefe Governante";
    }
}

static const Char* FieldBossRaidMapName(Int32 WorldID) {
    switch (WorldID) {
        case 4: return "Porto Lux";
        case 5: return "Forte Ru\xEDna";
        case 6: return "Regi\xE3o dos Lagos";
        case 7: return "Santu\xE1rio Profano";
        case 8: return "Elo Perdido";
        case 9: return "Floresta Mutante";
        case 10: return "Pontus Ferrum";
        case 11: return "Portal Infernus";
        case 12: return "Vest\xEDgio Arcano";
        case 22: return "Senillinea";
        default: return "mapa desconhecido";
    }
}

/* Cronograma deterministico (decisao do usuario, 28/11): o chefe de cada horario sai do proprio horario de inicio (epoch UTC), entao e
 * igual em todos os canais, depois de reiniciar e no cronograma S2C 2938 que o cliente mostra. */
static Int32 FieldBossRaidBossForSlot(Int64 StartUtc) {
    if (RaidBossCount <= 0) return -1;
    UInt32 Hash = (UInt32)(StartUtc / 60) * 2654435761u;
    Hash ^= Hash >> 15;
    return (Int32)(((Hash * 2246822519u) >> 8) % (UInt32)RaidBossCount);
}

static Void FieldBossRaidClearParticipants(Void) {
    memset(RaidParticipants, 0, sizeof(RaidParticipants));
    memset(RaidParticipantCounts, 0, sizeof(RaidParticipantCounts));
    memset(RaidBossDefeated, 0, sizeof(RaidBossDefeated));
}

Void FieldBossRaidResetState(Void) {
    memset(RaidTimes, 0, sizeof(RaidTimes));
    RaidTimeCount = 0;
    memset(RaidBosses, 0, sizeof(RaidBosses));
    RaidBossCount = 0;
    RaidLoaded = false;
    memset(RaidBossAlive, 0, sizeof(RaidBossAlive));
    RaidState = FIELD_BOSS_RAID_NONE;
    RaidStartTime = 0;
    RaidSpawnTime = 0;
    RaidEndTime = 0;
    RaidActiveBoss = -1;
    FieldBossRaidClearParticipants();
}

Void FieldBossRaidConfigureBossForTest(
    Int32 WorldID,
    Int32 Species,
    Int32 MobIndex,
    Int64 MinPoint,
    UInt64 StartTime,
    UInt64 SpawnTime,
    UInt64 EndTime,
    UInt32 State
) {
    if (RaidBossCount < FIELD_BOSS_RAID_MAX_BOSSES) {
        Int32 Slot = RaidBossCount++;
        RaidBosses[Slot] = (FieldBossRaidBoss){ WorldID, Species, 0, 0, MobIndex, MinPoint > 0 ? MinPoint : FIELD_BOSS_RAID_DEFAULT_MIN_POINT };
        RaidBossAlive[Slot] = (State == FIELD_BOSS_RAID_SPAWN);
        RaidBossDefeated[Slot] = false;
        RaidParticipantCounts[Slot] = 0;
        if (State == FIELD_BOSS_RAID_SPAWN || State == FIELD_BOSS_RAID_ANNOUNCE) RaidActiveBoss = Slot;
    }
    RaidLoaded = true;
    RaidStartTime = StartTime;
    RaidSpawnTime = SpawnTime;
    RaidEndTime = EndTime;
    RaidState = State;
}

static Int64 RaidTestNow = 0;

static Void FieldBossRaidAddTime(Int32 Hour, Int32 Minute, Int32 Wait, Int32 Duration);

Void FieldBossRaidConfigureTimeForTest(Int32 Hour, Int32 Minute, Int32 Wait, Int32 Duration) {
    FieldBossRaidAddTime(Hour, Minute, Wait, Duration);
}

Void FieldBossRaidSetNowForTest(Int64 Now) {
    RaidTestNow = Now;
}

static Int64 FieldBossRaidNow(Void) {
    return RaidTestNow ? RaidTestNow : (Int64)time(NULL);
}

/* Deslocamento do horario local do raid em segundos (o teste cria o Server sem Config) */
static Int64 FieldBossRaidUtcOffsetSeconds(ServerContextRef Server) {
    return Server && Server->Config ? (Int64)Server->Config->FieldBossRaid.UtcOffsetMinutes * 60 : 0;
}

/* Segunda 00:00 da semana local de Now, como epoch UTC (a mesma ReferenceTime do 2938 oficial) */
static Int64 FieldBossRaidWeekStart(Int64 Now, Int64 OffsetSeconds) {
    Int64 Local = Now + OffsetSeconds;
    Int64 Days = Local / 86400;
    if (Local % 86400 < 0) Days--;
    Int64 Weekday = ((Days + 3) % 7 + 7) % 7; /* 01/01/1970 foi quinta-feira: segunda = 0 */
    return (Days - Weekday) * 86400 - OffsetSeconds;
}

/* Indices dos horarios da agenda em ordem crescente de inicio */
static Int32 FieldBossRaidSortedTimes(Int32* Order) {
    for (Int32 Index = 0; Index < RaidTimeCount; Index++) {
        Int32 Key = RaidTimes[Index].StartHour * 60 + RaidTimes[Index].StartMinute;
        Int32 Slot = Index;
        while (Slot > 0 && RaidTimes[Order[Slot - 1]].StartHour * 60 + RaidTimes[Order[Slot - 1]].StartMinute > Key) {
            Order[Slot] = Order[Slot - 1];
            Slot--;
        }
        Order[Slot] = Index;
    }
    return RaidTimeCount;
}

/* Primeiro horario com inicio depois de Now (hoje, nesta semana ou na seguinte) e o chefe agendado para ele */
static Bool FieldBossRaidNextRaid(
    ServerContextRef Server,
    Int64 Now,
    UInt64* OutStart,
    UInt64* OutSpawn,
    UInt64* OutEnd,
    Int32* OutWorldID,
    Int32* OutSpecies
) {
    if (RaidTimeCount <= 0 || RaidBossCount <= 0) return false;
    Int32 Order[FIELD_BOSS_RAID_MAX_TIMES];
    FieldBossRaidSortedTimes(Order);
    Int64 WeekStart = FieldBossRaidWeekStart(Now, FieldBossRaidUtcOffsetSeconds(Server));
    for (Int32 Day = 0; Day < 14; Day++) {
        for (Int32 Slot = 0; Slot < RaidTimeCount; Slot++) {
            const FieldBossRaidTime* Time = &RaidTimes[Order[Slot]];
            Int64 Start = WeekStart + (Int64)Day * 86400 + Time->StartHour * 3600 + Time->StartMinute * 60;
            if (Start <= Now) continue;
            Int32 BossIndex = FieldBossRaidBossForSlot(Start);
            *OutStart = (UInt64)Start;
            *OutSpawn = (UInt64)(Start + Time->WaitSeconds);
            *OutEnd = (UInt64)(Start + Time->WaitSeconds + Time->DurationSeconds);
            *OutWorldID = RaidBosses[BossIndex].WorldID;
            *OutSpecies = RaidBosses[BossIndex].Species;
            return true;
        }
    }
    return false;
}

Int64 FieldBossRaidCalculatePoints(Int32 BattleStyleIndex, Int32 Damage) {
    if (Damage <= 0) return 0;
    /* FieldBossRaid.scp [ClassPointRate]: indices 1..9 (WA, BL, WI, FA, FS, FB, GL, FG, DM) */
    static const Int32 AttackRates[10] = { 1400, 1400, 1300, 1450, 1350, 1450, 1400, 1400, 1300, 1400 };
    static const Int32 AbDamagePoints[10] = { 1500, 1500, 1500, 1500, 1500, 1500, 1500, 15000, 15000, 1500 };
    Int32 ClassIndex = (BattleStyleIndex >= 1 && BattleStyleIndex <= 9) ? BattleStyleIndex : 1;
    return ((Int64)Damage * AttackRates[ClassIndex]) / 1000 + AbDamagePoints[ClassIndex];
}

static Void FieldBossRaidResolveRewards(
    Int32 BossSpecies,
    Int32 Rank,
    UInt64* OutBaseItemID,
    UInt64* OutBaseOptions,
    UInt64* OutRankItemID,
    UInt64* OutRankOptions
) {
    Int32 RankBucket = Rank <= 1 ? 0 : Rank == 2 ? 1 : Rank == 3 ? 2 : Rank <= 5 ? 3 : Rank <= 10 ? 4 : 5;
    static const UInt64 BaseCounts[7][6] = {
        { 5, 4, 3, 2, 1, 1 }, /* 3420, 3421 */
        { 6, 5, 4, 3, 2, 1 }, /* 3422 */
        { 7, 6, 5, 4, 3, 2 }, /* 3423, 3424 */
        { 8, 7, 6, 5, 4, 3 }, /* 3425 */
        { 9, 8, 7, 6, 5, 3 }, /* 3426, 3427 */
        { 10, 9, 8, 7, 6, 4 }, /* 3428 */
        { 12, 10, 9, 8, 7, 5 }, /* 3429, 3430 */
    };
    Int32 Tier = 0;
    if (BossSpecies == 3422) Tier = 1;
    else if (BossSpecies == 3423 || BossSpecies == 3424) Tier = 2;
    else if (BossSpecies == 3425) Tier = 3;
    else if (BossSpecies == 3426 || BossSpecies == 3427) Tier = 4;
    else if (BossSpecies == 3428) Tier = 5;
    else if (BossSpecies >= 3429) Tier = 6;

    UInt64 RankItem = FIELD_BOSS_RAID_ITEM_CORE_MEDIUM;
    if (BossSpecies >= 3429) RankItem = FIELD_BOSS_RAID_ITEM_CORE_EXTREME;
    else if (BossSpecies >= 3426) RankItem = FIELD_BOSS_RAID_ITEM_CORE_HIGHEST;
    else if (BossSpecies >= 3423) RankItem = FIELD_BOSS_RAID_ITEM_CORE_HIGH;

    static const UInt64 RankCounts[6] = { 5, 4, 3, 2, 1, 1 };
    *OutBaseItemID = FIELD_BOSS_RAID_ITEM_TOKEN;
    *OutBaseOptions = BaseCounts[Tier][RankBucket];
    *OutRankItemID = RankItem;
    *OutRankOptions = RankCounts[RankBucket];
}

static Void FieldBossRaidSendToClient(ServerContextRef Server, ClientContextRef Client, Void* Packet) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void FieldBossRaidSendStatePacket(
    ServerContextRef Server,
    ClientContextRef Client,
    UInt32 State,
    Int32 WorldID,
    Int32 BossSpecies
) {
    S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* Packet = PacketInit(S2C_DATA_NFY_FIELD_BOSS_RAID_STATE);
    Packet->Command = S2C_NFY_FIELD_BOSS_RAID_STATE;
    Packet->State = State;
    Packet->StartTime = RaidStartTime;
    Packet->SpawnTime = RaidSpawnTime;
    Packet->EndTime = RaidEndTime;
    Packet->WorldID = (UInt32)WorldID;
    Packet->BossSpecies = (UInt32)BossSpecies;
    FieldBossRaidSendToClient(Server, Client, Packet);
}

/* Sem raid ativo o oficial manda state 0 com o horario e o chefe do PROXIMO raid (captura 20261128-212240) */
static Void FieldBossRaidSendIdleState(ServerContextRef Server, ClientContextRef Client) {
    S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* Packet = PacketInit(S2C_DATA_NFY_FIELD_BOSS_RAID_STATE);
    Packet->Command = S2C_NFY_FIELD_BOSS_RAID_STATE;
    Packet->State = FIELD_BOSS_RAID_NONE;
    UInt64 Start = 0, Spawn = 0, End = 0;
    Int32 WorldID = 0, Species = 0;
    if (FieldBossRaidNextRaid(Server, FieldBossRaidNow(), &Start, &Spawn, &End, &WorldID, &Species)) {
        Packet->StartTime = Start;
        Packet->SpawnTime = Spawn;
        Packet->EndTime = End;
        Packet->WorldID = (UInt32)WorldID;
        Packet->BossSpecies = (UInt32)Species;
    }
    FieldBossRaidSendToClient(Server, Client, Packet);
}

/* S2C 2938: cronograma da semana (segunda a domingo, horarios em ordem), antes do 2921 em toda entrada no mundo. Sem ele o cliente
 * fica com o vetor do marcador do chefe vazio e trava ao entrar com o raid ativo. */
static Void FieldBossRaidSendSchedule(ServerContextRef Server, ClientContextRef Client) {
    S2C_DATA_NFY_FIELD_BOSS_RAID_SCHEDULE* Packet = PacketInit(S2C_DATA_NFY_FIELD_BOSS_RAID_SCHEDULE);
    Packet->Command = S2C_NFY_FIELD_BOSS_RAID_SCHEDULE;
    Int64 WeekStart = FieldBossRaidWeekStart(FieldBossRaidNow(), FieldBossRaidUtcOffsetSeconds(Server));
    Packet->ReferenceTime = (UInt64)WeekStart;
    Int32 Order[FIELD_BOSS_RAID_MAX_TIMES];
    FieldBossRaidSortedTimes(Order);
    Int32 Max = (Int32)(sizeof(Packet->Entries) / sizeof(Packet->Entries[0]));
    UInt32 Count = 0;
    for (Int32 Day = 0; Day < 7; Day++) {
        for (Int32 Slot = 0; Slot < RaidTimeCount && Count < (UInt32)Max; Slot++) {
            const FieldBossRaidTime* Time = &RaidTimes[Order[Slot]];
            Int64 Start = WeekStart + (Int64)Day * 86400 + Time->StartHour * 3600 + Time->StartMinute * 60;
            Int32 BossIndex = FieldBossRaidBossForSlot(Start);
            if (BossIndex < 0) continue;
            Packet->Entries[Count].Time = (UInt64)Start;
            Packet->Entries[Count].WorldID = (UInt32)RaidBosses[BossIndex].WorldID;
            Packet->Entries[Count].BossSpecies = (UInt32)RaidBosses[BossIndex].Species;
            Count++;
        }
    }
    Packet->Count = Count;
    FieldBossRaidSendToClient(Server, Client, Packet);
}

static Void FieldBossRaidBroadcastState(ServerContextRef Server, UInt32 State) {
    if (!Server || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial) continue;
        if (!State) {
            FieldBossRaidSendIdleState(Server, Client);
            continue;
        }
        /* So o chefe sorteado: todos recebem o mapa e a especie dele */
        Bool Active = State && RaidActiveBoss >= 0 && RaidActiveBoss < RaidBossCount && !RaidBossDefeated[RaidActiveBoss];
        FieldBossRaidSendStatePacket(Server, Client, State, Active ? RaidBosses[RaidActiveBoss].WorldID : 0,
            Active ? RaidBosses[RaidActiveBoss].Species : 0);
    }
}

static Void FieldBossRaidNoticeAll(ServerContextRef Server, const Char* Text) {
    if (!Server || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial) continue;
        GMSendNotice(Server, Client, Text);
    }
}

static Void FieldBossRaidAddTime(Int32 Hour, Int32 Minute, Int32 Wait, Int32 Duration) {
    if (RaidTimeCount >= FIELD_BOSS_RAID_MAX_TIMES || Hour < 0 || Hour > 23 || Minute < 0 || Minute > 59) return;
    RaidTimes[RaidTimeCount++] = (FieldBossRaidTime){ Hour, Minute, MAX(0, Wait), MAX(60, Duration) };
}

Void FieldBossRaidLoad(ServerContextRef Server) {
    FieldBossRaidResetState();
    if (!Server->Config->FieldBossRaid.Enabled) return;
    /* Todos os canais recebem o cronograma (2938/2921); so o canal com o bit de chefe cria os mobs e roda o raid */
    Bool BossChannel = (Server->Config->WorldSvr.WorldType & WORLD_TYPE_RULING_BOSS) != 0;

    Char Path[MAX_PATH];
    PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "FieldBossRaid.enc", Path);
    Archive Data;
    if (!ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
        ArchiveUnload(&Data);
        LogMessageFormat(LOG_LEVEL_ERROR, "FIELD_BOSS_RAID disabled: %s not readable", Path);
        return;
    }
    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "FieldBossRaid.RaidTime");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "FieldBossinfo") : NULL;
        Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        Int32 Hour = -1, Minute = -1, Wait = 120, Duration = 1200;
        ParseAttributeInt32(&Data, Row->Index, "RaidStartHour", &Hour);
        ParseAttributeInt32(&Data, Row->Index, "RaidStartMin", &Minute);
        ParseAttributeInt32(&Data, Row->Index, "RaidWaitSec", &Wait);
        ParseAttributeInt32(&Data, Row->Index, "RaidDurationSec", &Duration);
        FieldBossRaidAddTime(Hour, Minute, Wait, Duration);
    }
    /* Horario extra para teste ([FieldBossRaid] TestTime = "HH:MM"), com a espera e a duracao do primeiro horario do cliente */
    Int32 TestHour, TestMinute;
    if (Server->Config->FieldBossRaid.TestTime[0] &&
        sscanf(Server->Config->FieldBossRaid.TestTime, "%d:%d", &TestHour, &TestMinute) == 2) {
        FieldBossRaidAddTime(TestHour, TestMinute, RaidTimeCount ? RaidTimes[0].WaitSeconds : 120,
            RaidTimeCount ? RaidTimes[0].DurationSeconds : 1200);
    }

    Int64 MinPointBySpecies[RUNTIME_MEMORY_MAX_MOB_DATA_COUNT] = { 0 };
    Int32 RaidBossNode = ArchiveNodeGetChildByPath(&Data, -1, "FieldBossRaid.RaidBoss");
    for (ArchiveIterator* Row = RaidBossNode >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, RaidBossNode, "FieldBossinfo") : NULL;
        Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        Int32 BossIdx = 0;
        Int64 MinPoint = 0;
        if (ParseAttributeInt32(&Data, Row->Index, "BossIdx", &BossIdx) &&
            BossIdx > 0 && BossIdx < RUNTIME_MEMORY_MAX_MOB_DATA_COUNT) {
            ParseAttributeInt64(&Data, Row->Index, "MinPointInd", &MinPoint);
            MinPointBySpecies[BossIdx] = MinPoint > 0 ? MIN(MinPoint, FIELD_BOSS_RAID_DEFAULT_MIN_POINT) : FIELD_BOSS_RAID_DEFAULT_MIN_POINT;
        }
    }

    Parent = ArchiveNodeGetChildByPath(&Data, -1, "FieldBossRaid.BossInfo");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "Client_BossInfo") : NULL;
        Row && RaidBossCount < FIELD_BOSS_RAID_MAX_BOSSES; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        FieldBossRaidBoss Boss = { 0 };
        Boss.MobIndex = -1;
        if (!ParseAttributeInt32(&Data, Row->Index, "WorldIdx", &Boss.WorldID) ||
            !ParseAttributeInt32(&Data, Row->Index, "BossIdx", &Boss.Species) ||
            !ParseAttributeInt32(&Data, Row->Index, "pos_x", &Boss.X) ||
            !ParseAttributeInt32(&Data, Row->Index, "pos_y", &Boss.Y)) continue;
        Boss.MinPoint = MinPointBySpecies[Boss.Species] > 0 ? MinPointBySpecies[Boss.Species] : FIELD_BOSS_RAID_DEFAULT_MIN_POINT;
        if (!BossChannel) {
            /* So o cronograma: mesma lista do arquivo, sem mob (a lista tem que ser igual em todos os canais) */
            RaidBosses[RaidBossCount++] = Boss;
            continue;
        }
        RTRuntimeRef Runtime = Server->Runtime;
        RTWorldRef World = RTRuntimeGetWorldByID(Runtime, Boss.WorldID);
        if (!World || World->Type != RUNTIME_WORLD_TYPE_GLOBAL || Boss.Species <= 0 ||
            Boss.Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Boss.Species].Index != Boss.Species ||
            World->MobTable.Count >= RUNTIME_MEMORY_MAX_MOB_COUNT) {
            LogMessageFormat(LOG_LEVEL_ERROR, "FIELD_BOSS_RAID boss skipped: world=%d species=%d", Boss.WorldID, Boss.Species);
            continue;
        }
        RTMobRef Mob = RTMobTableAppend(&World->MobTable);
        memset(Mob, 0, sizeof(*Mob));
        Mob->ID.EntityIndex = World->MobTable.Count;
        Mob->ID.WorldIndex = World->WorldIndex;
        Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
        Mob->Spawn.MobSpeciesID = Boss.Species;
        Mob->Spawn.AreaX = Boss.X;
        Mob->Spawn.AreaY = Boss.Y;
        Mob->Spawn.AreaWidth = 1;
        Mob->Spawn.AreaHeight = 1;
        Mob->Spawn.SpawnInterval = INT32_MAX;
        Mob->Spawn.SpawnDefault = 0;
        Mob->Data = &Runtime->MobData[Boss.Species];
        Mob->IsInfiniteSpawn = false;
        Mob->IsPermanentDeath = false;
        Mob->RemainingSpawnCount = 0;
        Mob->IsDead = true;
        Mob->IsSpawned = false;
        Boss.MobIndex = World->MobTable.Count - 1;
        RaidBosses[RaidBossCount++] = Boss;
    }
    ArchiveUnload(&Data);
    RaidLoaded = BossChannel && RaidTimeCount > 0 && RaidBossCount > 0;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "FIELD_BOSS_RAID loaded: times=%d bosses=%d test_time=%s boss_channel=%d",
        RaidTimeCount, RaidBossCount, Server->Config->FieldBossRaid.TestTime, (Int32)BossChannel);
}

static RTMobRef FieldBossRaidMob(ServerContextRef Server, const FieldBossRaidBoss* Boss, RTWorldRef* WorldOut) {
    RTWorldRef World = Server && Server->Runtime ? RTRuntimeGetWorldByID(Server->Runtime, Boss->WorldID) : NULL;
    if (WorldOut) *WorldOut = World;
    if (!World || Boss->MobIndex < 0 || Boss->MobIndex >= World->MobTable.Count) return NULL;
    return &World->MobTable.Mobs[Boss->MobIndex];
}

static Int32 FieldBossRaidFindBossIndex(RTWorldRef World, RTMobRef Mob) {
    if (!World || !Mob) return -1;
    Int32 MobIdx = Mob->ID.EntityIndex - 1;
    for (Int32 Index = 0; Index < RaidBossCount; Index++) {
        if (RaidBosses[Index].WorldID != World->WorldIndex) continue;
        if (RaidBosses[Index].MobIndex == MobIdx || RaidBosses[Index].Species == Mob->Spawn.MobSpeciesID) {
            return Index;
        }
    }
    return -1;
}

static FieldBossRaidParticipant* FieldBossRaidFindOrAddParticipant(
    Int32 BossIndex,
    ClientContextRef Client,
    RTCharacterRef Character
) {
    if (BossIndex < 0 || BossIndex >= RaidBossCount || !Character) return NULL;
    Int32 CharDbID = Client ? Client->CharacterDatabaseID : 0;
    UInt32 CharIdx = Client ? Client->CharacterIndex : (UInt32)Character->CharacterIndex;
    Int32 Count = RaidParticipantCounts[BossIndex];
    for (Int32 Index = 0; Index < Count; Index++) {
        FieldBossRaidParticipant* Entry = &RaidParticipants[BossIndex][Index];
        if ((CharDbID > 0 && Entry->CharacterDatabaseID == CharDbID) ||
            (Entry->CharacterIndex == CharIdx && CharIdx > 0)) {
            if (Client && Client->CharacterName[0] && !Entry->CharacterName[0]) {
                snprintf(Entry->CharacterName, sizeof(Entry->CharacterName), "%s", Client->CharacterName);
            }
            return Entry;
        }
    }
    if (Count >= FIELD_BOSS_RAID_MAX_PARTICIPANTS) return NULL;
    FieldBossRaidParticipant* Entry = &RaidParticipants[BossIndex][RaidParticipantCounts[BossIndex]++];
    memset(Entry, 0, sizeof(*Entry));
    Entry->CharacterDatabaseID = CharDbID;
    Entry->CharacterIndex = CharIdx;
    if (Client && Client->CharacterName[0]) {
        snprintf(Entry->CharacterName, sizeof(Entry->CharacterName), "%s", Client->CharacterName);
    }
    return Entry;
}

static ClientContextRef FieldBossRaidFindClientByParticipant(
    ServerContextRef Server,
    const FieldBossRaidParticipant* Entry
) {
    if (!Server || !Server->ClientSocket || !Entry) return NULL;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client || !Client->CharacterEntity.Serial) continue;
        if ((Entry->CharacterDatabaseID > 0 && Client->CharacterDatabaseID == Entry->CharacterDatabaseID) ||
            (Entry->CharacterIndex > 0 && Client->CharacterIndex == Entry->CharacterIndex)) {
            return Client;
        }
    }
    return NULL;
}

static Void FieldBossRaidSendScore(
    ServerContextRef Server,
    ClientContextRef Client,
    const FieldBossRaidBoss* Boss,
    Int64 Score
) {
    if (!Client || !Boss) return;
    S2C_DATA_NFY_FIELD_BOSS_RAID_SCORE* Packet = PacketInit(S2C_DATA_NFY_FIELD_BOSS_RAID_SCORE);
    Packet->Command = S2C_NFY_FIELD_BOSS_RAID_SCORE;
    Packet->WorldID = (UInt32)Boss->WorldID;
    Packet->BossSpecies = (UInt32)Boss->Species;
    Packet->CurrentScore = Score;
    Packet->MinScore = Boss->MinPoint;
    FieldBossRaidSendToClient(Server, Client, Packet);
}

static Void FieldBossRaidFinalizeBoss(ServerContextRef Server, Int32 BossIndex, UInt32 OwnerSerial) {
    if (BossIndex < 0 || BossIndex >= RaidBossCount || RaidBossDefeated[BossIndex]) return;
    RaidBossDefeated[BossIndex] = true;
    RaidBossAlive[BossIndex] = false;
    const FieldBossRaidBoss* Boss = &RaidBosses[BossIndex];
    Int32 Count = RaidParticipantCounts[BossIndex];
    FieldBossRaidParticipant* List = RaidParticipants[BossIndex];

    for (Int32 I = 0; I < Count - 1; I++) {
        for (Int32 J = I + 1; J < Count; J++) {
            if (List[J].Score > List[I].Score) {
                FieldBossRaidParticipant Tmp = List[I];
                List[I] = List[J];
                List[J] = Tmp;
            }
        }
    }

    S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY TopRanks[3];
    memset(TopRanks, 0, sizeof(TopRanks));
    UInt8 TopCount = 0;
    for (Int32 Index = 0; Index < Count && TopCount < 3; Index++) {
        if (List[Index].Score < Boss->MinPoint) continue;
        /* Oficial (captura 20261128-212240): o campo de 18 bytes comeca com 1 byte = tamanho + 1 (inclui o terminador) e depois o nome */
        Int32 NameLength = MIN((Int32)strlen(List[Index].CharacterName), (Int32)sizeof(TopRanks[TopCount].CharacterName) - 2);
        TopRanks[TopCount].CharacterName[0] = (Char)(NameLength + 1);
        memcpy(TopRanks[TopCount].CharacterName + 1, List[Index].CharacterName, NameLength);
        TopRanks[TopCount].Score = List[Index].Score;
        TopCount++;
    }

    Bool (*SendMail)(Int32, const Char*, const Char*, const Char*, const Char*, UInt64, const struct _RTItemSlot*, Int32) =
        Server ? Server->OnSendSystemMail : NULL;
    UInt32 PermanentDuration = RTItemDurationWord(31, 0);

    Int32 QualifiedRank = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        const FieldBossRaidParticipant* Participant = &List[Index];
        Bool Qualified = Participant->Score >= Boss->MinPoint;
        if (Qualified) QualifiedRank++;
        Int32 MyRank = Qualified ? QualifiedRank : 0;

        UInt64 BaseItemID = 0, BaseOptions = 0, RankItemID = 0, RankOptions = 0;
        if (Qualified) {
            FieldBossRaidResolveRewards(Boss->Species, MyRank, &BaseItemID, &BaseOptions, &RankItemID, &RankOptions);
            if (SendMail && Participant->CharacterName[0]) {
                struct _RTItemSlot MailItems[2];
                memset(MailItems, 0, sizeof(MailItems));
                MailItems[0].Item.Serial = BaseItemID;
                MailItems[0].ItemOptions = BaseOptions;
                MailItems[0].SlotIndex = 0;
                MailItems[0].ItemDuration.Serial = PermanentDuration;
                MailItems[1].Item.Serial = RankItemID;
                MailItems[1].ItemOptions = RankOptions;
                MailItems[1].SlotIndex = 1;
                MailItems[1].ItemDuration.Serial = PermanentDuration;
                SendMail(MAIL_KIND_COMMON, "Sistema", Participant->CharacterName, "Recompensa Chefe Governante",
                    "Recompensa pela derrota do Chefe Governante do Mundo.", 0, MailItems, 2);
            }
        }

        ClientContextRef Client = FieldBossRaidFindClientByParticipant(Server, Participant);
        if (Client) {
            FieldBossRaidSendStatePacket(Server, Client, 3, Boss->WorldID, Boss->Species);
            S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT* Result = PacketInit(S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT);
            Result->Command = S2C_NFY_FIELD_BOSS_RAID_RESULT;
            Result->RankRewardItemID = RankItemID;
            /* Oficial: sem premio as opcoes do item vem como -1 */
            Result->RankRewardItemOptions = RankItemID ? RankOptions : UINT64_MAX;
            Result->RankRewardItemDuration = RankItemID ? PermanentDuration : 0;
            Result->BaseRewardItemID = BaseItemID;
            Result->BaseRewardItemOptions = BaseItemID ? BaseOptions : UINT64_MAX;
            Result->BaseRewardItemDuration = BaseItemID ? PermanentDuration : 0;
            Result->MyRank = MyRank;
            Result->MyScore = Participant->Score;
            Result->TopRankCount = TopCount;
            for (UInt8 Top = 0; Top < TopCount; Top++) {
                S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY* OutEntry = PacketAppendStruct(S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY);
                *OutEntry = TopRanks[Top];
            }
            FieldBossRaidSendToClient(Server, Client, Result);
        }
    }

    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "FIELD_BOSS_RAID boss down: world=%d species=%d owner=%u participants=%d top=%d",
        Boss->WorldID, Boss->Species, OwnerSerial, Count, (Int32)TopCount);
    RaidParticipantCounts[BossIndex] = 0;
}

Void FieldBossRaidOnCharacterEnterWorld(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    if (!Server || !Client || !Character) return;
    Bool Active = RaidLoaded && (RaidState == FIELD_BOSS_RAID_ANNOUNCE || RaidState == FIELD_BOSS_RAID_SPAWN);
    Bool ScheduleReady = RaidTimeCount > 0 && RaidBossCount > 0;
    if (!Active && !ScheduleReady) return;

    /* Oficial, em toda entrada no mundo e em todos os canais: 2938 (cronograma) e logo depois 2921 (estado ou proximo raid) */
    if (ScheduleReady) FieldBossRaidSendSchedule(Server, Client);
    if (!Active) {
        FieldBossRaidSendIdleState(Server, Client);
        return;
    }

    Int32 MatchedBoss = RaidActiveBoss >= 0 && RaidActiveBoss < RaidBossCount && !RaidBossDefeated[RaidActiveBoss]
        ? RaidActiveBoss : -1;

    if (MatchedBoss >= 0) {
        FieldBossRaidSendStatePacket(Server, Client, RaidState, RaidBosses[MatchedBoss].WorldID, RaidBosses[MatchedBoss].Species);
        for (Int32 Index = 0; Index < RaidParticipantCounts[MatchedBoss]; Index++) {
            const FieldBossRaidParticipant* Entry = &RaidParticipants[MatchedBoss][Index];
            if ((Client->CharacterDatabaseID > 0 && Entry->CharacterDatabaseID == Client->CharacterDatabaseID) ||
                Entry->CharacterIndex == Client->CharacterIndex) {
                if (Entry->Score > 0) {
                    FieldBossRaidSendScore(Server, Client, &RaidBosses[MatchedBoss], Entry->Score);
                }
                break;
            }
        }
    } else {
        FieldBossRaidSendStatePacket(Server, Client, RaidState, 0, 0);
    }
}

Void FieldBossRaidOnMobDamage(
    ServerContextRef Server,
    ClientContextRef Client,
    RTCharacterRef Character,
    RTWorldRef World,
    RTMobRef Mob,
    Int32 Damage,
    Bool WasAlive
) {
    if (!RaidLoaded || !Server || !Character || !World || !Mob || !WasAlive || Damage <= 0) return;
    Int32 BossIndex = FieldBossRaidFindBossIndex(World, Mob);
    if (BossIndex < 0 || RaidBossDefeated[BossIndex]) return;

    Int32 StyleIndex = (Int32)(Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3));
    Int64 Delta = FieldBossRaidCalculatePoints(StyleIndex, Damage);
    if (Delta <= 0) return;

    FieldBossRaidParticipant* Participant = FieldBossRaidFindOrAddParticipant(BossIndex, Client, Character);
    if (Participant) {
        Participant->Score += Delta;
        FieldBossRaidSendScore(Server, Client, &RaidBosses[BossIndex], Participant->Score);
    }

    if (!RTMobIsAlive(Mob)) {
        FieldBossRaidFinalizeBoss(Server, BossIndex, (UInt32)Mob->DropOwner.Serial);
    }
}

Void FieldBossRaidUpdate(ServerContextRef Server) {
    static Int64 LastSecond = -1;
    if (!RaidLoaded) return;
    Int64 Now = FieldBossRaidNow();
    if (Now == LastSecond) return;
    LastSecond = Now;
    Int64 Local = Now + FieldBossRaidUtcOffsetSeconds(Server);
    Int32 SecondsOfDay = (Int32)(((Local % 86400) + 86400) % 86400);
    Timestamp Monotonic = GetMonotonicMilliseconds();

    for (Int32 Index = 0; Index < RaidBossCount; Index++) {
        RTWorldRef World = NULL;
        RTMobRef Mob = FieldBossRaidMob(Server, &RaidBosses[Index], &World);
        Bool Alive = Mob && RTMobIsAlive(Mob);
        if (RaidBossAlive[Index] && !Alive && !RaidBossDefeated[Index]) {
            FieldBossRaidFinalizeBoss(Server, Index, Mob ? (UInt32)Mob->DropOwner.Serial : 0);
        }
        RaidBossAlive[Index] = Alive;
    }

    for (Int32 TimeIndex = 0; TimeIndex < RaidTimeCount; TimeIndex++) {
        Int32 Phase = FieldBossRaidPhaseAt(&RaidTimes[TimeIndex], SecondsOfDay);
        if (Phase == FIELD_BOSS_RAID_ANNOUNCE) {
            FieldBossRaidClearParticipants();
            RaidState = FIELD_BOSS_RAID_ANNOUNCE;
            RaidStartTime = (UInt64)Now;
            RaidSpawnTime = (UInt64)(Now + RaidTimes[TimeIndex].WaitSeconds);
            RaidEndTime = (UInt64)(Now + RaidTimes[TimeIndex].WaitSeconds + RaidTimes[TimeIndex].DurationSeconds);
            RaidActiveBoss = FieldBossRaidBossForSlot(Now);
            FieldBossRaidBroadcastState(Server, RaidState);
            Char Text[192];
            if (RaidActiveBoss >= 0) {
                snprintf(Text, sizeof(Text), "O Chefe Governante %s vai aparecer em %s em %d segundos!",
                    FieldBossRaidBossName(RaidBosses[RaidActiveBoss].Species), FieldBossRaidMapName(RaidBosses[RaidActiveBoss].WorldID),
                    RaidTimes[TimeIndex].WaitSeconds);
                FieldBossRaidNoticeAll(Server, Text);
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "FIELD_BOSS_RAID announce: time=%02d:%02d boss=%d species=%d world=%d",
                RaidTimes[TimeIndex].StartHour, RaidTimes[TimeIndex].StartMinute, RaidActiveBoss,
                RaidActiveBoss >= 0 ? RaidBosses[RaidActiveBoss].Species : 0, RaidActiveBoss >= 0 ? RaidBosses[RaidActiveBoss].WorldID : 0);
        } else if (Phase == FIELD_BOSS_RAID_SPAWN) {
            if (RaidState != FIELD_BOSS_RAID_ANNOUNCE) {
                FieldBossRaidClearParticipants();
                RaidStartTime = (UInt64)(Now - RaidTimes[TimeIndex].WaitSeconds);
                RaidSpawnTime = (UInt64)Now;
                RaidEndTime = (UInt64)(Now + RaidTimes[TimeIndex].DurationSeconds);
            }
            RaidState = FIELD_BOSS_RAID_SPAWN;
            if (RaidActiveBoss < 0 || RaidActiveBoss >= RaidBossCount) {
                RaidActiveBoss = FieldBossRaidBossForSlot(Now - RaidTimes[TimeIndex].WaitSeconds);
            }
            Int32 Spawned = 0;
            for (Int32 Index = 0; Index < RaidBossCount; Index++) {
                RaidBossDefeated[Index] = false;
                RaidParticipantCounts[Index] = 0;
            }
            /* So o sorteado nasce */
            RTMobRef ActiveMob = RaidActiveBoss >= 0 ? FieldBossRaidMob(Server, &RaidBosses[RaidActiveBoss], NULL) : NULL;
            if (ActiveMob && !RTMobIsAlive(ActiveMob)) {
                ActiveMob->IsPermanentDeath = false;
                ActiveMob->EventSpawnTimestamp = Monotonic;
                Spawned++;
            }
            FieldBossRaidBroadcastState(Server, RaidState);
            if (RaidActiveBoss >= 0) {
                Char Text[192];
                snprintf(Text, sizeof(Text), "O Chefe Governante %s apareceu em %s!",
                    FieldBossRaidBossName(RaidBosses[RaidActiveBoss].Species), FieldBossRaidMapName(RaidBosses[RaidActiveBoss].WorldID));
                FieldBossRaidNoticeAll(Server, Text);
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "FIELD_BOSS_RAID spawn: boss=%d species=%d world=%d spawned=%d duration=%d",
                RaidActiveBoss, RaidActiveBoss >= 0 ? RaidBosses[RaidActiveBoss].Species : 0,
                RaidActiveBoss >= 0 ? RaidBosses[RaidActiveBoss].WorldID : 0, Spawned, RaidTimes[TimeIndex].DurationSeconds);
        } else if (Phase == FIELD_BOSS_RAID_END) {
            Int32 Removed = 0;
            for (Int32 Index = 0; Index < RaidBossCount; Index++) {
                RTMobRef Mob = FieldBossRaidMob(Server, &RaidBosses[Index], NULL);
                if (!Mob || !Mob->IsSpawned) continue;
                Mob->EventDespawnTimestamp = Monotonic;
                Removed++;
            }
            RaidState = FIELD_BOSS_RAID_NONE;
            FieldBossRaidBroadcastState(Server, 0);
            FieldBossRaidClearParticipants();
            if (Removed > 0 && RaidActiveBoss >= 0 && RaidActiveBoss < RaidBossCount) {
                Char Text[192];
                snprintf(Text, sizeof(Text), "O Chefe Governante %s foi embora de %s.",
                    FieldBossRaidBossName(RaidBosses[RaidActiveBoss].Species), FieldBossRaidMapName(RaidBosses[RaidActiveBoss].WorldID));
                FieldBossRaidNoticeAll(Server, Text);
            }
            LogMessageFormat(LOG_LEVEL_CONNECTION, "FIELD_BOSS_RAID end: removed=%d boss=%d", Removed, RaidActiveBoss);
            RaidActiveBoss = -1;
        }
    }
}
