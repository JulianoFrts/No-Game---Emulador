#include "NationWar.h"
#include "ClientProtocol.h"
#include "ClientProcedures.h"
#include "ClientSocket.h"
#include "GMCommands.h"
#include "Notification.h"
#include "CoreLib/Archive.h"
#include <stddef.h>
#include <string.h>

/* Missao de Guerra: Torres Arcanas.
 *
 * Cada base e fortaleza tem paineis (War.enc ft_panel). A nacao dona constroi uma torre por painel, pagando Alz ou pontos de guerra (so o
 * lider do grupo). Tipos (ft_type): 1 teleporte, 2 ressurreicao, 3 ataque, 4 fortalece a propria nacao (ataque, defesa ou resistencia)
 * e 5 enfraquece a inimiga. Vida, dano, precos, tempos e alcances: force_tower do War.enc, iguais aos oficiais do EP36 (War.scp).
 * As bases comecam com uma torre de teleporte e uma de ressurreicao (War_Default [Default_FT]).
 *
 * No cliente a torre nao e um monstro: aparece com o S2C 198, e alvo de tipo 5 nas skills e sai com o S2C 199. Aqui ela tambem fica fora da
 * lista de monstros do mapa.
 *
 * O pagamento sai quando a torre fica pronta: construcao cancelada nao custa nada.
 *
 * Painel Portatil (item 1300, C2S 661): a torre sai no chao, sem painel, em qualquer ponto livre do mapa da guerra. So os tipos com
 * potable_type 1 (Ataque). O item e gasto quando a torre fica pronta (o cliente tira o dele no S2C 662) e ela cai sozinha depois do
 * limit_time. Distancia entre torres e quantidade por nacao: escolha nossa, o oficial nao esta nos dados. */

#define WAR_TOWER_MAX_PANELS 96
#define WAR_TOWER_MAX_MOBILE 20
#define WAR_TOWER_MAX_MOBILE_PER_NATION 10
#define WAR_TOWER_MOBILE_ITEM 1300
#define WAR_TOWER_MOBILE_SPACING 5
#define WAR_TOWER_MAX_TYPES 16
#define WAR_TOWER_MAX_WAITING 64
#define WAR_TOWER_REACH 10        /* distancia maxima do painel para construir ou usar a torre */
#define WAR_TOWER_WORK_LEASH 3    /* quem constroi ou conserta tem que ficar no lugar */
#define WAR_TOWER_RADIUS 2        /* ft_attribute radius */
#define WAR_TOWER_MAX_TARGETS 30
#define WAR_TOWER_REPAIR_INTERVAL_MS 2000 /* War_Default [Repair] Repair_Interval */
#define WAR_TOWER_BUFF_RENEW_MS 3000
#define WAR_TOWER_LIST_BATCH 20
#define WAR_TOWER_VIEW_RESEND_MS 1000

enum {
    WAR_TOWER_PAY_ALZ = 1,
    WAR_TOWER_PAY_POINTS = 2,
};

/* Respostas do S2C 660 e 663 (mensagens no ClientProtocolDefinition.h) */
enum {
    WAR_TOWER_OK = 0,
    WAR_TOWER_INVALID = 17,
    WAR_TOWER_WRONG_TYPE = 18,
    WAR_TOWER_REPAIR_BUSY = 18,
    WAR_TOWER_FAR = 19, /* "as coordenadas nao sao validas" */
    WAR_TOWER_FULL = 20,
    WAR_TOWER_BUSY = 21,
    WAR_TOWER_REPAIR_ENEMY = 21,
    WAR_TOWER_NO_ALZ = 22,
    WAR_TOWER_NO_POINTS = 23,
    WAR_TOWER_NATION = 24,
    WAR_TOWER_FAILED = 40,
};

_Static_assert(sizeof(S2C_DATA_WAR_TOWER_INDEX) == 96, "S2C 198 record");
_Static_assert(offsetof(S2C_DATA_WAR_TOWER_INDEX, HP) == 9, "S2C 198 HP");
_Static_assert(offsetof(S2C_DATA_WAR_TOWER_INDEX, Nation) == 25, "S2C 198 nation");
_Static_assert(offsetof(S2C_DATA_WAR_TOWER_INDEX, PanelID) == 31, "S2C 198 panel");
_Static_assert(sizeof(S2C_DATA_WAR_TOWER_DESPAWN) == 12, "S2C 199 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_TOWER_BUILD) == 14, "C2S 660 size");
_Static_assert(sizeof(S2C_DATA_REQ_WAR_TOWER_BUILD) == 43, "S2C 660 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_TOWER_BUILD_MOBILE) == 17, "C2S 661 size");
_Static_assert(sizeof(S2C_DATA_REQ_WAR_TOWER_BUILD_MOBILE) == 43, "S2C 661 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_TOWER_REPAIR) == 14, "C2S 663 size");
_Static_assert(offsetof(S2C_DATA_NFY_WAR_TOWER_REPAIR_SELF, Alz) == 19, "S2C 665 Alz");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_TOWER_MAP_INDEX) == 9, "S2C 668 record");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_TOWER_TELEPORT) == 18, "C2S 670 size");
_Static_assert(sizeof(C2S_DATA_REQ_WAR_TOWER_REVIVE) == 14, "C2S 671 size");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_TOWER_ATTACK) == 28, "S2C 711 header");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_TOWER_ATTACK_INDEX) == 27, "S2C 711 record");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_TOWER_BUFF) == 17, "S2C 712 header");
_Static_assert(sizeof(S2C_DATA_NFY_WAR_TOWER_BUFF_INDEX) == 13, "S2C 712 record");

typedef struct {
    Int32 ID;
    Int32 Type;
    Int32 SkillID;
    Int32 SkillLevel;
    Int32 Interval;
    Int32 Radius;
    Int32 MaxTarget;
    Int32 Level;
    Int32 HP;
    Int32 AttackRate;
    Int32 DefenseRate;
    Int32 Defense;
    Int32 AttackMin;
    Int32 AttackMax;
    Int32 PriceAlz;
    Int32 PricePoint;
    Int32 BuildTime;
    Int32 RepairRate; /* % da vida por volta do conserto */
    Int32 LimitTime;  /* ms que a torre do Painel Portatil dura */
    Bool Mobile;      /* pode sair do Painel Portatil */
} WarTowerType;

/* Um painel e a torre dele (Index 0 = vazio) */
typedef struct {
    Int32 PanelID;
    Int32 FortID;
    Int32 X;
    Int32 Y;
    UInt32 Index;
    const WarTowerType* Type;
    UInt8 Nation;
    UInt8 State;
    Int64 HP;
    Int64 MaxHP;
    UInt32 WorkerSerial;  /* quem constroi ou conserta (CharacterEntity) */
    UInt32 WorkerIndex;
    Bool WorkerIsBot;
    Int32 WorkX;
    Int32 WorkY;
    UInt8 PayType;
    Timestamp BuiltAt;
    Timestamp NextAction; /* proximo ataque, efeito ou volta do conserto */
    Int32 ItemSlot;       /* so no Painel Portatil (PanelID 0): posicao do item no inventario */
    Timestamp ExpiresAt;  /* idem: hora de cair sozinha */
} WarTower;

/* Espera do teleporte ou da ressurreicao */
typedef struct {
    UInt32 Serial;
    UInt32 TowerIndex;
    Bool Revive;
    Timestamp At;
} WarTowerWaiting;

static WarTowerType Types[WAR_TOWER_MAX_TYPES];
static Int32 TypeCount = 0;
/* Os paineis do mapa vem primeiro; as WAR_TOWER_MAX_MOBILE posicoes depois deles sao do Painel Portatil */
static WarTower Towers[WAR_TOWER_MAX_PANELS + WAR_TOWER_MAX_MOBILE];
static Int32 PanelCount = 0;
#define TOWER_COUNT (PanelCount + WAR_TOWER_MAX_MOBILE)
static WarTowerWaiting Waiting[WAR_TOWER_MAX_WAITING];
static Int32 WaitingCount = 0;
static UInt32 NextTowerIndex = 1;
static Int32 DestroyedBy[3]; /* torres inimigas que cada nacao derrubou na golpeada (as que caem com a fortaleza nao contam) */
static Int32 TowerWorldID = 0;

static ClientContextRef TowerClientAt(ServerContextRef Server, Int32 Index, RTCharacterRef* OutCharacter) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character || Character->Info.Position.WorldID != TowerWorldID) return NULL;
    if (OutCharacter) *OutCharacter = Character;
    return Client;
}

static ClientContextRef TowerClientBySerial(ServerContextRef Server, UInt32 Serial, RTCharacterRef* OutCharacter) {
    for (Int32 Index = 0; Serial && Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = TowerClientAt(Server, Index, OutCharacter);
        if (Client && Client->CharacterEntity.Serial == Serial) return Client;
    }
    return NULL;
}

/* Para todos no mapa da guerra; Nation 0 = as duas nacoes, ExceptSerial 0 = ninguem de fora */
static Void TowerBroadcast(ServerContextRef Server, UInt8 Nation, UInt32 ExceptSerial, Void* Packet) {
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = TowerClientAt(Server, Index, &Character);
        if (!Client || Client->CharacterEntity.Serial == ExceptSerial || (Nation && Character->Nation != Nation)) continue;
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
}

static WarTower* TowerByIndex(UInt32 TowerIndex) {
    for (Int32 Index = 0; TowerIndex && Index < TOWER_COUNT; Index++) if (Towers[Index].Index == TowerIndex) return &Towers[Index];
    return NULL;
}

static WarTower* TowerByPanel(Int32 PanelID) {
    for (Int32 Index = 0; Index < PanelCount; Index++) if (Towers[Index].PanelID == PanelID) return &Towers[Index];
    return NULL;
}

static WarTower* TowerByWorker(UInt32 Serial) {
    for (Int32 Index = 0; Serial && Index < TOWER_COUNT; Index++) {
        if (Towers[Index].Index && Towers[Index].WorkerSerial == Serial) return &Towers[Index];
    }
    return NULL;
}

static Int32 TowerDistance(RTCharacterRef Character, Int32 X, Int32 Y) {
    return MAX(ABS((Int32)Character->Movement.PositionCurrent.X - X), ABS((Int32)Character->Movement.PositionCurrent.Y - Y));
}

static Void TowerFillRecord(const WarTower* Tower, S2C_DATA_WAR_TOWER_INDEX* Record) {
    Record->TowerIndex = Tower->Index;
    Record->EntityType = WAR_TOWER_ENTITY_TYPE;
    Record->TowerID = (UInt16)Tower->Type->ID;
    Record->X = (UInt8)Tower->X;
    Record->Y = (UInt8)Tower->Y;
    Record->HP = (UInt64)Tower->HP;
    Record->MaxHP = (UInt64)Tower->MaxHP;
    Record->Nation = Tower->Nation;
    Record->State = Tower->State;
    Record->BuilderIndex = Tower->WorkerIndex;
    Record->PanelID = (UInt8)Tower->PanelID;
}

static Void TowerAnnounce(ServerContextRef Server, const WarTower* Tower, UInt32 ExceptSerial) {
    S2C_DATA_WAR_TOWERS_SPAWN* Packet = PacketInit(S2C_DATA_WAR_TOWERS_SPAWN);
    Packet->Command = S2C_WAR_TOWERS_SPAWN;
    Packet->Count = 1;
    TowerFillRecord(Tower, PacketAppendStruct(S2C_DATA_WAR_TOWER_INDEX));
    TowerBroadcast(Server, 0, ExceptSerial, Packet);
}

static Void TowerAnnounceMap(ServerContextRef Server, const WarTower* Tower) {
    if (!Tower->PanelID) return; /* o icone do mapa e do painel; a torre portatil nao tem */
    S2C_DATA_NFY_WAR_TOWER_MAP* Packet = PacketInit(S2C_DATA_NFY_WAR_TOWER_MAP);
    Packet->Command = S2C_NFY_WAR_TOWER_MAP;
    Packet->Count = 1;
    S2C_DATA_NFY_WAR_TOWER_MAP_INDEX* Record = PacketAppendStruct(S2C_DATA_NFY_WAR_TOWER_MAP_INDEX);
    Record->TowerID = Tower->Type->ID;
    Record->TowerIndex = Tower->Index;
    Record->PanelID = (UInt8)Tower->PanelID;
    TowerBroadcast(Server, Tower->Nation, 0, Packet);
}

static Void TowerClear(WarTower* Tower) {
    WarTower Empty = { .PanelID = Tower->PanelID, .FortID = Tower->FortID, .X = Tower->X, .Y = Tower->Y };
    *Tower = Empty;
}

static Void TowerRemove(ServerContextRef Server, WarTower* Tower, UInt8 DespawnType) {
    if (!Tower->Index) return;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %u removed: id=%d panel=%d fort=%d nation=%u state=%u type=%u", Tower->Index,
        Tower->Type->ID, Tower->PanelID, Tower->FortID, (UInt32)Tower->Nation, (UInt32)Tower->State, (UInt32)DespawnType);
    S2C_DATA_WAR_TOWER_DESPAWN* Despawn = PacketInit(S2C_DATA_WAR_TOWER_DESPAWN);
    Despawn->Command = S2C_WAR_TOWER_DESPAWN;
    Despawn->TowerIndex = Tower->Index;
    Despawn->DespawnType = DespawnType;
    Despawn->EntityType = WAR_TOWER_ENTITY_TYPE;
    TowerBroadcast(Server, 0, 0, Despawn);
    if (Tower->State != WAR_TOWER_STATE_BUILDING && Tower->PanelID) {
        S2C_DATA_NFY_WAR_TOWER_MAP_REMOVE* Map = PacketInit(S2C_DATA_NFY_WAR_TOWER_MAP_REMOVE);
        Map->Command = S2C_NFY_WAR_TOWER_MAP_REMOVE;
        Map->PanelID = (UInt8)Tower->PanelID;
        TowerBroadcast(Server, Tower->Nation, 0, Map);
    }
    TowerClear(Tower);
}

static const WarTowerType* TowerTypeByID(Int32 ID) {
    for (Int32 Index = 0; Index < TypeCount; Index++) if (Types[Index].ID == ID) return &Types[Index];
    return NULL;
}

static const WarTowerType* TowerTypeByKind(Int32 Kind) {
    for (Int32 Index = 0; Index < TypeCount; Index++) if (Types[Index].Type == Kind) return &Types[Index];
    return NULL;
}

static Void TowerPlace(WarTower* Tower, const WarTowerType* Type, UInt8 Nation) {
    Tower->Index = NextTowerIndex;
    NextTowerIndex = NextTowerIndex >= UINT16_MAX ? 1 : NextTowerIndex + 1; /* o cliente devolve so 16 bits (C2S 663 e 666) */
    Tower->Type = Type;
    Tower->Nation = Nation;
    Tower->HP = Tower->MaxHP = Type->HP;
    Tower->State = WAR_TOWER_STATE_READY;
    Tower->NextAction = GetMonotonicMilliseconds();
}

static Void TowerLoadType(Archive* Data, Int32 NodeIndex, Int32 WarMapID, Int32 HPPercent) {
    WarTowerType Type = { 0 };
    Int32 Map = 0;
    if (TypeCount >= WAR_TOWER_MAX_TYPES || !ParseAttributeInt32(Data, NodeIndex, "warmap_id", &Map) || Map != WarMapID ||
        !ParseAttributeInt32(Data, NodeIndex, "id", &Type.ID) || !ParseAttributeInt32(Data, NodeIndex, "ft_type", &Type.Type)) return;
    ArchiveIterator* Param = ArchiveQueryNodeIteratorFirst(Data, NodeIndex, "ft_param");
    if (!Param ||
        !ParseAttributeInt32(Data, Param->Index, "skill_id", &Type.SkillID) ||
        !ParseAttributeInt32(Data, Param->Index, "skill_lv", &Type.SkillLevel) ||
        !ParseAttributeInt32(Data, Param->Index, "interval", &Type.Interval) ||
        !ParseAttributeInt32(Data, Param->Index, "fx_radius", &Type.Radius) ||
        !ParseAttributeInt32(Data, Param->Index, "max_target", &Type.MaxTarget) ||
        !ParseAttributeInt32(Data, Param->Index, "lv", &Type.Level) ||
        !ParseAttributeInt32(Data, Param->Index, "hp", &Type.HP) ||
        !ParseAttributeInt32(Data, Param->Index, "ar", &Type.AttackRate) ||
        !ParseAttributeInt32(Data, Param->Index, "dr", &Type.DefenseRate) ||
        !ParseAttributeInt32(Data, Param->Index, "def", &Type.Defense) ||
        !ParseAttributeInt32(Data, Param->Index, "min1", &Type.AttackMin) ||
        !ParseAttributeInt32(Data, Param->Index, "max1", &Type.AttackMax) ||
        !ParseAttributeInt32(Data, Param->Index, "price_alz", &Type.PriceAlz) ||
        !ParseAttributeInt32(Data, Param->Index, "price_point", &Type.PricePoint) ||
        !ParseAttributeInt32(Data, Param->Index, "build_time", &Type.BuildTime) ||
        !ParseAttributeInt32(Data, Param->Index, "limit_time", &Type.LimitTime) ||
        !ParseAttributeInt32(Data, Param->Index, "repairrate", &Type.RepairRate)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR tower type %d: incomplete data", Type.ID);
        return;
    }
    Type.HP = (Int32)MAX(1, MIN((Int64)INT32_MAX, (Int64)Type.HP * HPPercent / 100));
    Type.Interval = MAX(1000, Type.Interval);
    Type.MaxTarget = MAX(1, MIN(WAR_TOWER_MAX_TARGETS, Type.MaxTarget));
    Type.PriceAlz = MAX(0, Type.PriceAlz);
    Type.PricePoint = MAX(0, Type.PricePoint);
    Type.RepairRate = MAX(1, Type.RepairRate);
    Type.BuildTime = MAX(0, Type.BuildTime);
    Int32 PotableType = 0;
    Type.Mobile = ParseAttributeInt32(Data, NodeIndex, "potable_type", &PotableType) && PotableType == 1 && Type.LimitTime > 0;
    Types[TypeCount++] = Type;
}

Void NationWarTowerLoad(ServerContextRef Server, Int32 WarMapID, Int32 WorldID) {
    TypeCount = PanelCount = WaitingCount = 0;
    memset(Towers, 0, sizeof(Towers));
    TowerWorldID = WorldID;

    Char Path[MAX_PATH];
    PathCombine(Server->Config->WorldSvr.RuntimeDataPath, "War.enc", Path);
    Archive Data;
    if (!ArchiveLoadFromFileEncrypted(&Data, Path, true)) {
        ArchiveUnload(&Data);
        return;
    }
    Int32 HPPercent = MAX(1, MIN(1000, Server->Config->NationWar.MobHpPercent));
    Int32 Parent = ArchiveNodeGetChildByPath(&Data, -1, "cabal_war.war");
    for (ArchiveIterator* Row = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "force_tower") : NULL;
        Row; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
        TowerLoadType(&Data, Row->Index, WarMapID, HPPercent);
    }
    for (ArchiveIterator* Map = Parent >= 0 ? ArchiveQueryNodeIteratorFirst(&Data, Parent, "war_map") : NULL;
        Map; Map = ArchiveQueryNodeIteratorNext(&Data, Map)) {
        Int32 MapID = 0;
        if (!ParseAttributeInt32(&Data, Map->Index, "warmap_id", &MapID) || MapID != WarMapID) continue;
        for (ArchiveIterator* Fort = ArchiveQueryNodeIteratorFirst(&Data, Map->Index, "fortress"); Fort;
            Fort = ArchiveQueryNodeIteratorNext(&Data, Fort)) {
            Int32 FortID = 0;
            if (!ParseAttributeInt32(&Data, Fort->Index, "fort_id", &FortID)) continue;
            for (ArchiveIterator* Row = ArchiveQueryNodeIteratorFirst(&Data, Fort->Index, "ft_panel");
                Row && PanelCount < WAR_TOWER_MAX_PANELS; Row = ArchiveQueryNodeIteratorNext(&Data, Row)) {
                Int32 PanelID = 0, X = 0, Y = 0;
                if (!ParseAttributeInt32(&Data, Row->Index, "ftpanel_id", &PanelID) ||
                    !ParseAttributeInt32(&Data, Row->Index, "ftpanel_x", &X) ||
                    !ParseAttributeInt32(&Data, Row->Index, "ftpanel_y", &Y) ||
                    PanelID <= 0 || PanelID > UINT8_MAX || X < 0 || X > UINT8_MAX || Y < 0 || Y > UINT8_MAX) continue;
                WarTower* Tower = &Towers[PanelCount++];
                Tower->PanelID = PanelID;
                Tower->FortID = FortID;
                Tower->X = X;
                Tower->Y = Y;
            }
        }
        break;
    }
    ArchiveUnload(&Data);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR towers loaded: warmap=%d types=%d panels=%d", WarMapID, TypeCount, PanelCount);
}

Void NationWarTowerStart(ServerContextRef Server) {
    NationWarTowerStop(Server);
    memset(DestroyedBy, 0, sizeof(DestroyedBy));
    /* War_Default [Default_FT]: teleporte e ressurreicao nas duas bases */
    static const struct { Int32 PanelID; Int32 Kind; } Defaults[] = {
        { 22, WAR_TOWER_TYPE_TELEPORT }, { 23, WAR_TOWER_TYPE_REVIVE }, { 16, WAR_TOWER_TYPE_TELEPORT }, { 17, WAR_TOWER_TYPE_REVIVE },
    };
    for (Int32 Index = 0; Index < (Int32)(sizeof(Defaults) / sizeof(Defaults[0])); Index++) {
        WarTower* Tower = TowerByPanel(Defaults[Index].PanelID);
        const WarTowerType* Type = TowerTypeByKind(Defaults[Index].Kind);
        if (!Tower || !Type || (Tower->FortID != 1 && Tower->FortID != 2)) continue; /* outro mapa: esses paineis nao sao das bases */
        TowerPlace(Tower, Type, (UInt8)Tower->FortID);
        TowerAnnounce(Server, Tower, 0);
        TowerAnnounceMap(Server, Tower);
    }
}

Void NationWarTowerStop(ServerContextRef Server) {
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) TowerRemove(Server, &Towers[Index], WAR_TOWER_DESPAWN_CANCELED);
    WaitingCount = 0;
}

Void NationWarTowerCount(UInt8 Nation, Int32* OutDestroyed, Int32* OutStanding) {
    *OutDestroyed = Nation == 1 || Nation == 2 ? DestroyedBy[Nation] : 0;
    *OutStanding = 0;
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) {
        if (Towers[Index].Index && Towers[Index].Nation == Nation && Towers[Index].State != WAR_TOWER_STATE_BUILDING && Towers[Index].HP > 0) {
            *OutStanding += 1;
        }
    }
}

Void NationWarTowerOnFortLost(ServerContextRef Server, Int32 FortID) {
    for (Int32 Index = 0; Index < PanelCount; Index++) {
        if (Towers[Index].FortID == FortID) TowerRemove(Server, &Towers[Index], WAR_TOWER_DESPAWN_DESTROYED);
    }
}

Void NationWarTowerSendList(ServerContextRef Server, ClientContextRef Client) {
    if (!NationWarFieldIsActive() || !Server || !Server->Runtime || !Client || !Client->Connection) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character || Character->Info.Position.WorldID != TowerWorldID) return;

    S2C_DATA_WAR_TOWERS_SPAWN* List = NULL;
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) {
        if (!Towers[Index].Index) continue;
        if (!List) {
            List = PacketInit(S2C_DATA_WAR_TOWERS_SPAWN);
            List->Command = S2C_WAR_TOWERS_SPAWN;
            List->Count = 0;
        }
        List->Count++;
        TowerFillRecord(&Towers[Index], PacketAppendStruct(S2C_DATA_WAR_TOWER_INDEX));
        if (List->Count >= WAR_TOWER_LIST_BATCH) {
            SocketSend(Server->ClientSocket, Client->Connection, List);
            List = NULL;
        }
    }
    if (List) SocketSend(Server->ClientSocket, Client->Connection, List);

    S2C_DATA_NFY_WAR_TOWER_MAP* Map = PacketInit(S2C_DATA_NFY_WAR_TOWER_MAP);
    Map->Command = S2C_NFY_WAR_TOWER_MAP;
    Map->Count = 0;
    for (Int32 Index = 0; Index < PanelCount; Index++) {
        const WarTower* Tower = &Towers[Index];
        if (!Tower->Index || Tower->State == WAR_TOWER_STATE_BUILDING || Tower->Nation != Character->Nation) continue;
        Map->Count++;
        S2C_DATA_NFY_WAR_TOWER_MAP_INDEX* Record = PacketAppendStruct(S2C_DATA_NFY_WAR_TOWER_MAP_INDEX);
        Record->TowerID = Tower->Type->ID;
        Record->TowerIndex = Tower->Index;
        Record->PanelID = (UInt8)Tower->PanelID;
    }
    if (Map->Count) SocketSend(Server->ClientSocket, Client->Connection, Map);
}

/* Mesma regra do cliente (0x14064E638), que apaga a torre fora desta vista e nao a pede de novo: sem o reenvio ela sumia da tela e o
 * painel parecia livre, mas a construcao era recusada com "ja esta sendo usada" (01/01/2027). */
static Bool TowerInView(const WarTower* Tower, Int32 ChunkX, Int32 ChunkY) {
    Int32 X = ABS((Tower->X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - ChunkX);
    Int32 Y = ABS((Tower->Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT) - ChunkY);
    return (X <= 1 && Y <= 1) || (X == 2 && Y == 0) || (X == 0 && Y == 2);
}

/* Torres a vista do jogador; OnlyNew = so as que nao se viam da area antiga */
static Void TowerSendInView(ServerContextRef Server, ClientContextRef Client, Bool OnlyNew, Int32 OldChunkX, Int32 OldChunkY) {
    S2C_DATA_WAR_TOWERS_SPAWN* List = NULL;
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) {
        const WarTower* Tower = &Towers[Index];
        if (!Tower->Index || Tower->HP <= 0 || !TowerInView(Tower, Client->ViewChunkX, Client->ViewChunkY) ||
            (OnlyNew && TowerInView(Tower, OldChunkX, OldChunkY))) continue;
        if (!List) {
            List = PacketInit(S2C_DATA_WAR_TOWERS_SPAWN);
            List->Command = S2C_WAR_TOWERS_SPAWN;
            List->Count = 0;
        }
        List->Count++;
        TowerFillRecord(Tower, PacketAppendStruct(S2C_DATA_WAR_TOWER_INDEX));
        if (List->Count >= WAR_TOWER_LIST_BATCH) {
            SocketSend(Server->ClientSocket, Client->Connection, List);
            List = NULL;
        }
    }
    if (List) SocketSend(Server->ClientSocket, Client->Connection, List);
}

Void NationWarTowerOnViewChanged(ServerContextRef Server, ClientContextRef Client, Int32 OldChunkX, Int32 OldChunkY) {
    if (!NationWarFieldIsActive() || !Server || !Server->Runtime || !Client || !Client->Connection) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character || Character->Info.Position.WorldID != TowerWorldID) return;
    TowerSendInView(Server, Client, true, OldChunkX, OldChunkY);
    /* O cliente pode estar um passo atras e apagar a torre logo ao receber: confirma quando ele para de mudar de area */
    Client->WarTowerResendAt = GetMonotonicMilliseconds() + WAR_TOWER_VIEW_RESEND_MS;
}

UInt64 NationWarTowerHP(UInt32 TowerIndex) {
    const WarTower* Tower = TowerByIndex(TowerIndex);
    return Tower ? (UInt64)Tower->HP : 0;
}

Bool NationWarTowerHit(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 TowerIndex,
    RTCharacterSkillDataRef Skill, Int32 SkillLevel, Int32 Reach, struct _RTBattleResult* Result, UInt64* OutHP) {
    memset(Result, 0, sizeof(*Result));
    Result->AttackType = RUNTIME_ATTACK_TYPE_MISS;
    *OutHP = NationWarTowerHP(TowerIndex);
    WarTower* Tower = TowerByIndex(TowerIndex);
    if (!NationWarFieldIsActive() || !Tower || Tower->HP <= 0 || !RTCharacterIsAlive(Server->Runtime, Character) ||
        Character->Info.Position.WorldID != TowerWorldID || Tower->Nation == Character->Nation) return false;
    if (TowerDistance(Character, Tower->X, Tower->Y) > Reach + WAR_TOWER_RADIUS) return false;

    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, TowerWorldID);
    if (!World) return false;
    struct _RTBattleAttributes Attacker = RTBattlePveAttacker(&Character->Attributes);
    Attacker.Seed = Random(&World->Seed); /* a copia nao avanca a semente do personagem: todo golpe teria o mesmo resultado */
    struct _RTBattleAttributes Defender = { 0 };
    Defender.Seed = (Int32)Tower->Index;
    Defender.Values[RUNTIME_ATTRIBUTE_HP_MAX] = (Int32)Tower->MaxHP;
    Defender.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = (Int32)Tower->HP;
    Defender.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] = Tower->Type->AttackRate;
    Defender.Values[RUNTIME_ATTRIBUTE_DEFENSE_RATE] = Tower->Type->DefenseRate;
    Defender.Values[RUNTIME_ATTRIBUTE_DEFENSE] = Tower->Type->Defense;
    Int32 Level = Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    if (Skill) {
        RTCalculateSkillAttackResult(Server->Runtime, SkillLevel, Skill, Level, &Attacker, Tower->Type->Level, &Defender, Result);
    } else {
        RTCalculateNormalAttackResult(Server->Runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD, Level, &Attacker, Tower->Type->Level, &Defender, Result);
    }
    Result->AppliedDamage = (Int32)MAX(0, MIN(Tower->HP, (Int64)Result->AppliedDamage));
    Result->TotalDamage = Result->AppliedDamage;
    Result->Exp = Result->SkillExp = 0;
    Result->BaseExp = 0;
    Tower->HP -= Result->AppliedDamage;
    Character->WarCounters.DamageDealt += Result->AppliedDamage;
    Result->IsDead = Tower->HP == 0;
    *OutHP = (UInt64)Tower->HP;
    if (Result->IsDead) { /* sai do mapa na proxima volta (NationWarTowerUpdate), depois da resposta do golpe */
        if (Character->Nation == 1 || Character->Nation == 2) {
            DestroyedBy[Character->Nation]++;
            NationWarFieldAwardNation(Server, Client, Character->Nation, WAR_NATION_SCORE_TOWER, 4);
            NationWarRosterAward(Server, Client, Character, WAR_SCORE_TOWER_DESTROYED, false, "destruir a Torre Arcana");
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %u destroyed: id=%d panel=%d nation=%u character=%d", Tower->Index,
            Tower->Type->ID, Tower->PanelID, (UInt32)Tower->Nation, Client->CharacterDatabaseID);
    }
    return true;
}

static Void TowerEndRepair(ServerContextRef Server, WarTower* Tower) {
    Tower->State = WAR_TOWER_STATE_READY;
    Tower->WorkerSerial = Tower->WorkerIndex = 0;
    Tower->NextAction = GetMonotonicMilliseconds() + Tower->Type->Interval;
    S2C_DATA_NFY_WAR_TOWER_REPAIR_END* Packet = PacketInit(S2C_DATA_NFY_WAR_TOWER_REPAIR_END);
    Packet->Command = S2C_NFY_WAR_TOWER_REPAIR_END;
    Packet->TowerIndex = Tower->Index;
    TowerBroadcast(Server, 0, 0, Packet);
}

/* Quem constroi ou conserta continua la, vivo e no lugar? */
static ClientContextRef TowerWorker(ServerContextRef Server, WarTower* Tower, RTCharacterRef* OutCharacter) {
    ClientContextRef Client = TowerClientBySerial(Server, Tower->WorkerSerial, OutCharacter);
    if (!Client || !RTCharacterIsAlive(Server->Runtime, *OutCharacter) || (*OutCharacter)->Nation != Tower->Nation) return NULL;
    RTMovementUpdateDeadReckoning(Server->Runtime, &(*OutCharacter)->Movement);
    return TowerDistance(*OutCharacter, Tower->WorkX, Tower->WorkY) <= WAR_TOWER_WORK_LEASH ? Client : NULL;
}

static Bool TowerHasMobileItem(ServerContextRef Server, RTCharacterRef Character, Int32 ItemSlot) {
    RTItemSlotRef Slot = RTInventoryGetSlot(Server->Runtime, &Character->InventoryInfo, ItemSlot);
    return Slot && Slot->Item.ID == WAR_TOWER_MOBILE_ITEM;
}

/* Construcao cancelada pelo servidor. O 666 solta o Painel Portatil, que o cliente prende no inventario enquanto constroi. */
static Void TowerCancelBuilding(ServerContextRef Server, WarTower* Tower) {
    ClientContextRef Client = Tower->PanelID ? NULL : TowerClientBySerial(Server, Tower->WorkerSerial, NULL);
    if (Client) {
        S2C_DATA_REQ_WAR_TOWER_CANCEL* Packet = PacketInit(S2C_DATA_REQ_WAR_TOWER_CANCEL);
        Packet->Command = S2C_REQ_WAR_TOWER_CANCEL;
        Packet->Result = WAR_TOWER_OK;
        SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
    TowerRemove(Server, Tower, WAR_TOWER_DESPAWN_CANCELED);
}

static Void TowerFinishBuilding(ServerContextRef Server, WarTower* Tower, Timestamp Now) {
    Tower->State = WAR_TOWER_STATE_READY;
    Tower->NextAction = Now + Tower->Type->Interval;
    S2C_DATA_NFY_WAR_TOWER_BUILT* Packet = PacketInit(S2C_DATA_NFY_WAR_TOWER_BUILT);
    Packet->Command = S2C_NFY_WAR_TOWER_BUILT;
    Packet->TowerIndex = Tower->Index;
    TowerBroadcast(Server, 0, 0, Packet);
    Tower->WorkerSerial = Tower->WorkerIndex = 0;
    Tower->WorkerIsBot = false;
    TowerAnnounceMap(Server, Tower);
}

static Void TowerUpdateBotBuilding(ServerContextRef Server, WarTower* Tower, Timestamp Now) {
    const RTEntity Entity = { .Serial = Tower->WorkerSerial };
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Entity);
    if (!Character || !Character->IsWarBot || Character->Info.Position.WorldID != TowerWorldID || Character->Nation != Tower->Nation ||
        !RTCharacterIsAlive(Server->Runtime, Character) || TowerDistance(Character, Tower->WorkX, Tower->WorkY) > WAR_TOWER_WORK_LEASH) {
        return TowerCancelBuilding(Server, Tower);
    }
    if (Now < Tower->BuiltAt) return;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %u built by a bot: id=%d panel=%d fort=%d nation=%u", Tower->Index,
        Tower->Type->ID, Tower->PanelID, Tower->FortID, (UInt32)Tower->Nation);
    TowerFinishBuilding(Server, Tower, Now);
}

static Void TowerUpdateBuilding(ServerContextRef Server, WarTower* Tower, Timestamp Now) {
    if (Tower->WorkerIsBot) return TowerUpdateBotBuilding(Server, Tower, Now);
    RTCharacterRef Character = NULL;
    ClientContextRef Client = TowerWorker(Server, Tower, &Character);
    if (!Client) return TowerCancelBuilding(Server, Tower);
    if (Now < Tower->BuiltAt) return;
    Bool Mobile = Tower->PanelID == 0;
    if (Mobile && !TowerHasMobileItem(Server, Character, Tower->ItemSlot)) return TowerCancelBuilding(Server, Tower);

    Bool Paid = Tower->PayType == WAR_TOWER_PAY_ALZ ?
        NationWarFieldSpendAlz(Server, Client, Character, Tower->Type->PriceAlz) :
        NationWarFieldSpendPoints(Server, Tower->Nation, Tower->Type->PricePoint);
    if (!Paid) return TowerCancelBuilding(Server, Tower);
    if (Mobile) { /* o cliente apaga o item dele quando recebe o 662 */
        RTInventoryClearSlot(Server->Runtime, &Character->InventoryInfo, Tower->ItemSlot);
        Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
        Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
        Tower->ExpiresAt = Now + (Timestamp)Tower->Type->LimitTime;
    }
    NationWarRosterAward(Server, Client, Character, WAR_SCORE_TOWER_BUILT, true, "construir a Torre Arcana");
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %u built: id=%d panel=%d fort=%d nation=%u character=%d pay=%u", Tower->Index,
        Tower->Type->ID, Tower->PanelID, Tower->FortID, (UInt32)Tower->Nation, Client->CharacterDatabaseID, (UInt32)Tower->PayType);
    TowerFinishBuilding(Server, Tower, Now);
}

/* Preco do conserto em % do custo proporcional, pela vida que a torre tem (War.enc ft_repair) */
static Int32 TowerRepairRate(Int32 HPPercent) {
    static const UInt8 Rates[] = { 160, 150, 140, 130, 120, 110, 100, 80, 60, 40 };
    return Rates[MAX(0, MIN(9, HPPercent / 10))];
}

static Void TowerUpdateRepair(ServerContextRef Server, WarTower* Tower, Timestamp Now) {
    RTCharacterRef Character = NULL;
    ClientContextRef Client = TowerWorker(Server, Tower, &Character);
    if (!Client) return TowerEndRepair(Server, Tower);
    if (Now < Tower->NextAction) return;
    Tower->NextAction = Now + WAR_TOWER_REPAIR_INTERVAL_MS;

    Int64 Cost = (Int64)Tower->Type->PriceAlz * Tower->Type->RepairRate / 100 * TowerRepairRate((Int32)(Tower->HP * 100 / Tower->MaxHP)) / 100;
    if (!NationWarFieldSpendAlz(Server, Client, Character, Cost)) return TowerEndRepair(Server, Tower);
    Tower->HP = MIN(Tower->MaxHP, Tower->HP + Tower->MaxHP * Tower->Type->RepairRate / 100);
    Bool Finished = Tower->HP >= Tower->MaxHP;
    UInt8 State = Finished ? WAR_TOWER_STATE_READY : WAR_TOWER_STATE_REPAIRING;

    S2C_DATA_NFY_WAR_TOWER_REPAIR_SELF* Self = PacketInit(S2C_DATA_NFY_WAR_TOWER_REPAIR_SELF);
    Self->Command = S2C_NFY_WAR_TOWER_REPAIR_SELF;
    Self->TowerIndex = Tower->Index;
    Self->State = State;
    Self->HP = (UInt64)Tower->HP;
    Self->Alz = Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ];
    SocketSend(Server->ClientSocket, Client->Connection, Self);

    S2C_DATA_NFY_WAR_TOWER_REPAIR* Others = PacketInit(S2C_DATA_NFY_WAR_TOWER_REPAIR);
    Others->Command = S2C_NFY_WAR_TOWER_REPAIR;
    Others->TowerIndex = Tower->Index;
    Others->State = State;
    Others->HP = (UInt64)Tower->HP;
    TowerBroadcast(Server, 0, Tower->WorkerSerial, Others);
    if (Finished) {
        Tower->State = WAR_TOWER_STATE_READY;
        Tower->WorkerSerial = Tower->WorkerIndex = 0;
        Tower->NextAction = Now + Tower->Type->Interval;
    }
}

/* Jogadores vivos no alcance: aliados (fortalecer) ou inimigos (ataque e enfraquecer). GM fica de fora. Dos bots so o ataque cuida: os
 * atributos deles sao fixos e nenhum efeito os mudaria. */
static Int32 TowerFindTargets(ServerContextRef Server, const WarTower* Tower, Bool Enemies, RTCharacterRef* Targets) {
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count && Count < Tower->Type->MaxTarget; Index++) {
        RTCharacterRef Character = NULL;
        if (!TowerClientAt(Server, Index, &Character) || (Character->Nation != 1 && Character->Nation != 2) ||
            (Character->Nation != Tower->Nation) != Enemies || !RTCharacterIsAlive(Server->Runtime, Character)) continue;
        RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
        if (TowerDistance(Character, Tower->X, Tower->Y) <= Tower->Type->Radius) Targets[Count++] = Character;
    }
    RTWorldRef World = Tower->Type->Type == WAR_TOWER_TYPE_ATTACK ? RTRuntimeGetWorldByID(Server->Runtime, TowerWorldID) : NULL;
    for (Int32 Index = 0; World && Index < World->CharacterCount && Count < Tower->Type->MaxTarget; Index++) {
        RTCharacterRef Bot = RTRuntimeGetCharacter(Server->Runtime, World->Characters[Index]);
        if (!Bot || !Bot->IsWarBot || Bot->Nation == Tower->Nation || !RTCharacterIsAlive(Server->Runtime, Bot)) continue;
        if (TowerDistance(Bot, Tower->X, Tower->Y) <= Tower->Type->Radius) Targets[Count++] = Bot;
    }
    return Count;
}

static Void TowerAttack(ServerContextRef Server, RTWorldRef World, const WarTower* Tower) {
    RTCharacterRef Targets[WAR_TOWER_MAX_TARGETS];
    struct _RTBattleResult Results[WAR_TOWER_MAX_TARGETS];
    Int32 Count = TowerFindTargets(Server, Tower, true, Targets);
    if (!Count) return;

    for (Int32 Index = 0; Index < Count; Index++) {
        struct _RTBattleAttributes Attacker = { 0 };
        struct _RTBattleAttributes Defender = Targets[Index]->Attributes;
        Attacker.Seed = Random(&World->Seed); /* com semente fixa a torre repetia o mesmo resultado em todo tiro (ate so errar) */
        Attacker.Values[RUNTIME_ATTRIBUTE_ATTACK] = RandomRange(&World->Seed, Tower->Type->AttackMin, MAX(Tower->Type->AttackMin, Tower->Type->AttackMax));
        Attacker.Values[RUNTIME_ATTRIBUTE_ATTACK_RATE] = Tower->Type->AttackRate;
        memset(&Results[Index], 0, sizeof(Results[Index]));
        RTCalculateNormalAttackResult(Server->Runtime, RUNTIME_BATTLE_SKILL_TYPE_SWORD, Tower->Type->Level, &Attacker,
            Targets[Index]->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level, &Defender, &Results[Index]);
        RTCharacterApplyDamage(Server->Runtime, Targets[Index], kEntityNull, Results[Index].AppliedDamage);
    }

    S2C_DATA_NFY_WAR_TOWER_ATTACK* Packet = PacketInit(S2C_DATA_NFY_WAR_TOWER_ATTACK);
    Packet->Command = S2C_NFY_WAR_TOWER_ATTACK;
    Packet->TowerIndex = Tower->Index;
    Packet->SourceType = WAR_TOWER_ENTITY_TYPE;
    Packet->TowerHP = (UInt64)Tower->HP;
    Packet->Count = (UInt8)Count;
    for (Int32 Index = 0; Index < Count; Index++) {
        Int32 HP = Targets[Index]->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
        S2C_DATA_NFY_WAR_TOWER_ATTACK_INDEX* Record = PacketAppendStruct(S2C_DATA_NFY_WAR_TOWER_ATTACK_INDEX);
        Record->AttackType = Results[Index].AttackType;
        Record->CharacterIndex = (UInt32)Targets[Index]->CharacterIndex;
        Record->TargetType = RUNTIME_ENTITY_TYPE_CHARACTER;
        Record->IsDead = HP <= 0;
        Record->HP = (UInt64)MAX(0, HP);
        Record->Damage = Results[Index].AppliedDamage;
    }
    TowerBroadcast(Server, 0, 0, Packet);
    if (Targets[0]->IsWarBot) return; /* so bots: nao enche o log */
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %u attack: nation=%u targets=%d first=%d type=%u damage=%d hp=%d", Tower->Index,
        (UInt32)Tower->Nation, Count, Targets[0]->CharacterIndex, (UInt32)Results[0].AttackType, Results[0].AppliedDamage,
        (Int32)Targets[0]->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
}

static Void TowerCastBuff(ServerContextRef Server, const WarTower* Tower, Timestamp Now) {
    RTCharacterSkillDataRef Skill = Tower->Type->SkillID > 0 ? RTRuntimeGetCharacterSkillDataByID(Server->Runtime, Tower->Type->SkillID) : NULL;
    if (!Skill) return;
    Bool Enemies = Tower->Type->Type == WAR_TOWER_TYPE_DEBUFF;
    RTCharacterRef Targets[WAR_TOWER_MAX_TARGETS];
    RTCharacterRef Changed[WAR_TOWER_MAX_TARGETS];
    Int32 Count = TowerFindTargets(Server, Tower, Enemies, Targets), ChangedCount = 0;
    for (Int32 Index = 0; Index < Count; Index++) {
        RTCharacterRef Target = Targets[Index];
        struct _RTBuff* Active = RTBuffListFind(&Target->BuffList, Skill->SkillID);
        if (Active && Active->ExpireTimestamp > Now + WAR_TOWER_BUFF_RENEW_MS) continue;
        if (Active) { /* o cliente poe um icone por aviso: o antigo sai antes */
            S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
            Removed->Command = S2C_REMOVE_BUFF;
            Removed->Result = 1;
            Removed->CharacterIndex = (UInt32)Target->CharacterIndex;
            Removed->SkillIndex = (UInt32)Skill->SkillID;
            TowerBroadcast(Server, 0, 0, Removed);
        }
        if (!RTBuffListAdd(&Target->BuffList, Skill, Tower->Type->SkillLevel, Now)) continue;
        RTCharacterRefreshEquipmentAttributes(Server->Runtime, Target);
        Target->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
        Changed[ChangedCount++] = Target;
    }
    if (!ChangedCount) return;

    S2C_DATA_NFY_WAR_TOWER_BUFF* Packet = PacketInit(S2C_DATA_NFY_WAR_TOWER_BUFF);
    Packet->Command = S2C_NFY_WAR_TOWER_BUFF;
    Packet->TowerIndex = Tower->Index;
    Packet->SourceType = WAR_TOWER_ENTITY_TYPE;
    Packet->SkillID = (UInt16)Skill->SkillID;
    Packet->SkillLevel = (UInt16)Tower->Type->SkillLevel;
    Packet->Count = (UInt8)ChangedCount;
    for (Int32 Index = 0; Index < ChangedCount; Index++) {
        S2C_DATA_NFY_WAR_TOWER_BUFF_INDEX* Record = PacketAppendStruct(S2C_DATA_NFY_WAR_TOWER_BUFF_INDEX);
        Record->Duration = (UInt64)RTBuffCalculateDuration(Skill, Tower->Type->SkillLevel);
        Record->CharacterIndex = (UInt32)Changed[Index]->CharacterIndex;
        Record->TargetType = RUNTIME_ENTITY_TYPE_CHARACTER;
    }
    TowerBroadcast(Server, 0, 0, Packet);
}

/* Fim da espera: leva o jogador a torre de teleporte, ou revive na torre de ressurreicao */
static Void TowerFinishWaiting(ServerContextRef Server, RTWorldRef World, const WarTowerWaiting* Entry) {
    RTCharacterRef Character = NULL;
    ClientContextRef Client = TowerClientBySerial(Server, Entry->Serial, &Character);
    const WarTower* Tower = TowerByIndex(Entry->TowerIndex);
    if (!Client || !Tower || Tower->HP <= 0 || Tower->Nation != Character->Nation ||
        RTCharacterIsAlive(Server->Runtime, Character) == Entry->Revive) return;

    if (Entry->Revive) RTCharacterReviveInPlace(Server->Runtime, Character, 100, false);
    Bool Warped = false;
    static const Int8 Offsets[][2] = { { 2, 2 }, { -2, 2 }, { 2, -2 }, { -2, -2 }, { 3, 0 }, { -3, 0 }, { 0, 3 }, { 0, -3 }, { 0, 0 } };
    for (Int32 Index = 0; Index < (Int32)(sizeof(Offsets) / sizeof(Offsets[0])) && !Warped; Index++) {
        Warped = RTRuntimeWarpCharacterDirect(Server->Runtime, Client->CharacterEntity, World, Tower->X + Offsets[Index][0],
            Tower->Y + Offsets[Index][1], true);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower %s: character=%d tower=%u warped=%d position=(%d,%d)",
        Entry->Revive ? "revive" : "teleport", Client->CharacterDatabaseID, Tower->Index, (Int32)Warped,
        Character->Info.Position.X, Character->Info.Position.Y);
    if (!Warped && !Entry->Revive) return;

    /* Ressurreicao: o S2C 2095 (ReviveBroadcastPending) faz o cliente pedir o 244, que ja responde com a posicao nova
       (WarpAnswerReviveInPlace em OnWarp.c) */
    if (!Entry->Revive) {
        S2C_DATA_GM_WARP_XY* Warp = PacketInit(S2C_DATA_GM_WARP_XY);
        Warp->Command = S2C_GM_WARP_XY;
        Warp->X = (UInt32)Character->Info.Position.X;
        Warp->Y = (UInt32)Character->Info.Position.Y;
        SocketSend(Server->ClientSocket, Client->Connection, Warp);
    }
    Client->ViewRefreshTimestamp = GetMonotonicMilliseconds() + SERVER_CHARACTER_VIEW_REFRESH_DELAY;
}

/* Uma vez por segundo, com a guerra aberta */
Void NationWarTowerUpdate(ServerContextRef Server) {
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, TowerWorldID);
    if (!World || !Server->ClientSocket) return;
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) {
        WarTower* Tower = &Towers[Index];
        if (!Tower->Index) continue;
        if (Tower->HP <= 0 || (Tower->ExpiresAt && Now >= Tower->ExpiresAt)) {
            if (Tower->State == WAR_TOWER_STATE_REPAIRING) TowerEndRepair(Server, Tower);
            TowerRemove(Server, Tower, WAR_TOWER_DESPAWN_DESTROYED);
        } else if (Tower->State == WAR_TOWER_STATE_BUILDING) {
            TowerUpdateBuilding(Server, Tower, Now);
        } else if (Tower->State == WAR_TOWER_STATE_REPAIRING) {
            TowerUpdateRepair(Server, Tower, Now);
        } else if (Now >= Tower->NextAction) {
            Tower->NextAction = Now + Tower->Type->Interval;
            if (Tower->Type->Type == WAR_TOWER_TYPE_ATTACK) TowerAttack(Server, World, Tower);
            else if (Tower->Type->Type == WAR_TOWER_TYPE_BUFF || Tower->Type->Type == WAR_TOWER_TYPE_DEBUFF) TowerCastBuff(Server, Tower, Now);
        }
    }
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        ClientContextRef Client = TowerClientAt(Server, Index, NULL);
        if (!Client || !Client->WarTowerResendAt || Now < Client->WarTowerResendAt) continue;
        Client->WarTowerResendAt = 0;
        if (Client->ViewChunkValid) TowerSendInView(Server, Client, false, 0, 0);
    }
    for (Int32 Index = WaitingCount - 1; Index >= 0; Index--) {
        if (Now < Waiting[Index].At) continue;
        WarTowerWaiting Entry = Waiting[Index];
        Waiting[Index] = Waiting[--WaitingCount];
        TowerFinishWaiting(Server, World, &Entry);
    }
}

/* Personagem com nacao, vivo e no mapa da guerra */
static Bool TowerCanBuild(ServerContextRef Server, RTCharacterRef Character) {
    return NationWarFieldIsActive() && Character->Info.Position.WorldID == TowerWorldID &&
        (Character->Nation == 1 || Character->Nation == 2) && RTCharacterIsAlive(Server->Runtime, Character);
}

/* Confere o pagamento e comeca a construir em Tower (vazia, com a posicao certa) */
static Int32 TowerBegin(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, const WarTowerType* Type,
    WarTower* Tower, UInt8 PayType) {
    if (PayType == WAR_TOWER_PAY_ALZ) {
        if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < (UInt64)Type->PriceAlz) return WAR_TOWER_NO_ALZ;
    } else if (PayType == WAR_TOWER_PAY_POINTS) {
        if (!Client->PartyID || Client->PartyLeaderIndex != (UInt32)Client->CharacterIndex) return WAR_TOWER_FAILED;
        if (NationWarFieldNationPoints(Character->Nation) < Type->PricePoint) return WAR_TOWER_NO_POINTS;
    } else {
        return WAR_TOWER_INVALID;
    }

    TowerPlace(Tower, Type, Character->Nation);
    Tower->State = WAR_TOWER_STATE_BUILDING;
    Tower->WorkerSerial = Client->CharacterEntity.Serial;
    Tower->WorkerIndex = Client->CharacterIndex;
    Tower->WorkX = Character->Movement.PositionCurrent.X;
    Tower->WorkY = Character->Movement.PositionCurrent.Y;
    Tower->PayType = PayType;
    Tower->BuiltAt = GetMonotonicMilliseconds() + (Timestamp)Type->BuildTime;
    return WAR_TOWER_OK;
}

static Int32 TowerBuild(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 TowerID, Int32 PanelID,
    UInt8 PayType, WarTower** OutTower) {
    if (!TowerCanBuild(Server, Character)) return WAR_TOWER_FAILED;
    const WarTowerType* Type = TowerTypeByID(TowerID);
    WarTower* Tower = TowerByPanel(PanelID);
    if (!Type || !Tower) return WAR_TOWER_INVALID;
    if (NationWarFieldFortOwner(Tower->FortID) != Character->Nation) return WAR_TOWER_NATION;
    if (Tower->Index || TowerByWorker(Client->CharacterEntity.Serial)) return WAR_TOWER_BUSY;
    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
    if (TowerDistance(Character, Tower->X, Tower->Y) > WAR_TOWER_REACH) return WAR_TOWER_FAR;
    Int32 Result = TowerBegin(Server, Client, Character, Type, Tower, PayType);
    if (Result == WAR_TOWER_OK) *OutTower = Tower;
    return Result;
}

static Int32 TowerBuildMobile(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Int32 TowerID, Int32 X, Int32 Y,
    Int32 ItemSlot, UInt8 PayType, WarTower** OutTower) {
    if (!TowerCanBuild(Server, Character) || !TowerHasMobileItem(Server, Character, ItemSlot)) return WAR_TOWER_FAILED;
    const WarTowerType* Type = TowerTypeByID(TowerID);
    if (!Type) return WAR_TOWER_INVALID;
    if (!Type->Mobile) return WAR_TOWER_WRONG_TYPE;
    if (TowerByWorker(Client->CharacterEntity.Serial)) return WAR_TOWER_BUSY;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, TowerWorldID);
    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
    if (!World || TowerDistance(Character, X, Y) > WAR_TOWER_REACH ||
        RTWorldIsTileColliding(Server->Runtime, World, X, Y, RUNTIME_WORLD_TILE_WALL | RUNTIME_WORLD_TILE_TOWN)) return WAR_TOWER_FAR;

    WarTower* Tower = NULL;
    Int32 NationCount = 0;
    for (Int32 Index = 0; Index < TOWER_COUNT; Index++) {
        WarTower* Other = &Towers[Index];
        Bool Used = Index < PanelCount || Other->Index; /* painel vazio tambem guarda o lugar dele */
        if (Used && MAX(ABS(Other->X - X), ABS(Other->Y - Y)) < WAR_TOWER_MOBILE_SPACING) return WAR_TOWER_FAR;
        if (Index < PanelCount) continue;
        if (!Other->Index) { if (!Tower) Tower = Other; }
        else if (Other->Nation == Character->Nation) NationCount++;
    }
    if (!Tower || NationCount >= WAR_TOWER_MAX_MOBILE_PER_NATION) return WAR_TOWER_FULL;
    TowerClear(Tower);
    Tower->X = X;
    Tower->Y = Y;
    Int32 Result = TowerBegin(Server, Client, Character, Type, Tower, PayType);
    if (Result != WAR_TOWER_OK) return Result;
    Tower->ItemSlot = ItemSlot;
    *OutTower = Tower;
    return WAR_TOWER_OK;
}

/* ---- bots (NationWarBots.c) ---- */

Int32 NationWarTowerPanelCount(Void) {
    return PanelCount;
}

Void NationWarTowerPanel(Int32 Index, NationWarPanel* Out) {
    memset(Out, 0, sizeof(*Out));
    if (Index < 0 || Index >= PanelCount) return;
    const WarTower* Tower = &Towers[Index];
    Out->PanelID = Tower->PanelID;
    Out->FortID = Tower->FortID;
    Out->X = Tower->X;
    Out->Y = Tower->Y;
    if (!Tower->Index) return;
    Out->Kind = Tower->Type->Type;
    Out->Nation = Tower->Nation;
    Out->Ready = Tower->State != WAR_TOWER_STATE_BUILDING && Tower->HP > 0;
    Out->Radius = Tower->Type->Radius;
    Out->Interval = Tower->Type->Interval;
}

Bool NationWarTowerBotBuild(ServerContextRef Server, RTCharacterRef Character, Int32 PanelID, Int32 Kind) {
    const WarTowerType* Type = TowerTypeByKind(Kind);
    WarTower* Tower = TowerByPanel(PanelID);
    if (!Type || !Tower || Tower->Index || !Character->IsWarBot || !TowerCanBuild(Server, Character) ||
        NationWarFieldFortOwner(Tower->FortID) != Character->Nation || TowerByWorker((UInt32)Character->ID.Serial) ||
        TowerDistance(Character, Tower->X, Tower->Y) > WAR_TOWER_REACH) return false;
    TowerPlace(Tower, Type, Character->Nation);
    Tower->State = WAR_TOWER_STATE_BUILDING;
    Tower->WorkerSerial = (UInt32)Character->ID.Serial;
    Tower->WorkerIndex = (UInt32)Character->CharacterIndex;
    Tower->WorkerIsBot = true;
    Tower->WorkX = Character->Movement.PositionCurrent.X;
    Tower->WorkY = Character->Movement.PositionCurrent.Y;
    Tower->BuiltAt = GetMonotonicMilliseconds() + (Timestamp)Type->BuildTime;
    TowerAnnounce(Server, Tower, 0);
    return true;
}

Bool NationWarTowerBotWorking(RTCharacterRef Character) {
    return TowerByWorker((UInt32)Character->ID.Serial) != NULL;
}

Void NationWarTowerBotCancel(ServerContextRef Server, RTCharacterRef Character) {
    WarTower* Tower = TowerByWorker((UInt32)Character->ID.Serial);
    if (Tower && Tower->WorkerIsBot) TowerCancelBuilding(Server, Tower);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_BUILD) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    WarTower* Tower = NULL;
    Int32 Result = TowerBuild(Server, Client, Character, Packet->TowerID, Packet->PanelID, Packet->PayType, &Tower);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower build: character=%d nation=%u tower=%u panel=%u pay=%u position=(%d,%d) result=%d",
        Client->CharacterDatabaseID, (UInt32)Character->Nation, (UInt32)Packet->TowerID, (UInt32)Packet->PanelID, (UInt32)Packet->PayType,
        Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Result);
    S2C_DATA_REQ_WAR_TOWER_BUILD* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_BUILD);
    Response->Command = S2C_REQ_WAR_TOWER_BUILD;
    Response->Result = (UInt8)Result;
    if (Tower) {
        Response->BuildTime = (Tower->Type->BuildTime + 999) / 1000; /* a barra do cliente conta em segundos */
        Response->TowerIndex = Tower->Index;
        Response->EntityType = WAR_TOWER_ENTITY_TYPE;
        Response->TowerID = (UInt16)Tower->Type->ID;
        Response->X = (UInt8)Tower->X;
        Response->Y = (UInt8)Tower->Y;
        Response->HP = (UInt64)Tower->HP;
        Response->MaxHP = (UInt64)Tower->MaxHP;
        Response->Nation = Tower->Nation;
        Response->State = Tower->State;
        Response->BuilderIndex = Tower->WorkerIndex;
        Response->PanelID = (UInt8)Tower->PanelID;
    }
    SocketSend(Socket, Connection, Response);
    if (Tower) TowerAnnounce(Server, Tower, Client->CharacterEntity.Serial);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_BUILD_MOBILE) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    WarTower* Tower = NULL;
    Int32 Result = TowerBuildMobile(Server, Client, Character, Packet->TowerID, Packet->X, Packet->Y, Packet->SlotIndex, Packet->PayType,
        &Tower);
    LogMessageFormat(LOG_LEVEL_CONNECTION,
        "NATION_WAR mobile tower build: character=%d nation=%u tower=%u slot=%u pay=%u target=(%u,%u) position=(%d,%d) result=%d",
        Client->CharacterDatabaseID, (UInt32)Character->Nation, (UInt32)Packet->TowerID, (UInt32)Packet->SlotIndex, (UInt32)Packet->PayType,
        (UInt32)Packet->X, (UInt32)Packet->Y, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Result);
    S2C_DATA_REQ_WAR_TOWER_BUILD_MOBILE* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_BUILD_MOBILE);
    Response->Command = S2C_REQ_WAR_TOWER_BUILD_MOBILE;
    Response->Result = (UInt8)Result;
    if (Tower) {
        Response->BuildTime = (Tower->Type->BuildTime + 999) / 1000;
        Response->TowerIndex = Tower->Index;
        Response->EntityType = WAR_TOWER_ENTITY_TYPE;
        Response->TowerID = (UInt16)Tower->Type->ID;
        Response->X = (UInt8)Tower->X;
        Response->Y = (UInt8)Tower->Y;
        Response->HP = (UInt64)Tower->HP;
        Response->MaxHP = (UInt64)Tower->MaxHP;
        Response->Nation = Tower->Nation;
        Response->State = Tower->State;
        Response->BuilderIndex = Tower->WorkerIndex;
    }
    SocketSend(Socket, Connection, Response);
    if (Tower) TowerAnnounce(Server, Tower, Client->CharacterEntity.Serial);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_REPAIR) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    WarTower* Tower = TowerByIndex(Packet->TowerIndex);
    Int32 Result = WAR_TOWER_FAILED;
    if (NationWarFieldIsActive() && Tower && Tower->HP > 0 && Character->Info.Position.WorldID == TowerWorldID &&
        RTCharacterIsAlive(Runtime, Character)) {
        RTMovementUpdateDeadReckoning(Runtime, &Character->Movement);
        if (Tower->Nation != Character->Nation) Result = WAR_TOWER_REPAIR_ENEMY;
        else if (Tower->State != WAR_TOWER_STATE_READY || TowerByWorker(Client->CharacterEntity.Serial)) Result = WAR_TOWER_REPAIR_BUSY;
        else if (Tower->HP < Tower->MaxHP && TowerDistance(Character, Tower->X, Tower->Y) <= WAR_TOWER_REACH) {
            Result = WAR_TOWER_OK;
            Tower->State = WAR_TOWER_STATE_REPAIRING;
            Tower->WorkerSerial = Client->CharacterEntity.Serial;
            Tower->WorkerIndex = Client->CharacterIndex;
            Tower->WorkX = Character->Movement.PositionCurrent.X;
            Tower->WorkY = Character->Movement.PositionCurrent.Y;
            Tower->NextAction = GetMonotonicMilliseconds() + WAR_TOWER_REPAIR_INTERVAL_MS;
        }
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower repair: character=%d tower=%u result=%d", Client->CharacterDatabaseID,
        Packet->TowerIndex, Result);
    S2C_DATA_REQ_WAR_TOWER_REPAIR* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_REPAIR);
    Response->Command = S2C_REQ_WAR_TOWER_REPAIR;
    Response->Result = (UInt8)Result;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_CANCEL) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    WarTower* Tower = TowerByWorker(Client->CharacterEntity.Serial);
    S2C_DATA_REQ_WAR_TOWER_CANCEL* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_CANCEL);
    Response->Command = S2C_REQ_WAR_TOWER_CANCEL;
    Response->Result = Tower ? WAR_TOWER_OK : WAR_TOWER_INVALID;
    SocketSend(Socket, Connection, Response);
    if (!Tower) return;
    if (Tower->State == WAR_TOWER_STATE_BUILDING) TowerRemove(Server, Tower, WAR_TOWER_DESPAWN_CANCELED);
    else TowerEndRepair(Server, Tower);
}

/* Codigos do S2C 670 e 671 (mensagens no ClientProtocolDefinition.h) */
static Int32 TowerStartWaiting(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, UInt32 SourceIndex,
    UInt32 TargetIndex, Bool Revive, Int32* OutSeconds) {
    enum { WAIT_DISABLED = 17, WAIT_ALIVE_OR_DEAD = 19, WAIT_FULL = 20, WAIT_ALREADY = 21, WAIT_TOO_FAR = 22 };
    *OutSeconds = 0;
    const WarTower* Target = TowerByIndex(TargetIndex);
    Int32 Kind = Revive ? WAR_TOWER_TYPE_REVIVE : WAR_TOWER_TYPE_TELEPORT;
    if (!NationWarFieldIsActive() || Character->Info.Position.WorldID != TowerWorldID || !Target || Target->Type->Type != Kind ||
        Target->HP <= 0 || Target->State == WAR_TOWER_STATE_BUILDING || Target->Nation != Character->Nation) return WAIT_DISABLED;
    if (RTCharacterIsAlive(Server->Runtime, Character) == Revive) return WAIT_ALIVE_OR_DEAD;
    if (!Revive) {
        const WarTower* Source = TowerByIndex(SourceIndex);
        if (Source == Target) return WAIT_DISABLED; /* esperaria 10 s para sair no mesmo lugar */
        RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);
        if (!Source || Source->Nation != Character->Nation || Source->Type->Type != Kind ||
            TowerDistance(Character, Source->X, Source->Y) > Source->Type->Radius) return WAIT_TOO_FAR;
    }
    Timestamp Now = GetMonotonicMilliseconds();
    for (Int32 Index = 0; Index < WaitingCount; Index++) {
        if (Waiting[Index].Serial != Client->CharacterEntity.Serial) continue;
        *OutSeconds = Waiting[Index].At > Now ? (Int32)((Waiting[Index].At - Now) / 1000) : 0;
        return WAIT_ALREADY;
    }
    if (WaitingCount >= WAR_TOWER_MAX_WAITING) return WAIT_FULL;
    WarTowerWaiting Entry = { Client->CharacterEntity.Serial, TargetIndex, Revive, Now + (Timestamp)Target->Type->Interval };
    Waiting[WaitingCount++] = Entry;
    *OutSeconds = Target->Type->Interval / 1000;
    return WAR_TOWER_OK;
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_TELEPORT) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    Int32 Seconds = 0;
    Int32 Result = TowerStartWaiting(Server, Client, Character, Packet->SourceIndex, Packet->TargetIndex, false, &Seconds);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower teleport request: character=%d source=%u target=%u result=%d",
        Client->CharacterDatabaseID, Packet->SourceIndex, Packet->TargetIndex, Result);
    S2C_DATA_REQ_WAR_TOWER_TELEPORT* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_TELEPORT);
    Response->Command = S2C_REQ_WAR_TOWER_TELEPORT;
    Response->Result = (UInt8)Result;
    Response->Seconds = Seconds;
    SocketSend(Socket, Connection, Response);
}

CLIENT_PROCEDURE_BINDING(REQ_WAR_TOWER_REVIVE) {
    if (!Character || Packet->Signature.Length != sizeof(*Packet)) return;
    Int32 Seconds = 0;
    Int32 Result = TowerStartWaiting(Server, Client, Character, 0, Packet->TargetIndex, true, &Seconds);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR tower revive request: character=%d target=%u result=%d",
        Client->CharacterDatabaseID, Packet->TargetIndex, Result);
    S2C_DATA_REQ_WAR_TOWER_REVIVE* Response = PacketInit(S2C_DATA_REQ_WAR_TOWER_REVIVE);
    Response->Command = S2C_REQ_WAR_TOWER_REVIVE;
    Response->Result = (UInt8)Result;
    Response->Seconds = Seconds;
    SocketSend(Socket, Connection, Response);
}
