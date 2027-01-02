#include "NationWar.h"
#include "ClientProtocol.h"
#include "GMCommands.h"
#include "CoreLib/Archive.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* Missao de Guerra, etapa 3: o campo de batalha (Tierra Gloriosa).
 *
 * Em cada fortaleza capturavel (War.enc fort_type 1) ha, no ponto coreflag, o Nucleo do Legado (NPC do proprio mapa, core_id), a
 * Barreira do Legado (900) e o Guardiao do Legado (897 L / 898 M / 899 S, pelos pontos). A fortaleza neutra
 * comeca so com a Barreira. Com ela quebrada, o jogador clica no Nucleo, a fortaleza passa para a nacao dele (C2S 651,
 * OnNationWarCore.c) e nascem o Guardiao e a Barreira dessa nacao; para tomar a fortaleza dela e preciso derrubar o Guardiao e so depois a Barreira. A nacao dona pode refazer a Barreira
 * (C2S 652) e chamar o Guardiao (C2S 653, por Alz ou pontos de guerra).
 *
 * O cliente procura a Barreira e o Guardiao da fortaleza pelo INDICE do monstro (sub_14093986C / sub_1409398A4 comparam o EntityIndex
 * do S2C 202 com barrier_mmid / guard_mmid): os indices daqui tem que ser esses. Posicoes, areas e atributos: dados oficiais do
 * EP36 (Data_War/Warmap*.scp [MMap] e War.scp [WarMob_List]).
 *
 * Cor: Mob->WarNation = dono da fortaleza (S2C 202 +0x21, modelo pelo nation_mob_set). A nacao dona nao ataca nem e atacada pelos
 * seus (RTMobIsWarAlly).
 * Paineis: S2C 604 participantes, 612 placar, 613 pontos de guerra, 650 donos.
 *
 * Bases (fort_type 0): nao tem Nucleo para clicar. A Insignia do Sabio (901) e a torre da base: destruida, a base passa para a outra nacao
 * ("ocupou a base e ganhou {1} pontos", var_msg 331/338) e a Insignia volta em 4 s com a nova dona; a nacao recupera a base do mesmo jeito.
 * Portoes de Guerra (902/903): enquanto um esta de pe, o cliente da outra nacao nao passa pelas celulas dele (sub_14093C580, war_mission
 * do War.enc). Quebrado, o caminho fica livre ate ele voltar (SpwnInterval oficial).
 * Torres Arcanas: NationWarTower.c. Bau e Arma do Legado: NationWarLegacy.c. */

#define NATION_WAR_MAX_FORTS 32
#define NATION_WAR_GUARD_LEASH 10 /* tiles que o Guardiao persegue antes de voltar (Limt0Range do monstro) */
#define NATION_WAR_GUARD_WANDER 1 /* area oficial do Guardiao: 3x3 no Nucleo */
#define NATION_WAR_CORE_REACH 10  /* distancia maxima do Nucleo para usar */
#define NATION_WAR_BARRIER 900
#define NATION_WAR_BARRIER_DELAY_MS 1000
#define NATION_WAR_START_SCORE 5000 /* War_Default: C_Score/P_Score */
#define NATION_WAR_MAX_SCORE 500000 /* War_Default [Score] MaxScore */
#define NATION_WAR_START_POINTS 5000 /* War_Default: C_Point/P_Point */
#define NATION_WAR_REGEN_SECONDS 180 /* War_Default [Point] Regen_Cycle */
#define NATION_WAR_ATTACK_NOTICE_SECONDS 10
#define NATION_WAR_OWNERS_REFRESH_SECONDS 10
#define NATION_WAR_INSIGNIA 901
#define NATION_WAR_INSIGNIA_RESPAWN_SECONDS 4 /* Warmap*.scp [MMap] SpwnInterval 4000 */
#define NATION_WAR_BASE_MAX_GATES 4
#define NATION_WAR_FIELD_WORLD 15 /* Tierra Gloriosa: mapa das posicoes de kNationWarBaseMobs */

_Static_assert(sizeof(S2C_DATA_NFY_WAR_SCORE) == 132, "S2C 604 size");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Vacancies) == 18, "S2C 604 vacancies");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Participants) == 26, "S2C 604 participants");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_SCORE, Nation) == 101, "S2C 604 nation");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_FORT_OWNERS) == 7, "S2C 650 prefix");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_FORT_OWNER_INDEX) == 5, "S2C 650 record");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_FORT_ATTACKED, AttackerNation) == 14, "S2C 655 nation");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_NATION_SCORE) == 27, "S2C 612 size");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_NATION_POINTS) == 23, "S2C 613 size");

/* War.scp [WarMob_List]: atributos dos monstros da guerra por warmap */
typedef struct {
    Int32 WarMapID;
    Int32 Species;
    Int32 Level;
    Int32 HP;
    Int32 Defense;
    Int32 AttackMin1;
    Int32 AttackMax1;
    Int32 AttackMin2;
    Int32 AttackMax2;
} NationWarMobStats;

static const NationWarMobStats kNationWarMobStats[] = {
    { 1, 897, 84, 191640, 632, 677, 913, 807, 1065 },
    { 1, 898, 81, 115844, 616, 495, 697, 609, 830 },
    { 1, 899, 78, 96725, 599, 371, 556, 476, 676 },
    { 1, 900, 72, 42809, 567, 190, 224, 209, 247 },
    { 2, 897, 120, 669222, 710, 932, 1285, 1128, 1517 },
    { 2, 898, 116, 404536, 689, 648, 956, 823, 1158 },
    { 2, 899, 112, 236438, 669, 464, 739, 620, 925 },
    { 2, 900, 104, 104645, 631, 266, 314, 293, 345 },
    { 3, 897, 150, 912576, 826, 2199, 2851, 2563, 3278 },
    { 3, 898, 145, 551640, 801, 1688, 2250, 2005, 2621 },
    { 3, 899, 140, 322417, 775, 1349, 1855, 1638, 2193 },
    { 3, 900, 130, 142698, 728, 381, 450, 420, 495 },
    { 4, 897, 176, 2566620, 1264, 5616, 6951, 6367, 7827 },
    { 4, 898, 171, 1551487, 1208, 4578, 5725, 5227, 6490 },
    { 4, 899, 164, 906798, 1150, 3893, 4924, 4482, 5610 },
    { 4, 900, 166, 401340, 1077, 716, 844, 789, 928 },
    { 5, 897, 198, 25041966, 1757, 23906, 29279, 26922, 32798 },
    { 5, 898, 192, 15029233, 1658, 19745, 23066, 22337, 26130 },
    { 5, 899, 184, 8772791, 1564, 16478, 20111, 18049, 22105 },
    { 5, 900, 186, 4611674, 1261, 20597, 25139, 22562, 27632 },
    { 6, 897, 198, 20033573, 1493, 14643, 18124, 16601, 20408 },
    { 6, 898, 192, 12023386, 1409, 12094, 15125, 13809, 17146 },
    { 6, 899, 184, 7018232, 1329, 10093, 12768, 11623, 14547 },
    { 6, 900, 186, 3689339, 1072, 12615, 14883, 13904, 16352 },
    { 7, 897, 198, 90601832, 3150, 32945, 40349, 37101, 45199 },
    { 7, 898, 192, 57000000, 2867, 26692, 31181, 30196, 35323 },
    { 7, 899, 184, 37500000, 2600, 22275, 27186, 24400, 29883 },
    { 7, 900, 186, 9470402, 1681, 25746, 32994, 29612, 36266 },
    /* Insignia da base e portoes */
    { 1, 901, 72, 166481, 567, 130, 154, 130, 154 },
    { 1, 902, 72, 156076, 567, 130, 154, 130, 154 },
    { 1, 903, 72, 104050, 567, 130, 154, 130, 154 },
    { 2, 901, 104, 581363, 631, 183, 216, 183, 216 },
    { 2, 902, 104, 545028, 631, 183, 216, 183, 216 },
    { 2, 903, 104, 363352, 631, 183, 216, 183, 216 },
    { 3, 901, 130, 792768, 728, 262, 309, 262, 309 },
    { 3, 902, 130, 743220, 728, 262, 309, 262, 309 },
    { 3, 903, 130, 495480, 728, 262, 309, 262, 309 },
    { 4, 901, 166, 2972880, 1077, 493, 582, 493, 582 },
    { 4, 902, 166, 2787075, 1077, 493, 582, 493, 582 },
    { 4, 903, 166, 1858050, 1077, 493, 582, 493, 582 },
    { 5, 901, 186, 50368283, 1435, 2285, 2701, 2285, 2701 },
    { 5, 902, 186, 8198060, 1685, 2285, 2701, 2285, 2701 },
    { 5, 903, 186, 5407157, 1609, 2285, 2701, 2285, 2701 },
    { 6, 901, 186, 40294626, 1220, 1399, 1654, 1399, 1654 },
    { 6, 902, 186, 6558448, 1432, 1399, 1654, 1399, 1654 },
    { 6, 903, 186, 4325726, 1367, 1399, 1654, 1399, 1654 },
    { 7, 901, 186, 186182760, 3360, 2856, 3544, 2998, 3544 },
    { 7, 902, 186, 21375000, 2327, 2856, 3544, 2998, 3544 },
    { 7, 903, 186, 9493904, 2185, 2856, 3544, 2998, 3544 },
};

/* Warmap1..7.scp [MMap], iguais nos sete: Insignia e portoes das duas bases. Mmid = indice do monstro que o cliente procura (war_mission). */
typedef struct {
    Int32 FortID;
    Int32 Mmid;
    Int32 Species;
    Int32 X;
    Int32 Y;
} NationWarBaseMob;

static const NationWarBaseMob kNationWarBaseMobs[] = {
    { 1, 0, 901, 211, 211 },
    { 2, 1, 901, 43, 44 },
    { 1, 2, 902, 191, 214 },
    { 1, 3, 902, 213, 191 },
    { 2, 4, 902, 64, 41 },
    { 2, 5, 902, 42, 64 },
    { 1, 6, 903, 177, 241 },
    { 1, 7, 903, 241, 177 },
    { 2, 8, 903, 78, 15 },
    { 2, 9, 903, 15, 78 },
};

typedef struct {
    Int32 FortID;
    Int32 Points;
    Int32 X;
    Int32 Y;
    Int32 GuardPoint;     /* custo do Guardiao em pontos de guerra */
    Int64 GuardAlz;       /* custo do Guardiao em Alz */
    Int32 GuardSpecies;
    Int32 GuardMobIndex;  /* posicao na MobTable do mundo (o EntityIndex e o guard_mmid), -1 = nao criado */
    Int32 BarrierMobIndex;
    UInt8 Owner;          /* 0 neutra, 1 Capella, 2 Procyon */
    Bool GuardAlive;
    Bool BarrierAlive;
    Int64 LastHP;         /* Guardiao + Barreira na volta anterior, para o aviso de ataque */
    Int64 AttackNoticeAt; /* proximo aviso permitido */
    Int64 AttackedAt;     /* ultima volta em que perdeu vida */
    Char Name[32];
} NationWarFort;

typedef struct {
    Int32 FortID; /* 1 = base de Capella, 2 = base de Procyon */
    Int32 Points;
    Int32 InsigniaMobIndex;
    Int32 GateMobIndex[NATION_WAR_BASE_MAX_GATES];
    Int32 GateCount;
    UInt8 Owner;
    Bool InsigniaAlive;
    Bool GateAlive[NATION_WAR_BASE_MAX_GATES];
    Int64 InsigniaSpawnAt; /* segundos; 0 = nada agendado */
    Int64 GateSpawnAt[NATION_WAR_BASE_MAX_GATES];
    Int64 LastHP;
    Int64 AttackNoticeAt;
    Int64 AttackedAt;
} NationWarBase;

static NationWarFort Forts[NATION_WAR_MAX_FORTS];
static Int32 FortCount = 0;
static NationWarBase Bases[2];
static const Int32 GateRespawnSeconds = 180; /* regra do servidor: 3 min em todos os mapas (Warmap*.scp: 180 s ate o 4, 120 s do 5 em diante) */
static Int32 FieldWorldID = 0;
static Bool FieldActive = false;
static Int64 FieldReportAt = 0; /* log da posicao real de cada fortaleza logo depois de nascer */
static Int64 FieldRegenAt = 0;
static Int64 FieldOwnersAt = 0;
static Int64 FieldNow = 0; /* hora da ultima volta do NationWarFieldUpdate */
static Int32 NationScore[3];
static Int32 NationPoints[3];
static Int32 GuardiansBy[3]; /* Guardioes inimigos que cada nacao derrotou */
static Int32 KillsBy[3];     /* jogadores e bots inimigos que cada nacao derrotou */

static Void NationWarFieldLoadNames(ServerContextRef Server, Int32 WarMapID) {
    Char Path[MAX_PATH];
    PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "Language/Portuguese/cabal_msg.enc", Path);
    Archive Data;
    if (!ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
        ArchiveUnload(&Data);
        return;
    }
    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_message.war_fort_name_msg");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "msg") : NULL;
        Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        Char Key[32] = { 0 }, Text[32] = { 0 };
        if (!ParseAttributeString(&Data, Row->Index, "id", Key, sizeof(Key)) ||
            !ParseAttributeString(&Data, Row->Index, "cont", Text, sizeof(Text))) continue;
        Int32 Map = 0, Fort = 0;
        if (sscanf(Key, "fort_name%d-%d", &Map, &Fort) != 2 || Map != WarMapID) continue;
        for (Int32 Index = 0; Index < FortCount; Index++) {
            if (Forts[Index].FortID == Fort && Text[0]) snprintf(Forts[Index].Name, sizeof(Forts[Index].Name), "%s", Text);
        }
    }
    ArchiveUnload(&Data);
}

/* As especies 897..900 so existem no mapa da guerra e cada canal tem um warmap: os atributos podem ir direto na tabela de monstros */
static Void NationWarFieldApplyStats(ServerContextRef Server, Int32 WarMapID) {
    Int64 Percent = MAX(1, MIN(1000, Server->Config->NationWar.MobHpPercent));
    for (Int32 Index = 0; Index < (Int32)(sizeof(kNationWarMobStats) / sizeof(kNationWarMobStats[0])); Index++) {
        const NationWarMobStats* Stats = &kNationWarMobStats[Index];
        if (Stats->WarMapID != WarMapID) continue;
        RTMobDataRef MobData = &Server->Runtime->MobData[Stats->Species];
        if (MobData->Index != Stats->Species) continue;
        MobData->Level = Stats->Level;
        MobData->HP = (Int32)MAX(1, MIN((Int64)INT32_MAX, (Int64)Stats->HP * Percent / 100));
        MobData->Defense = Stats->Defense;
        MobData->DefaultSkill.PhysicalAttackMin = Stats->AttackMin1;
        MobData->DefaultSkill.PhysicalAttackMax = Stats->AttackMax1;
        MobData->SpecialSkill.PhysicalAttackMin = Stats->AttackMin2;
        MobData->SpecialSkill.PhysicalAttackMax = Stats->AttackMax2;
        if (Stats->Species >= NATION_WAR_INSIGNIA) {
            /* @ATTACKNONE nos dados oficiais: Insignia e portoes sao objetos, nao andam nem atacam */
            MobData->CanMove = 0;
            MobData->CanAttack = 0;
            MobData->AttackType = RUNTIME_MOB_ATTACK_TYPE_NONE;
        }
    }
}

Int32 NationWarFieldCreateMob(RTRuntimeRef Runtime, RTWorldRef World, Int32 EntityIndex, Int32 Species, Int32 X, Int32 Y, Int32 AreaSize) {
    /* O indice 0 e valido: e a Insignia de Capella (mobmap_id 0) */
    if (!Runtime || !World || EntityIndex < 0 || EntityIndex > UINT16_MAX || Species <= 0 ||
        Species >= RUNTIME_MEMORY_MAX_MOB_DATA_COUNT || Runtime->MobData[Species].Index != Species ||
        World->MobTable.Count >= RUNTIME_MEMORY_MAX_MOB_COUNT) return -1;
    if (RTWorldGetMob(Runtime, World, (UInt32)EntityIndex)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR field: mob index %d already used in world %d", EntityIndex, World->WorldIndex);
        return -1;
    }
    RTMobRef Mob = RTMobTableAppend(&World->MobTable);
    memset(Mob, 0, sizeof(*Mob));
    Mob->ID.EntityIndex = (UInt16)EntityIndex;
    Mob->ID.WorldIndex = World->WorldIndex;
    Mob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    Mob->Spawn.MobSpeciesID = Species;
    Mob->Spawn.AreaX = X;
    Mob->Spawn.AreaY = Y;
    Mob->Spawn.AreaWidth = AreaSize;
    Mob->Spawn.AreaHeight = AreaSize;
    Mob->Spawn.SpawnInterval = INT32_MAX;
    Mob->Spawn.SpawnDefault = 0;
    Mob->Data = &Runtime->MobData[Species];
    Mob->WanderRadius = NATION_WAR_GUARD_WANDER;
    Mob->IsInfiniteSpawn = false;
    Mob->IsPermanentDeath = false;
    Mob->RemainingSpawnCount = 0;
    Mob->IsDead = true;
    Mob->IsSpawned = false;
    return World->MobTable.Count - 1;
}

RTMobRef NationWarFieldMob(ServerContextRef Server, Int32 MobIndex) {
    RTWorldRef World = Server && Server->Runtime ? RTRuntimeGetWorldByID(Server->Runtime, FieldWorldID) : NULL;
    if (!World || MobIndex < 0 || MobIndex >= World->MobTable.Count) return NULL;
    return &World->MobTable.Mobs[MobIndex];
}

/* Vivo ou para nascer na proxima volta do servidor */
static Bool NationWarFieldMobIsUp(RTMobRef Mob) {
    return Mob && (Mob->EventSpawnTimestamp > 0 || RTMobIsAlive(Mob));
}

Void NationWarFieldSpawnMob(RTMobRef Mob, UInt8 Nation) {
    if (!Mob || NationWarFieldMobIsUp(Mob)) return;
    /* Cor da nacao dona (S2C 202 +0x21): o cliente troca o modelo pelo nation_mob_set do War.enc */
    Mob->WarNation = Nation;
    Mob->DropOwner = kEntityNull;
    Mob->IsPermanentDeath = false;
    Mob->EventDespawnTimestamp = 0;
    Mob->EventSpawnTimestamp = GetMonotonicMilliseconds();
}

Void NationWarFieldDespawnMob(ServerContextRef Server, RTMobRef Mob) {
    if (!Mob) return;
    Mob->EventSpawnTimestamp = 0;
    Mob->EventDespawnTimestamp = 0;
    Mob->DropOwner = kEntityNull; /* sem itens: nao foi morto por ninguem */
    Mob->KilledBy = kEntityNull;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, FieldWorldID);
    if (World && Mob->IsSpawned) RTWorldDespawnMob(Server->Runtime, World, Mob);
}

static ClientContextRef NationWarFieldClientAt(ServerContextRef Server, Int32 Index) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    return Client;
}

static UInt8 NationWarFieldClientNation(ServerContextRef Server, ClientContextRef Client) {
    RTCharacterRef Character = Server->Runtime ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
    return Character ? Character->Nation : 0;
}

static Void NationWarFieldSendOwners(ServerContextRef Server, ClientContextRef Client) {
    S2C_DATA_NFY_WAR_FORT_OWNERS* Packet = PacketInit(S2C_DATA_NFY_WAR_FORT_OWNERS);
    Packet->Command = S2C_NFY_WAR_FORT_OWNERS;
    Packet->Count = (UInt8)(FortCount + 2);
    /* Bases (War.enc fort_type 0). Sem dono o mapa do GPS pintava as duas como inimigas. */
    for (Int32 Index = 0; Index < 2; Index++) {
        S2C_DATA_NFY_WAR_FORT_OWNER_INDEX* Base = PacketAppendStruct(S2C_DATA_NFY_WAR_FORT_OWNER_INDEX);
        Base->FortID = Bases[Index].FortID;
        Base->Nation = Bases[Index].Owner;
    }
    for (Int32 Index = 0; Index < FortCount; Index++) {
        S2C_DATA_NFY_WAR_FORT_OWNER_INDEX* Record = PacketAppendStruct(S2C_DATA_NFY_WAR_FORT_OWNER_INDEX);
        Record->FortID = Forts[Index].FortID;
        Record->Nation = Forts[Index].Owner;
    }
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void NationWarFieldSendNationScore(ServerContextRef Server, ClientContextRef Client) {
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        S2C_DATA_NFY_WAR_NATION_SCORE* Packet = PacketInit(S2C_DATA_NFY_WAR_NATION_SCORE);
        Packet->Command = S2C_NFY_WAR_NATION_SCORE;
        Packet->Nation = Nation;
        Packet->Score = NationScore[Nation];
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
}

/* Pontos de guerra: cada um recebe so os da propria nacao. Reason 7 mostra "{Delta} pontos foram ganhos automaticamente". */
static Void NationWarFieldSendPoints(ServerContextRef Server, ClientContextRef Client, UInt8 Nation, Int32 Delta, Int32 Reason) {
    if (Nation != 1 && Nation != 2) return;
    S2C_DATA_NFY_WAR_NATION_POINTS* Packet = PacketInit(S2C_DATA_NFY_WAR_NATION_POINTS);
    Packet->Command = S2C_NFY_WAR_NATION_POINTS;
    Packet->Nation = Nation;
    Packet->Points = NationPoints[Nation];
    Packet->Delta = Delta;
    Packet->Reason = Reason;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void NationWarFieldBroadcastPoints(ServerContextRef Server, UInt8 Nation, Int32 Delta, Int32 Reason) {
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarFieldClientAt(Server, Index);
        if (Client && NationWarFieldClientNation(Server, Client) == Nation) NationWarFieldSendPoints(Server, Client, Nation, Delta, Reason);
    }
}

/* Fortaleza grande, media ou pequena: pontos de guerra automaticos e os do Guardiao derrotado */
static Int32 NationWarFieldSizePoints(const NationWarFort* Fort) {
    return Fort->Points >= 3000 ? 500 : Fort->Points >= 2000 ? 200 : 100;
}

Void NationWarFieldAwardNation(ServerContextRef Server, ClientContextRef Client, UInt8 Nation, Int32 Amount, Int32 Reason) {
    if (!FieldActive || (Nation != 1 && Nation != 2) || Amount <= 0) return;
    NationScore[Nation] += Amount;
    NationPoints[Nation] += Amount;
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Other = NationWarFieldClientAt(Server, Index);
        if (!Other) continue;
        /* O cliente mostra "[jogador] ... e ganhou {Delta} pontos" so para a nacao dele: o nome sai da lista de membros */
        S2C_DATA_NFY_WAR_NATION_SCORE* Packet = PacketInit(S2C_DATA_NFY_WAR_NATION_SCORE);
        Packet->Command = S2C_NFY_WAR_NATION_SCORE;
        Packet->Nation = Nation;
        Packet->Score = NationScore[Nation];
        Packet->Delta = Amount;
        /* Sem jogador (bot, ou quem ja saiu) nao ha nome para a frase: so o placar muda */
        Packet->Reason = Client ? Reason : 0;
        Packet->CharacterIndex = Client ? (UInt32)Client->CharacterIndex : 0;
        SocketSend(Server->ClientSocket, Other->Connection, Packet);
    }
    NationWarFieldBroadcastPoints(Server, Nation, Amount, 0);
}

/* Quem deu o ultimo golpe, se ainda esta no mapa da guerra e e inimigo da dona; NULL = ninguem */
static ClientContextRef NationWarFieldKiller(ServerContextRef Server, RTMobRef Mob, UInt8 Owner, RTCharacterRef* OutCharacter) {
    if (!Mob || !Mob->KilledBy.Serial) return NULL;
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarFieldClientAt(Server, Index);
        if (!Client || Client->CharacterEntity.Serial != Mob->KilledBy.Serial) continue;
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!Character || (Character->Nation != 1 && Character->Nation != 2) || Character->Nation == Owner ||
            Character->Info.Position.WorldID != FieldWorldID) return NULL;
        *OutCharacter = Character;
        return Client;
    }
    return NULL;
}

static Void NationWarFieldAwardKill(ServerContextRef Server, RTMobRef Mob, UInt8 Owner, Int32 Points, const Char* Action) {
    RTCharacterRef Character = NULL;
    ClientContextRef Client = NationWarFieldKiller(Server, Mob, Owner, &Character);
    if (Client) NationWarRosterAward(Server, Client, Character, Points, false, Action);
    /* Aqui, e nao ao nascer: a captura pode refazer a Barreira antes de esta volta premiar quem a quebrou */
    if (Mob) Mob->KilledBy = kEntityNull;
}

Void NationWarFieldSendState(ServerContextRef Server, ClientContextRef Client) {
    if (!FieldActive || !Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    NationWarFieldSendOwners(Server, Client);
    NationWarFieldSendNationScore(Server, Client);
    NationWarFieldSendPoints(Server, Client, NationWarFieldClientNation(Server, Client), 0, 0);
}

static Void NationWarFieldBroadcastState(ServerContextRef Server) {
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarFieldClientAt(Server, Index);
        if (Client) NationWarFieldSendState(Server, Client);
    }
}

Void NationWarFieldFillParticipants(ServerContextRef Server, UInt32* OutParticipants, Int32* OutVacancies) {
    /* Participantes por nacao: quem esta no mapa do lobby ou da guerra deste canal */
    UInt32 Count[3] = { 0 };
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Other = NationWarFieldClientAt(Server, Index);
        UInt8 Nation = Other ? NationWarFieldClientNation(Server, Other) : 0;
        if (Nation == 1 || Nation == 2) Count[Nation]++;
    }
    for (UInt8 Nation = 1; Nation <= 2; Nation++) Count[Nation] += (UInt32)NationWarBotsCount(Nation);
    Int32 Max = MAX(1, Server->Config->NationWar.MaxPlayersPerNation);
    for (Int32 Index = 0; Index < 2; Index++) {
        OutParticipants[Index] = Count[Index + 1];
        OutVacancies[Index] = MAX(0, Max - (Int32)Count[Index + 1]);
    }
}

Void NationWarFieldSendScore(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Server->ClientSocket || !Client || !Client->Connection || !FortCount) return;
    if (Client->Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) return;
    UInt32 Participants[2];
    Int32 Vacancies[2];
    NationWarFieldFillParticipants(Server, Participants, Vacancies);
    S2C_DATA_NFY_WAR_SCORE* Packet = PacketInit(S2C_DATA_NFY_WAR_SCORE);
    Packet->Command = S2C_NFY_WAR_SCORE;
    memcpy(Packet->Participants, Participants, sizeof(Participants));
    memcpy(Packet->Vacancies, Vacancies, sizeof(Vacancies));
    Packet->Nation = 0; /* so o placar; as linhas de jogador saem do NationWarRoster.c */
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

Void NationWarFieldBroadcastScore(ServerContextRef Server) {
    if (!Server || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarFieldClientAt(Server, Index);
        if (Client) NationWarFieldSendScore(Server, Client);
    }
}

static Void NationWarFieldLoadBases(ServerContextRef Server, RTWorldRef World) {
    Int32 Created = 0;
    for (Int32 Index = 0; World->WorldIndex == NATION_WAR_FIELD_WORLD &&
        Index < (Int32)(sizeof(kNationWarBaseMobs) / sizeof(kNationWarBaseMobs[0])); Index++) {
        const NationWarBaseMob* Info = &kNationWarBaseMobs[Index];
        NationWarBase* Base = &Bases[Info->FortID - 1];
        Int32 MobIndex = NationWarFieldCreateMob(Server->Runtime, World, Info->Mmid, Info->Species, Info->X, Info->Y, 1);
        if (MobIndex < 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR base %d: mob %d species %d not created", Info->FortID, Info->Mmid, Info->Species);
            continue;
        }
        Created++;
        if (Info->Species == NATION_WAR_INSIGNIA) Base->InsigniaMobIndex = MobIndex;
        else if (Base->GateCount < NATION_WAR_BASE_MAX_GATES) Base->GateMobIndex[Base->GateCount++] = MobIndex;
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bases loaded: mobs=%d gates=%d+%d gate_respawn=%d s", Created, Bases[0].GateCount,
        Bases[1].GateCount, GateRespawnSeconds);
}

static Void NationWarFieldResetBases(Void) {
    memset(Bases, 0, sizeof(Bases));
    for (Int32 Index = 0; Index < 2; Index++) {
        Bases[Index].FortID = Index + 1;
        Bases[Index].Owner = (UInt8)(Index + 1);
        Bases[Index].Points = 5000; /* War.enc point das duas bases */
        Bases[Index].InsigniaMobIndex = -1;
    }
}

Void NationWarFieldLoad(ServerContextRef Server, Int32 WarMapID, Int32 WorldID) {
    memset(Forts, 0, sizeof(Forts));
    FortCount = 0;
    NationWarFieldResetBases();
    FieldActive = false;
    memset(NationScore, 0, sizeof(NationScore));
    memset(NationPoints, 0, sizeof(NationPoints));
    FieldWorldID = WorldID;
    if (!Server || !Server->Runtime || WarMapID <= 0 || WorldID <= 0) return;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, WorldID);
    if (!World) return;

    Char Path[MAX_PATH];
    PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "War.enc", Path);
    Archive Data;
    if (!ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
        ArchiveUnload(&Data);
        LogMessageFormat(LOG_LEVEL_WARNING, "NATION_WAR field: %s not readable, no fortresses", Path);
        return;
    }
    NationWarFieldApplyStats(Server, WarMapID);
    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_war.war");
    for (ArchiveIterator* Map = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "war_map") : NULL;
        Map; Map = ArchiveQueryNodeIteratorNext(&Data, Map)) {
        Int32 MapID = 0;
        if (!ParseAttributeInt32(&Data, Map->Index, "warmap_id", &MapID) || MapID != WarMapID) continue;
        for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Data, Map->Index, "fortress");
            Row && FortCount < NATION_WAR_MAX_FORTS; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
            Int32 FortID = 0, Type = -1, Points = 0, X = 0, Y = 0, GuardID = 0, BarrierID = 0, GuardPoint = 0;
            Int64 GuardAlz = 0;
            if (!ParseAttributeInt32(&Data, Row->Index, "fort_id", &FortID) ||
                !ParseAttributeInt32(&Data, Row->Index, "fort_type", &Type) || Type != 1 ||
                !ParseAttributeInt32(&Data, Row->Index, "point", &Points) ||
                !ParseAttributeInt32(&Data, Row->Index, "coreflag_x", &X) ||
                !ParseAttributeInt32(&Data, Row->Index, "coreflag_y", &Y) ||
                !ParseAttributeInt32(&Data, Row->Index, "guard_mmid", &GuardID) ||
                !ParseAttributeInt32(&Data, Row->Index, "barrier_mmid", &BarrierID) ||
                !ParseAttributeInt32(&Data, Row->Index, "guard_point", &GuardPoint) ||
                !ParseAttributeInt64(&Data, Row->Index, "guard_alz", &GuardAlz)) continue;
            NationWarFort* Fort = &Forts[FortCount];
            memset(Fort, 0, sizeof(*Fort));
            Fort->FortID = FortID;
            Fort->Points = Points;
            Fort->X = X;
            Fort->Y = Y;
            Fort->GuardPoint = MAX(0, GuardPoint);
            Fort->GuardAlz = MAX(0, GuardAlz);
            Fort->GuardSpecies = Points >= 3000 ? 897 : Points >= 2000 ? 898 : 899;
            snprintf(Fort->Name, sizeof(Fort->Name), "Fortaleza %d", FortID);
            Fort->GuardMobIndex = NationWarFieldCreateMob(Server->Runtime, World, GuardID, Fort->GuardSpecies, X, Y, 3);
            /* barrier_mmid 0 = mapa sem Barreira (Memoria Chrysos) */
            Fort->BarrierMobIndex = BarrierID > 0 ?
                NationWarFieldCreateMob(Server->Runtime, World, BarrierID, NATION_WAR_BARRIER, X, Y, 1) : -1;
            /* A Barreira nao recebe dano enquanto o Guardiao estiver de pe (RTWorldMobIsImmune) */
            if (Fort->GuardMobIndex >= 0 && Fort->BarrierMobIndex >= 0) {
                if (World->ImmuneLinkCount < RUNTIME_WORLD_MAX_IMMUNE_LINK_COUNT) {
                    World->ImmuneLinks[World->ImmuneLinkCount].GuardIndex = GuardID;
                    World->ImmuneLinks[World->ImmuneLinkCount].TargetIndex = BarrierID;
                    World->ImmuneLinkCount++;
                } else {
                    LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR fortress %d: no room for the barrier immunity link", FortID);
                }
            }
            FortCount++;
        }
        break;
    }
    ArchiveUnload(&Data);
    NationWarFieldLoadNames(Server, WarMapID);
    NationWarFieldLoadBases(Server, World);
    NationWarLegacyLoad(Server, WorldID);
    NationWarTowerLoad(Server, WarMapID, WorldID);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR field loaded: warmap=%d world=%d fortresses=%d hp_percent=%d",
        WarMapID, WorldID, FortCount, Server->Config->NationWar.MobHpPercent);
}

Void NationWarFieldStart(ServerContextRef Server) {
    for (Int32 Nation = 1; Nation <= 2; Nation++) {
        NationScore[Nation] = NATION_WAR_START_SCORE;
        NationPoints[Nation] = NATION_WAR_START_POINTS;
        GuardiansBy[Nation] = 0;
        KillsBy[Nation] = 0;
    }
    for (Int32 Index = 0; Index < FortCount; Index++) {
        NationWarFort* Fort = &Forts[Index];
        RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
        RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
        /* !war start no meio de uma guerra: tira os que ainda estao de pe com a cor antiga */
        NationWarFieldDespawnMob(Server, Guard);
        NationWarFieldDespawnMob(Server, Barrier);
        Fort->Owner = 0;
        Fort->LastHP = 0;
        Fort->AttackNoticeAt = 0;
        Fort->AttackedAt = 0;
        Fort->GuardAlive = Fort->BarrierAlive = false;
        /* Neutra: so a Barreira. O Guardiao nasce com a captura, junto com a Barreira da nacao que capturou. Mapa sem Barreira comeca com o Guardiao. */
        NationWarFieldSpawnMob(Barrier ? Barrier : Guard, 0);
    }
    for (Int32 Index = 0; Index < 2; Index++) {
        NationWarBase* Base = &Bases[Index];
        Base->Owner = (UInt8)Base->FortID;
        Base->InsigniaAlive = false;
        Base->InsigniaSpawnAt = 0;
        Base->LastHP = 0;
        Base->AttackNoticeAt = 0;
        Base->AttackedAt = 0;
        RTMobRef Insignia = NationWarFieldMob(Server, Base->InsigniaMobIndex);
        NationWarFieldDespawnMob(Server, Insignia);
        NationWarFieldSpawnMob(Insignia, Base->Owner);
        for (Int32 Gate = 0; Gate < Base->GateCount; Gate++) {
            RTMobRef Mob = NationWarFieldMob(Server, Base->GateMobIndex[Gate]);
            Base->GateAlive[Gate] = false;
            Base->GateSpawnAt[Gate] = 0;
            NationWarFieldDespawnMob(Server, Mob);
            NationWarFieldSpawnMob(Mob, Base->Owner);
        }
    }
    FieldActive = FortCount > 0;
    FieldReportAt = 1; /* o Update troca pelo horario real e registra 3 s depois */
    FieldRegenAt = 0;
    FieldOwnersAt = 0;
    NationWarLegacyStart(Server);
    NationWarTowerStart(Server);
    NationWarFieldBroadcastScore(Server);
    NationWarFieldBroadcastState(Server);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR field started: fortresses=%d", FortCount);
}

Void NationWarFieldStop(ServerContextRef Server) {
    if (!FieldActive) return;
    for (Int32 Index = 0; Index < FortCount; Index++) {
        NationWarFieldDespawnMob(Server, NationWarFieldMob(Server, Forts[Index].GuardMobIndex));
        NationWarFieldDespawnMob(Server, NationWarFieldMob(Server, Forts[Index].BarrierMobIndex));
        Forts[Index].GuardAlive = Forts[Index].BarrierAlive = false;
    }
    for (Int32 Index = 0; Index < 2; Index++) {
        NationWarFieldDespawnMob(Server, NationWarFieldMob(Server, Bases[Index].InsigniaMobIndex));
        Bases[Index].InsigniaAlive = false;
        Bases[Index].InsigniaSpawnAt = 0;
        for (Int32 Gate = 0; Gate < Bases[Index].GateCount; Gate++) {
            NationWarFieldDespawnMob(Server, NationWarFieldMob(Server, Bases[Index].GateMobIndex[Gate]));
            Bases[Index].GateAlive[Gate] = false;
            Bases[Index].GateSpawnAt[Gate] = 0;
        }
    }
    NationWarTowerStop(Server);
    NationWarLegacyStop(Server);
    FieldActive = false;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR field stopped: Capella=%d Procyon=%d", NationScore[1], NationScore[2]);
}

Void NationWarFieldStatus(ServerContextRef Server, ClientContextRef Client) {
    if (!Server || !Client) return;
    static const Char* Owners[] = { "neutra", "Capella", "Procyon" };
    Char Line[192];
    snprintf(Line, sizeof(Line), "Fortalezas: %d, ativas=%d. Placar Capella %d x %d Procyon. Pontos de guerra %d x %d.", FortCount,
        (Int32)FieldActive, NationScore[1], NationScore[2], NationPoints[1], NationPoints[2]);
    GMSendNotice(Server, Client, Line);
    for (Int32 Index = 0; Index < 2; Index++) {
        NationWarBase* Base = &Bases[Index];
        RTMobRef Insignia = NationWarFieldMob(Server, Base->InsigniaMobIndex);
        Int32 GatesUp = 0;
        for (Int32 Gate = 0; Gate < Base->GateCount; Gate++) {
            RTMobRef Mob = NationWarFieldMob(Server, Base->GateMobIndex[Gate]);
            if (Mob && RTMobIsAlive(Mob)) GatesUp++;
        }
        snprintf(Line, sizeof(Line), "Base de %s, dona %s: insignia=%lld HP, portoes de pe=%d de %d", Owners[Base->FortID], Owners[Base->Owner],
            Insignia && RTMobIsAlive(Insignia) ? (long long)Insignia->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] : 0LL, GatesUp, Base->GateCount);
        GMSendNotice(Server, Client, Line);
    }
    for (Int32 Index = 0; Index < FortCount; Index++) {
        NationWarFort* Fort = &Forts[Index];
        RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
        RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
        snprintf(Line, sizeof(Line), "%s (%d,%d) %s: barreira=%lld HP, guardiao=%lld HP em (%d,%d)",
            Fort->Name, Fort->X, Fort->Y, Owners[Fort->Owner <= 2 ? Fort->Owner : 0],
            Barrier && RTMobIsAlive(Barrier) ? (long long)Barrier->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] : 0LL,
            Guard && RTMobIsAlive(Guard) ? (long long)Guard->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] : 0LL,
            Guard ? Guard->Movement.PositionCurrent.X : 0, Guard ? Guard->Movement.PositionCurrent.Y : 0);
        GMSendNotice(Server, Client, Line);
    }
}

Bool NationWarFieldIsActive(Void) {
    return FieldActive;
}

UInt8 NationWarFieldCalledWinner(Void) {
    if (!FieldActive) return 0;
    /* War_Default [Score] MaxScore: a nacao que alcanca a pontuacao maxima vence na hora (help_id 170) */
    if (NationScore[1] != NationScore[2] && (NationScore[1] >= NATION_WAR_MAX_SCORE || NationScore[2] >= NATION_WAR_MAX_SCORE)) {
        return NationScore[1] > NationScore[2] ? 1 : 2;
    }
    Int32 Owned[3] = { 0 };
    for (Int32 Index = 0; Index < 2; Index++) if (Bases[Index].Owner <= 2) Owned[Bases[Index].Owner]++;
    for (Int32 Index = 0; Index < FortCount; Index++) if (Forts[Index].Owner <= 2) Owned[Forts[Index].Owner]++;
    if (Owned[1] && Owned[2]) return 0;
    return Owned[1] ? 1 : Owned[2] ? 2 : 0;
}

UInt8 NationWarFieldFortOwner(Int32 FortID) {
    for (Int32 Index = 0; Index < 2; Index++) if (Bases[Index].FortID == FortID) return Bases[Index].Owner;
    for (Int32 Index = 0; Index < FortCount; Index++) if (Forts[Index].FortID == FortID) return Forts[Index].Owner;
    return 0;
}

/* ---- o que os bots enxergam (NationWarBots.c) ---- */

Int32 NationWarFieldPointCount(Void) {
    return FortCount ? FortCount + 2 : 0;
}

Bool NationWarFieldPoint(ServerContextRef Server, Int32 Index, NationWarPoint* Out) {
    memset(Out, 0, sizeof(*Out));
    if (!FieldActive || Index < 0 || Index >= NationWarFieldPointCount()) return false;
    Int64 AttackedAt = 0;
    if (Index < 2) {
        const NationWarBase* Base = &Bases[Index];
        RTMobRef Insignia = NationWarFieldMob(Server, Base->InsigniaMobIndex);
        Out->FortID = Base->FortID;
        Out->IsBase = true;
        Out->Owner = Base->Owner;
        Out->X = kNationWarBaseMobs[Index].X;
        Out->Y = kNationWarBaseMobs[Index].Y;
        Out->Target = Insignia && RTMobIsAlive(Insignia) ? Insignia : NULL;
        AttackedAt = Base->AttackedAt;
    } else {
        const NationWarFort* Fort = &Forts[Index - 2];
        RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
        RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
        Out->FortID = Fort->FortID;
        Out->Owner = Fort->Owner;
        Out->X = Fort->X;
        Out->Y = Fort->Y;
        /* O Guardiao primeiro: a Barreira nao recebe dano com ele de pe */
        Out->Target = Guard && RTMobIsAlive(Guard) ? Guard : Barrier && RTMobIsAlive(Barrier) ? Barrier : NULL;
        Out->CanCapture = !NationWarFieldMobIsUp(Guard) && !NationWarFieldMobIsUp(Barrier);
        AttackedAt = Fort->AttackedAt;
    }
    Out->Attacked = AttackedAt && FieldNow - AttackedAt <= NATION_WAR_ATTACK_NOTICE_SECONDS;
    return true;
}

/* War.enc war_mission 2..9, iguais nos sete mapas da Tierra Gloriosa: as celulas que cada portao fecha */
Int32 NationWarFieldGateCell(Int32 X, Int32 Y, Int32* OutMmid) {
    static const struct { Int32 FortID; Int32 Mmid; Int32 X0; Int32 Y0; Int32 X1; Int32 Y1; } Gates[] = {
        { 1, 2, 191, 211, 191, 216 }, { 1, 3, 211, 191, 216, 191 }, { 1, 6, 177, 239, 177, 242 }, { 1, 7, 239, 177, 242, 177 },
        { 2, 4, 64, 39, 64, 44 }, { 2, 5, 39, 64, 44, 64 }, { 2, 8, 78, 13, 78, 16 }, { 2, 9, 13, 78, 16, 78 },
    };
    for (Int32 Index = 0; Index < (Int32)(sizeof(Gates) / sizeof(Gates[0])); Index++) {
        if (X < Gates[Index].X0 || X > Gates[Index].X1 || Y < Gates[Index].Y0 || Y > Gates[Index].Y1) continue;
        if (OutMmid) *OutMmid = Gates[Index].Mmid;
        return Gates[Index].FortID;
    }
    return 0;
}

RTMobRef NationWarFieldClosedGate(ServerContextRef Server, Int32 X, Int32 Y, UInt8 Nation) {
    Int32 Mmid = 0;
    if (!NationWarFieldGateCell(X, Y, &Mmid)) return NULL;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, FieldWorldID);
    RTMobRef Gate = World ? RTWorldGetMob(Server->Runtime, World, (UInt32)Mmid) : NULL;
    return Gate && RTMobIsAlive(Gate) && !RTMobIsWarAlly(Gate, Nation) ? Gate : NULL;
}

Int32 NationWarFieldNationPoints(UInt8 Nation) {
    return Nation == 1 || Nation == 2 ? NationPoints[Nation] : 0;
}

Bool NationWarFieldSpendPoints(ServerContextRef Server, UInt8 Nation, Int32 Amount) {
    if ((Nation != 1 && Nation != 2) || Amount < 0 || NationPoints[Nation] < Amount) return false;
    NationPoints[Nation] -= Amount;
    NationWarFieldBroadcastPoints(Server, Nation, -Amount, 0);
    return true;
}

Bool NationWarFieldSpendAlz(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int64 Amount) {
    if (Amount < 0 || Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < (UInt64)Amount) return false;
    Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= (UInt64)Amount;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_INSTANT;
    S2C_DATA_NFY_WAR_ALZ* Packet = PacketInit(S2C_DATA_NFY_WAR_ALZ);
    Packet->Command = S2C_NFY_WAR_ALZ;
    Packet->Delta = -Amount;
    Packet->Alz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
    NationWarRosterAddExpense(Client->CharacterDatabaseID, Amount);
    return true;
}

Void NationWarFieldCountKill(UInt8 Nation) {
    if (FieldActive && (Nation == 1 || Nation == 2)) KillsBy[Nation]++;
}

Void NationWarFieldSummary(UInt8 Nation, NationWarSummary* Out) {
    memset(Out, 0, sizeof(*Out));
    if (Nation != 1 && Nation != 2) return;
    Out->Score = NationScore[Nation];
    Out->GuardiansDestroyed = GuardiansBy[Nation];
    Out->EnemiesDefeated = KillsBy[Nation];
    for (Int32 Index = 0; Index < 2; Index++) if (Bases[Index].Owner == Nation) Out->Headquarters++;
    for (Int32 Index = 0; Index < FortCount; Index++) if (Forts[Index].Owner == Nation) Out->Fortresses++;
    NationWarTowerCount(Nation, &Out->TowersDestroyed, &Out->TowersLeft);
}

Int32 NationWarFieldScore(UInt8 Nation) {
    return Nation == 1 || Nation == 2 ? NationScore[Nation] : 0;
}

/* Fortaleza do pedido, se o personagem pode mexer no Nucleo dela: vivo, com nacao, no mapa da guerra e perto do Nucleo */
static NationWarFort* NationWarFieldReachableFort(ServerContextRef Server, RTCharacterRef Character, Int32 FortID) {
    if (!FieldActive || !Server || !Server->Runtime || !Character || (Character->Nation != 1 && Character->Nation != 2)) return NULL;
    if (!RTCharacterIsAlive(Server->Runtime, Character) || Character->Info.Position.WorldID != FieldWorldID) return NULL;
    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
    for (Int32 Index = 0; Index < FortCount; Index++) {
        NationWarFort* Fort = &Forts[Index];
        if (Fort->FortID != FortID) continue;
        Int32 DX = ABS((Int32)Character->Movement.PositionCurrent.X - Fort->X);
        Int32 DY = ABS((Int32)Character->Movement.PositionCurrent.Y - Fort->Y);
        return MAX(DX, DY) <= NATION_WAR_CORE_REACH ? Fort : NULL;
    }
    return NULL;
}

Int32 NationWarFieldCapture(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID) {
    NationWarFort* Fort = NationWarFieldReachableFort(Server, Character, FortID);
    if (!Fort) return NATION_WAR_CORE_FORBIDDEN;
    UInt8 Nation = Character->Nation;
    if (Fort->Owner == Nation) return NATION_WAR_CORE_NATION;
    RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
    RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
    if (NationWarFieldMobIsUp(Barrier)) return NATION_WAR_CORE_BUSY;
    /* Fortaleza de uma nacao: o Guardiao dela tambem prende o Nucleo */
    if (NationWarFieldMobIsUp(Guard)) return NATION_WAR_CORE_BUSY;

    UInt8 Previous = Fort->Owner;
    Fort->Owner = Nation;
    Fort->AttackedAt = 0; /* o ataque era contra a dona antiga: sem isto os bots ficavam "defendendo" o que acabaram de tomar */
    NationWarTowerOnFortLost(Server, Fort->FortID);
    /* A captura ja protege a fortaleza: Guardiao e Barreira da nacao que capturou */
    NationWarFieldSpawnMob(Guard, Nation);
    NationWarFieldSpawnMob(Barrier, Nation);
    /* A antiga acabou de cair e usa o mesmo indice: espera o SpwnInterval oficial (1 s) para o cliente terminar de tira-la */
    if (Barrier) Barrier->EventSpawnTimestamp += NATION_WAR_BARRIER_DELAY_MS;
    NationScore[Nation] += Fort->Points;
    /* "{0} ponto(s) perdidos apos a fortaleza ser dominada pela Nacao oposta" (var_msg 337) */
    if (Previous == 1 || Previous == 2) NationScore[Previous] = MAX(0, NationScore[Previous] - Fort->Points);
    NationWarFieldBroadcastState(Server);
    NationWarLegacyOnCapture(Server, Fort->FortID, Nation);
    NationWarRosterAward(Server, Client, Character, WAR_SCORE_CAPTURE, false, "capturar o Nucleo do Legado");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR fortress %d captured: character=%d nation=%u previous=%u points=%d Capella=%d Procyon=%d",
        Fort->FortID, Client ? Client->CharacterDatabaseID : 0, (UInt32)Nation, (UInt32)Previous, Fort->Points, NationScore[1], NationScore[2]);
    return NATION_WAR_CORE_OK;
}

Int32 NationWarFieldCreateBarrier(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID) {
    NationWarFort* Fort = NationWarFieldReachableFort(Server, Character, FortID);
    if (!Fort || Fort->Owner != Character->Nation) return NATION_WAR_CORE_NATION;
    RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
    if (!Barrier) return NATION_WAR_CORE_NATION;
    if (NationWarFieldMobIsUp(Barrier)) return NATION_WAR_CORE_BUSY;
    NationWarFieldSpawnMob(Barrier, Fort->Owner);
    NationWarRosterAward(Server, Client, Character, WAR_SCORE_BARRIER_BUILT, true, "criar a Barreira do Legado");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR fortress %d barrier created: character=%d nation=%u", Fort->FortID,
        Client->CharacterDatabaseID, (UInt32)Fort->Owner);
    return NATION_WAR_CORE_OK;
}

Int32 NationWarFieldCreateGuardian(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 FortID, Bool PayAlz) {
    NationWarFort* Fort = NationWarFieldReachableFort(Server, Character, FortID);
    if (!Fort || Fort->Owner != Character->Nation) return NATION_WAR_CORE_NATION;
    RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
    RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
    if (!Guard) return NATION_WAR_CORE_NATION;
    if (NationWarFieldMobIsUp(Guard)) return NATION_WAR_CORE_BUSY;
    if (Barrier && !NationWarFieldMobIsUp(Barrier)) return NATION_WAR_CORE_NO_BARRIER;
    if (PayAlz) {
        if (!NationWarFieldSpendAlz(Server, Client, Character, Fort->GuardAlz)) return NATION_WAR_CORE_NO_ALZ;
    } else {
        /* Pontos de guerra: so o lider do grupo (msg 799 e 871) */
        if (!Client->PartyID || Client->PartyLeaderIndex != (UInt32)Client->CharacterIndex) return NATION_WAR_CORE_FORBIDDEN;
        if (!NationWarFieldSpendPoints(Server, Fort->Owner, Fort->GuardPoint)) return NATION_WAR_CORE_NO_POINTS;
    }
    NationWarFieldSpawnMob(Guard, Fort->Owner);
    NationWarRosterAward(Server, Client, Character, WAR_SCORE_GUARDIAN_SPAWN, true, "chamar o Guardiao do Legado");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR fortress %d guardian created: character=%d nation=%u alz=%lld points=%d", Fort->FortID,
        Client->CharacterDatabaseID, (UInt32)Fort->Owner, PayAlz ? (long long)Fort->GuardAlz : 0LL, PayAlz ? 0 : Fort->GuardPoint);
    return NATION_WAR_CORE_OK;
}

/* War_Default [Point]: a cada 3 minutos, 500/200/100 pontos de guerra por fortaleza grande/media/pequena */
static Void NationWarFieldRegenPoints(ServerContextRef Server) {
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        Int32 Gain = 0;
        for (Int32 Index = 0; Index < FortCount; Index++) {
            if (Forts[Index].Owner != Nation) continue;
            Gain += NationWarFieldSizePoints(&Forts[Index]);
        }
        if (!Gain) continue;
        NationPoints[Nation] += Gain;
        NationWarFieldBroadcastPoints(Server, Nation, Gain, 7);
    }
}

/* Aviso de ataque (S2C 655): o HP caiu desde a ultima volta; quem ataca e o primeiro da lista de alvos do monstro */
static Void NationWarFieldNotifyAttack(ServerContextRef Server, Int32 FortID, RTMobRef* Mobs, Int32 MobCount, Int64* LastHP,
    Int64* NoticeAt, Int64* AttackedAt, Int64 Now) {
    Int64 HP = 0;
    UInt8 Attacker = 0;
    for (Int32 Index = 0; Index < MobCount; Index++) {
        RTMobRef Mob = Mobs[Index];
        if (!Mob || !RTMobIsAlive(Mob)) continue;
        HP += Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
        for (Int32 Target = 0; Target < Mob->Aggro.Count && !Attacker; Target++) {
            if (Mob->Aggro.ReceivedDamage[Target] <= 0) continue;
            RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Mob->Aggro.Entities[Target]);
            if (Character && (Character->Nation == 1 || Character->Nation == 2)) Attacker = Character->Nation;
        }
    }
    Bool Attacked = HP > 0 && HP < *LastHP;
    *LastHP = HP;
    if (Attacked && Attacker) *AttackedAt = Now;
    if (!Attacked || !Attacker || Now < *NoticeAt) return;
    *NoticeAt = Now + NATION_WAR_ATTACK_NOTICE_SECONDS;
    for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = NationWarFieldClientAt(Server, Index);
        if (!Client) continue;
        S2C_DATA_NFY_WAR_FORT_ATTACKED* Packet = PacketInit(S2C_DATA_NFY_WAR_FORT_ATTACKED);
        Packet->Command = S2C_NFY_WAR_FORT_ATTACKED;
        Packet->FortID = FortID;
        Packet->AttackerNation = Attacker;
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
}

/* A Insignia caiu: so a nacao inimiga a atinge, entao a base passa para a outra. Os portoes de pe voltam na hora com a cor da nova dona. */
static Void NationWarFieldBaseTaken(ServerContextRef Server, NationWarBase* Base, Int64 Now) {
    UInt8 Previous = Base->Owner;
    UInt8 Nation = Previous == 1 ? 2 : 1;
    Base->Owner = Nation;
    Base->AttackedAt = 0;
    Base->InsigniaSpawnAt = Now + NATION_WAR_INSIGNIA_RESPAWN_SECONDS;
    for (Int32 Gate = 0; Gate < Base->GateCount; Gate++) {
        RTMobRef Mob = NationWarFieldMob(Server, Base->GateMobIndex[Gate]);
        if (!Mob || !NationWarFieldMobIsUp(Mob)) continue; /* quebrado: volta no tempo dele */
        NationWarFieldDespawnMob(Server, Mob);
        NationWarFieldSpawnMob(Mob, Nation);
        Base->GateAlive[Gate] = false;
    }
    NationWarTowerOnFortLost(Server, Base->FortID);
    NationScore[Nation] += Base->Points;
    NationScore[Previous] = MAX(0, NationScore[Previous] - Base->Points);
    NationWarFieldBroadcastState(Server);
    NationWarLegacyOnCapture(Server, Base->FortID, Nation);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR base %d taken: nation=%u previous=%u points=%d Capella=%d Procyon=%d", Base->FortID,
        (UInt32)Nation, (UInt32)Previous, Base->Points, NationScore[1], NationScore[2]);
}

static Void NationWarFieldUpdateBases(ServerContextRef Server, Int64 Now) {
    for (Int32 Index = 0; Index < 2; Index++) {
        NationWarBase* Base = &Bases[Index];
        RTMobRef Mobs[1 + NATION_WAR_BASE_MAX_GATES] = { NationWarFieldMob(Server, Base->InsigniaMobIndex) };
        for (Int32 Gate = 0; Gate < Base->GateCount; Gate++) {
            RTMobRef Mob = Mobs[1 + Gate] = NationWarFieldMob(Server, Base->GateMobIndex[Gate]);
            if (!Mob) continue;
            Bool Alive = RTMobIsAlive(Mob);
            if (Base->GateAlive[Gate] && !Alive) {
                Base->GateSpawnAt[Gate] = Now + GateRespawnSeconds;
                NationWarFieldAwardKill(Server, Mob, Base->Owner, WAR_SCORE_GATE_DESTROYED, "quebrar o Portao de Guerra");
                LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR base %d gate %u broken, back in %d s", Base->FortID,
                    (UInt32)Mob->ID.EntityIndex, GateRespawnSeconds);
            }
            Base->GateAlive[Gate] = Alive;
            if (Base->GateSpawnAt[Gate] && Now >= Base->GateSpawnAt[Gate]) {
                Base->GateSpawnAt[Gate] = 0;
                NationWarFieldSpawnMob(Mob, Base->Owner);
            }
        }
        if (Mobs[0]) {
            Bool Alive = RTMobIsAlive(Mobs[0]);
            Bool Fell = Base->InsigniaAlive && !Alive;
            Base->InsigniaAlive = Alive;
            if (Fell) {
                NationWarFieldAwardKill(Server, Mobs[0], Base->Owner, WAR_SCORE_INSIGNIA_DESTROYED, "destruir a Insignia do Sabio");
                NationWarFieldBaseTaken(Server, Base, Now);
            } else if (Base->InsigniaSpawnAt && Now >= Base->InsigniaSpawnAt) {
                Base->InsigniaSpawnAt = 0;
                NationWarFieldSpawnMob(Mobs[0], Base->Owner);
            }
        }
        NationWarFieldNotifyAttack(Server, Base->FortID, Mobs, 1 + Base->GateCount, &Base->LastHP, &Base->AttackNoticeAt,
            &Base->AttackedAt, Now);
    }
}

Void NationWarFieldUpdate(ServerContextRef Server, Int64 Now) {
    if (!FieldActive) return;
    FieldNow = Now;
    if (FieldReportAt == 1) FieldReportAt = Now + 3;
    Bool Report = FieldReportAt > 1 && Now >= FieldReportAt;
    if (Report) FieldReportAt = 0;

    if (!FieldRegenAt) FieldRegenAt = Now + NATION_WAR_REGEN_SECONDS;
    if (Now >= FieldRegenAt) {
        FieldRegenAt = Now + NATION_WAR_REGEN_SECONDS;
        NationWarFieldRegenPoints(Server);
    }

    for (Int32 Index = 0; Index < FortCount; Index++) {
        NationWarFort* Fort = &Forts[Index];
        RTMobRef Barrier = NationWarFieldMob(Server, Fort->BarrierMobIndex);
        RTMobRef Guard = NationWarFieldMob(Server, Fort->GuardMobIndex);
        Bool BarrierAlive = Barrier && RTMobIsAlive(Barrier);
        Bool GuardAlive = Guard && RTMobIsAlive(Guard);
        if (Report) {
            LogMessageFormat(LOG_LEVEL_CONNECTION,
                "NATION_WAR fortress %d %s at (%d,%d): barrier mob=%u alive=%d pos=(%d,%d) guard mob=%u species=%d alive=%d pos=(%d,%d)",
                Fort->FortID, Fort->Name, Fort->X, Fort->Y, Barrier ? (UInt32)Barrier->ID.EntityIndex : 0, (Int32)BarrierAlive,
                Barrier ? Barrier->Movement.PositionCurrent.X : 0, Barrier ? Barrier->Movement.PositionCurrent.Y : 0,
                Guard ? (UInt32)Guard->ID.EntityIndex : 0, Fort->GuardSpecies, (Int32)GuardAlive,
                Guard ? Guard->Movement.PositionCurrent.X : 0, Guard ? Guard->Movement.PositionCurrent.Y : 0);
        }
        /* O Guardiao fica junto do Nucleo: quem o atrai para longe o faz voltar (IsReturning ignora alvos ate chegar) */
        if (GuardAlive && !Guard->IsReturning) {
            Int32 DX = ABS((Int32)Guard->Movement.PositionCurrent.X - (Int32)Guard->Home.X);
            Int32 DY = ABS((Int32)Guard->Movement.PositionCurrent.Y - (Int32)Guard->Home.Y);
            if (MAX(DX, DY) > NATION_WAR_GUARD_LEASH) Guard->IsReturning = true;
        }
        if (Fort->GuardAlive && !GuardAlive) {
            /* So a nacao inimiga atinge o Guardiao */
            if (Fort->Owner == 1 || Fort->Owner == 2) {
                RTCharacterRef Killer = NULL;
                ClientContextRef Client = NationWarFieldKiller(Server, Guard, Fort->Owner, &Killer);
                GuardiansBy[3 - Fort->Owner]++;
                NationWarFieldAwardNation(Server, Client, (UInt8)(3 - Fort->Owner), NationWarFieldSizePoints(Fort), 5);
            }
            NationWarFieldAwardKill(Server, Guard, Fort->Owner, WAR_SCORE_GUARDIAN_DESTROYED, "derrotar o Guardiao do Legado");
            LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR fortress %d guardian defeated: barrier=%d", Fort->FortID, (Int32)BarrierAlive);
        }
        if (Fort->BarrierAlive && !BarrierAlive) {
            /* Dona 0: quem quebrou pode ja ter capturado antes desta volta, e a dona passou a ser a nacao dele */
            NationWarFieldAwardKill(Server, Barrier, 0, WAR_SCORE_BARRIER_DESTROYED, "destruir a Barreira do Legado");
            LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR fortress %d barrier broken: guardian=%d", Fort->FortID, (Int32)GuardAlive);
        }
        Fort->GuardAlive = GuardAlive;
        Fort->BarrierAlive = BarrierAlive;
        RTMobRef Mobs[2] = { Guard, Barrier };
        NationWarFieldNotifyAttack(Server, Fort->FortID, Mobs, 2, &Fort->LastHP, &Fort->AttackNoticeAt, &Fort->AttackedAt, Now);
    }
    NationWarFieldUpdateBases(Server, Now);
    NationWarTowerUpdate(Server);
    NationWarLegacyUpdate(Server);

    /* Donos repetidos de tempo em tempo: o cliente zera a lista ao carregar o mapa e pode perder a da entrada */
    if (Now >= FieldOwnersAt) {
        FieldOwnersAt = Now + NATION_WAR_OWNERS_REFRESH_SECONDS;
        for (Int32 Index = 0; Server->ClientSocket && Index < Server->ClientSocket->Connections.Count; Index++) {
            ClientContextRef Client = NationWarFieldClientAt(Server, Index);
            if (Client) NationWarFieldSendOwners(Server, Client);
        }
    }
}
