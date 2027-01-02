#include "NationWar.h"
#include "ClientProtocol.h"
#include "Notification.h"
#include "CharacterSpawn.h"
#include "CoreLib/Util.h"
#include "RuntimeLib/Equipment.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bots da Tierra Gloriosa (pedido do usuario).
 *
 * Cada bot e um personagem do mapa (World->Characters) sem conexao e sem banco: os Guardioes o atacam como a qualquer jogador. Como nao ha
 * ClientContext, o resto do servidor o pula e este arquivo manda o que os jogadores veem dele (aparecer, andar, bater, morrer).
 *
 * Quantidade: BotsPerNation por nacao, contando os jogadores. Entrou um jogador, sai um bot da nacao dele; saiu, o bot volta.
 * Esquadroes de 5. Ordem do alvo de cada um: fortaleza neutra mais proxima; fortaleza da nacao sob ataque, se estiver perto; fortaleza
 * inimiga mais proxima; e por ultimo, sem mais nenhuma, a base inimiga. No caminho, quem encontra inimigo luta primeiro.
 *
 * Caminhos: um mapa de distancias por ponto e nacao, calculado uma vez (o RTMovementFindPath so explora 1024 celulas e nao cruza o mapa).
 * O portao inimigo fecha a passagem aqui como fecha no cliente: quem precisa passar o quebra.
 *
 * Torres Arcanas: um bot fica para tras em cada fortaleza da nacao e constroi, sem custo, uma torre de ressurreicao e, onde ha tres paineis
 * ou mais, uma de teletransporte e uma de ataque; os outros paineis sobram para os jogadores. Quem morre volta pela torre de ressurreicao
 * mais perto do alvo (ou pela base; base tomada, por outro ponto da nacao) e quem esta ao lado de uma de teletransporte a usa quando ela poupa bastante caminho.
 *
 * Bots nao ganham premio, pontos pessoais nem itens, e nao entram na lista de membros. Combate com jogadores: NationWarCombat.c. */

#define WAR_BOT_MAX_PER_NATION 50
#define WAR_BOT_SQUAD_SIZE 5
#define WAR_BOT_MAX_SQUADS (WAR_BOT_MAX_PER_NATION / WAR_BOT_SQUAD_SIZE)
#define WAR_BOT_MAX_POINTS 34
#define WAR_BOT_MAX_VIEWERS 64
#define WAR_BOT_MAX_WORLD_CHARACTERS 220 /* o mapa e o runtime aceitam 255: sobra lugar para jogadores */

#define WAR_BOT_INDEX_BASE 16000000 /* longe dos indices de jogador (id x 16) */
#define WAR_BOT_TICK_MS 100
#define WAR_BOT_THINK_MS 250
#define WAR_BOT_PLAN_MS 2000
#define WAR_BOT_ATTACK_MS 1500
#define WAR_BOT_CORPSE_MS 3000
#define WAR_BOT_CAPTURE_MS 2000
#define WAR_BOT_REGEN_DELAY_MS 8000
#define WAR_BOT_REGEN_PERCENT 5
#define WAR_BOT_NO_PLAYER_MS 60000 /* canal vazio por este tempo: os bots saem */
#define WAR_BOT_SPEED 600
#define WAR_BOT_LEG 8              /* celulas por trecho reto */
#define WAR_BOT_SIGHT 9            /* distancia em que um inimigo atrapalha */
#define WAR_BOT_DEFEND_DISTANCE 80 /* celulas de caminho ate a fortaleza atacada */
#define WAR_BOT_DEFENSE 12000
#define WAR_BOT_MAX_BUILDERS 5     /* construtores ao mesmo tempo em cada nacao, no maximo um por esquadrao */
#define WAR_BOT_BUILDER_DISTANCE 60
#define WAR_BOT_BUILD_WALK_MS 60000 /* nao chegou ao painel neste tempo: desiste dele */
#define WAR_BOT_PANEL_REACH 10     /* o mesmo limite dos jogadores (WAR_TOWER_REACH) */
#define WAR_BOT_TOWER_AREA 4       /* celulas em volta da torre onde o bot aparece */
#define WAR_BOT_TELEPORT_GAIN 80   /* passos poupados para valer a espera de 10 s */
#define WAR_BOT_NO_PATH UINT16_MAX
#define WAR_BOT_CELLS (RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE)

typedef struct {
    Bool Created;  /* ja tem personagem no runtime; fica criado ate o servidor fechar */
    Bool Enlisted; /* esta nesta guerra, no mapa ou esperando voltar */
    Bool InMap;
    Bool Dead;
    UInt8 Nation;
    Int32 Slot;
    Int32 Reach;
    RTEntity Entity;
    Char Name[MAX_CHARACTER_NAME_LENGTH + 1];
    Timestamp NextThink;
    Timestamp NextAttack;
    Timestamp NextRegen;
    Timestamp DeadAt;
    Timestamp RespawnAt;
    Timestamp CaptureAt; /* quando o clique no Nucleo termina; 0 = nao esta capturando */
    Int32 LastHP;
    Bool Returning;       /* ja morreu nesta guerra: pode voltar por uma torre de ressurreicao */
    Int32 BuildPoint;     /* fortaleza onde constroi as torres, -1 = nenhuma */
    Timestamp BuildUntil; /* prazo para chegar ao painel */
    Timestamp TeleportAt; /* fim da espera na torre de teletransporte; 0 = nao espera */
    Timestamp NextTeleportCheck;
    Bool NotifyStop; /* chegou ao fim do trecho e os jogadores ainda nao sabem que parou */
    UInt32 Viewers[WAR_BOT_MAX_VIEWERS];
    Int32 ViewerCount;
} WarBot;

typedef struct {
    Int32 Point; /* indice do NationWarFieldPoint, -1 = nenhum */
    UInt8 Owner; /* dono do ponto quando foi escolhido */
    Timestamp NextPlan;
} WarBotSquad;

static WarBot Bots[2][WAR_BOT_MAX_PER_NATION];
static WarBotSquad Squads[2][WAR_BOT_MAX_SQUADS];
static Bool BotsEnabled = true;
static Bool BotsRunning = false;
static Int32 BotsLevel = 200;
static Int32 BotsSeed = 20270102;
static Timestamp BotsNextTick = 0;
static Timestamp BotsNextRoll = 0;
static Timestamp BotsLastPlayerAt = 0;
static RTPosition BasePosition[2];
static UInt8 GateMap[WAR_BOT_CELLS];  /* base (1 ou 2) cujo portao fecha a celula */
static UInt16* PathFields = NULL;     /* [nacao][ponto][celula]: passos ate o ponto */
static Int32 PathPointCount = 0;
static Bool PanelBlocked[2][UINT8_MAX + 1]; /* [nacao][painel]: nenhum bot conseguiu chegar nele nesta guerra */

static Int32 BotCell(Int32 X, Int32 Y) {
    return X + Y * RUNTIME_WORLD_SIZE;
}

static UInt16* BotField(UInt8 Nation, Int32 Point) {
    return PathFields + ((Nation - 1) * PathPointCount + Point) * WAR_BOT_CELLS;
}

Void NationWarBotsEnable(Bool Enabled) {
    BotsEnabled = Enabled;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bots %s", Enabled ? "enabled" : "disabled");
}

Int32 NationWarBotsCount(UInt8 Nation) {
    if (!BotsRunning || (Nation != 1 && Nation != 2)) return 0;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) if (Bots[Nation - 1][Index].Enlisted) Count++;
    return Count;
}

/* ---- caminhos ---- */

/* Passos de cada celula ate as vizinhas do ponto. O caminho para qualquer lugar que nao seja a base inimiga nunca passa por dentro dela. */
static Void BotBuildField(RTRuntimeRef Runtime, RTWorldRef World, const NationWarPoint* Point, UInt8 Nation, Int32 Radius, UInt16* Field) {
    static Int32 Queue[WAR_BOT_CELLS];
    static const Int8 DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    const UInt8 Closed = Point->FortID == 3 - Nation ? 0 : (UInt8)(3 - Nation);
    Int32 Head = 0, Tail = 0;
    for (Int32 Cell = 0; Cell < WAR_BOT_CELLS; Cell++) Field[Cell] = WAR_BOT_NO_PATH;
    for (Int32 Y = Point->Y - Radius; Y <= Point->Y + Radius; Y++) {
        for (Int32 X = Point->X - Radius; X <= Point->X + Radius; X++) {
            if (RTWorldIsTileColliding(Runtime, World, X, Y, RUNTIME_WORLD_TILE_WALL)) continue;
            Field[BotCell(X, Y)] = 0;
            Queue[Tail++] = BotCell(X, Y);
        }
    }
    while (Head < Tail) {
        const Int32 Cell = Queue[Head++];
        const Int32 X = Cell % RUNTIME_WORLD_SIZE, Y = Cell / RUNTIME_WORLD_SIZE;
        for (Int32 Side = 0; Side < 8; Side++) {
            const Int32 NX = X + DX[Side], NY = Y + DY[Side];
            if (RTWorldIsTileColliding(Runtime, World, NX, NY, RUNTIME_WORLD_TILE_WALL)) continue; /* fora do mapa tambem */
            const Int32 Next = BotCell(NX, NY);
            if (Field[Next] != WAR_BOT_NO_PATH || (Closed && GateMap[Next] == Closed)) continue;
            /* Na diagonal, sem raspar na quina da parede */
            if (Side >= 4 && (RTWorldIsTileColliding(Runtime, World, NX, Y, RUNTIME_WORLD_TILE_WALL) ||
                RTWorldIsTileColliding(Runtime, World, X, NY, RUNTIME_WORLD_TILE_WALL))) continue;
            Field[Next] = (UInt16)(Field[Cell] + 1);
            Queue[Tail++] = Next;
        }
    }
}

static Bool BotLoadPaths(ServerContextRef Server, RTWorldRef World) {
    if (PathFields) return true;
    const Int32 Count = NationWarFieldPointCount();
    if (Count <= 0 || Count > WAR_BOT_MAX_POINTS || !World->Tiles) return false;
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        if (!NationWarBasePosition(Server->Runtime, World->WorldIndex, Nation, &BasePosition[Nation - 1].X, &BasePosition[Nation - 1].Y)) return false;
    }
    PathFields = malloc(sizeof(UInt16) * 2 * (size_t)Count * WAR_BOT_CELLS);
    if (!PathFields) return false;
    PathPointCount = Count;
    for (Int32 Cell = 0; Cell < WAR_BOT_CELLS; Cell++) {
        GateMap[Cell] = (UInt8)NationWarFieldGateCell(Cell % RUNTIME_WORLD_SIZE, Cell / RUNTIME_WORLD_SIZE, NULL);
    }
    Int32 Unreachable = 0;
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        const Int32 Home = BotCell(BasePosition[Nation - 1].X, BasePosition[Nation - 1].Y);
        for (Int32 Index = 0; Index < Count; Index++) {
            NationWarPoint Point;
            UInt16* Field = BotField(Nation, Index);
            NationWarFieldPoint(Server, Index, &Point);
            /* O Nucleo pode estar sobre parede: abre o circulo ate achar chao que se alcance da base */
            for (Int32 Radius = 1; Radius <= 6; Radius++) {
                BotBuildField(Server->Runtime, World, &Point, Nation, Radius, Field);
                if (Field[Home] != WAR_BOT_NO_PATH) break;
            }
            if (Field[Home] != WAR_BOT_NO_PATH) continue;
            Unreachable++;
            LogMessageFormat(LOG_LEVEL_ERROR, "NATION_WAR bots: no path from the base of nation %u to fort %d (%d,%d)", (UInt32)Nation, Point.FortID,
                Point.X, Point.Y);
        }
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bots paths ready: points=%d unreachable=%d bases=(%d,%d) (%d,%d)", Count, Unreachable,
        BasePosition[0].X, BasePosition[0].Y, BasePosition[1].X, BasePosition[1].Y);
    return true;
}

/* Linha reta livre de parede e de portao inimigo (mesmo percurso do RTWorldTraceMovement) */
static Bool BotLineClear(ServerContextRef Server, RTWorldRef World, UInt8 Nation, Int32 StartX, Int32 StartY, Int32 EndX, Int32 EndY) {
    if (!RTWorldTraceMovement(Server->Runtime, World, StartX, StartY, EndX, EndY, NULL, NULL, RUNTIME_WORLD_TILE_WALL, 0)) return false;
    const Int32 DX = ABS(EndX - StartX), DY = ABS(EndY - StartY);
    const Int32 StepX = EndX > StartX ? 1 : -1, StepY = EndY > StartY ? 1 : -1;
    Int32 X = StartX, Y = StartY, IX = 0, IY = 0;
    while (IX < DX || IY < DY) {
        const Int32 CrossX = (2 * IX + 1) * DY, CrossY = (2 * IY + 1) * DX;
        if (CrossX <= CrossY) { X += StepX; IX++; }
        if (CrossY <= CrossX) { Y += StepY; IY++; }
        if (GateMap[BotCell(X, Y)] && NationWarFieldClosedGate(Server, X, Y, Nation)) return false;
    }
    return true;
}

/* ---- o que os jogadores veem ---- */

static ClientContextRef BotClientAt(ServerContextRef Server, Int32 Index, RTCharacterRef* OutCharacter) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    *OutCharacter = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    return *OutCharacter ? Client : NULL;
}

static Void BotSendSpawn(ServerContextRef Server, ClientContextRef Client, const WarBot* Bot, RTCharacterRef Character) {
    UInt8 Wire[8 + 0x9e + MAX_CHARACTER_NAME_LENGTH + 2 + 21 * RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT + 21 * 10];
    if (!Ep42BuildCharacterSpawn(Character->CharacterIndex, (CString)Bot->Name, Character, Wire, sizeof(Wire))) return;
    Wire[7] = 0x32; /* entrou na vista andando; para quem ja o via, atualiza */
    SocketSend(Server->ClientSocket, Client->Connection, Wire);
}

static Void BotBroadcast(ServerContextRef Server, RTWorldRef World, RTCharacterRef Character, Void* Packet) {
    BroadcastVisibleToWorld(Server, World, kEntityNull, Character, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Packet);
}

/* Entra e sai da vista de cada jogador, com o mesmo raio dos personagens */
static Void BotSyncViewers(ServerContextRef Server, WarBot* Bot, RTCharacterRef Character) {
    Bool Seen[WAR_BOT_MAX_VIEWERS] = { 0 };
    const Int32 ChunkX = Character->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    const Int32 ChunkY = Character->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Viewer = NULL;
        ClientContextRef Client = BotClientAt(Server, Index, &Viewer);
        /* ViewRefreshTimestamp: o mapa ainda carrega e o que chega agora se perde. Fica fora da lista e recebe o bot depois. */
        if (!Client || Client->ClientVersion != 681 || !Client->ViewChunkValid || Client->ViewRefreshTimestamp || Client->ReturnToSelectionPending ||
            Client->ChannelTransferNotified || Viewer->Info.Position.WorldID != Character->Info.Position.WorldID) continue;
        Int32 Known = 0;
        while (Known < Bot->ViewerCount && Bot->Viewers[Known] != (UInt32)Client->CharacterEntity.Serial) Known++;
        const Bool Visible = ABS(Client->ViewChunkX - ChunkX) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS &&
            ABS(Client->ViewChunkY - ChunkY) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS;
        if (Visible && Known == Bot->ViewerCount) {
            if (Known >= WAR_BOT_MAX_VIEWERS) continue;
            Bot->Viewers[Bot->ViewerCount++] = (UInt32)Client->CharacterEntity.Serial;
            BotSendSpawn(Server, Client, Bot, Character);
        } else if (!Visible && Known < Bot->ViewerCount) {
            S2C_DATA_CHARACTERS_DESPAWN* Packet = PacketInit(S2C_DATA_CHARACTERS_DESPAWN);
            Packet->Command = S2C_CHARACTERS_DESPAWN;
            Packet->CharacterIndex = Character->CharacterIndex;
            Packet->DespawnType = 0x11;
            SocketSend(Server->ClientSocket, Client->Connection, Packet);
            continue;
        }
        if (Visible) Seen[Known] = true;
    }
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < Bot->ViewerCount; Index++) if (Seen[Index]) Bot->Viewers[Kept++] = Bot->Viewers[Index];
    Bot->ViewerCount = Kept;
}

/* ---- entrar, sair e andar ---- */

/* Classe 1 a 9: elmo, traje, luvas, botas, mao direita e esquerda; conjuntos de Mithril e de SIGMetal */
static const Int32 kBotEquipment[2][9][6] = {
    {
        { 250, 115, 160, 205, 100, 0 }, { 0, 145, 190, 235, 55, 55 }, { 0, 146, 191, 236, 25, 25 },
        { 266, 131, 176, 221, 40, 40 }, { 251, 116, 161, 206, 70, 40 }, { 265, 130, 175, 220, 55, 25 },
        { 33554816, 33554817, 33554818, 33554819, 33554786, 0 }, { 33555790, 33555787, 33555788, 33555789, 40, 40 },
        { 0, 33557098, 33557099, 33557100, 25, 25 },
    },
    {
        { 1651, 1633, 1639, 1645, 1618, 0 }, { 0, 1637, 1643, 1649, 1615, 1615 }, { 0, 1638, 1644, 1650, 1613, 1613 },
        { 1654, 1636, 1642, 1648, 1614, 1614 }, { 1652, 1634, 1640, 1646, 1616, 1614 }, { 1653, 1635, 1641, 1647, 1615, 1613 },
        { 33554808, 33554809, 33554810, 33554811, 33554784, 0 }, { 33555782, 33555779, 33555780, 33555781, 1614, 1614 },
        { 0, 33557094, 33557095, 33557096, 1613, 1613 },
    },
};

static Bool BotCreate(ServerContextRef Server, WarBot* Bot) {
    if (Bot->Created) return true;
    RTRuntimeRef Runtime = Server->Runtime;
    if (Runtime->CharacterCount >= WAR_BOT_MAX_WORLD_CHARACTERS) return false;
    RTCharacterRef Character = RTRuntimeCreateCharacter(Runtime);
    Bot->Entity = Character->ID;
    Bot->Created = true;
    snprintf(Bot->Name, sizeof(Bot->Name), "%s_%02d", Bot->Nation == 1 ? "Capella" : "Procyon", Bot->Slot + 1);

    const Int32 Style = Bot->Slot % 9 + 1;
    Bot->Reach = Style == 3 || Style == 4 || Style >= 8 ? 6 : 2; /* magos e arqueiros batem de longe */
    Character->IsWarBot = true;
    Character->Nation = Bot->Nation;
    Character->CharacterIndex = WAR_BOT_INDEX_BASE + ((Bot->Nation - 1) * WAR_BOT_MAX_PER_NATION + Bot->Slot) * MAX_CHARACTER_COUNT;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = (UInt8)BotsLevel;
    Character->Info.Style.BattleStyle = Style & 7;
    Character->Info.Style.ExtendedBattleStyle = Style >> 3;
    Character->Info.Style.BattleRank = 20;
    Character->Info.Style.Gender = RandomRange(&BotsSeed, 0, 1);
    Character->Info.Style.Face = RandomRange(&BotsSeed, 0, 2);
    Character->Info.Style.HairStyle = RandomRange(&BotsSeed, 0, 3);
    Character->Info.Style.HairColor = RandomRange(&BotsSeed, 0, 3);
    Character->Info.Style.Unknown1 = 1;
    Character->Info.Style.ShowHelmed = 1;

    const Int32* Items = kBotEquipment[RandomRange(&BotsSeed, 0, 1)][Style - 1];
    const UInt64 Upgrade = (UInt64)RandomRange(&BotsSeed, 0, 15);
    for (Int32 Index = 0; Index < 6; Index++) {
        if (!Items[Index] || !RTRuntimeGetItemDataByIndex(Runtime, Items[Index])) continue;
        struct _RTItemSlot Slot = { 0 };
        Slot.Item.Serial = (UInt64)(UInt32)Items[Index];
        Slot.Item.UpgradeLevel = Upgrade;
        Slot.SlotIndex = (UInt16)Index; /* os seis primeiros slots do equipamento, na mesma ordem da tabela */
        RTEquipmentSetSlot(Runtime, &Character->EquipmentInfo, &Slot);
    }
    return true;
}

/* Passos da torre ate o destino do mapa de distancias, pela celula livre mais perto dele */
static Int32 BotTowerDistance(const UInt16* Field, const NationWarPanel* Panel) {
    Int32 Best = WAR_BOT_NO_PATH;
    for (Int32 Y = MAX(0, Panel->Y - WAR_BOT_TOWER_AREA); Y <= MIN(RUNTIME_WORLD_SIZE - 1, Panel->Y + WAR_BOT_TOWER_AREA); Y++) {
        for (Int32 X = MAX(0, Panel->X - WAR_BOT_TOWER_AREA); X <= MIN(RUNTIME_WORLD_SIZE - 1, Panel->X + WAR_BOT_TOWER_AREA); X++) {
            if (Field[BotCell(X, Y)] < Best) Best = Field[BotCell(X, Y)];
        }
    }
    return Best;
}

/* Celula livre em volta da torre, de onde se chega ao destino */
static Bool BotTowerCell(const UInt16* Field, const NationWarPanel* Panel, RTPosition* Out) {
    for (Int32 Try = 0; Try < 40; Try++) {
        const Int32 X = Panel->X + RandomRange(&BotsSeed, -WAR_BOT_TOWER_AREA, WAR_BOT_TOWER_AREA);
        const Int32 Y = Panel->Y + RandomRange(&BotsSeed, -WAR_BOT_TOWER_AREA, WAR_BOT_TOWER_AREA);
        if (X < 0 || Y < 0 || X >= RUNTIME_WORLD_SIZE || Y >= RUNTIME_WORLD_SIZE || Field[BotCell(X, Y)] == WAR_BOT_NO_PATH) continue;
        Out->X = X;
        Out->Y = Y;
        return true;
    }
    return false;
}

/* Torre pronta deste tipo que deixa o bot a menos de MaxDistance passos do alvo do esquadrao, a mais perto dele */
static Bool BotFindTower(const WarBot* Bot, Int32 Kind, const UInt16* Field, Int32 MaxDistance, NationWarPanel* Out) {
    Bool Found = false;
    for (Int32 Index = 0; Index < NationWarTowerPanelCount(); Index++) {
        NationWarPanel Panel;
        NationWarTowerPanel(Index, &Panel);
        if (Panel.Kind != Kind || !Panel.Ready || Panel.Nation != Bot->Nation) continue;
        const Int32 Distance = BotTowerDistance(Field, &Panel);
        if (Distance >= MaxDistance) continue;
        MaxDistance = Distance;
        *Out = Panel;
        Found = true;
    }
    return Found;
}

/* Onde o bot aparece: quem morreu, na torre de ressurreicao mais perto do alvo, se ela encurta o caminho; senao, na base. Base tomada pelo
 * inimigo: nunca nela; numa torre de ressurreicao ou ao lado do Nucleo de outro ponto da nacao (regra do usuario). false = nenhum lugar agora. */
static Bool BotEntryPosition(ServerContextRef Server, RTWorldRef World, const WarBot* Bot, RTPosition* Position) {
    const Bool HasBase = NationWarFieldFortOwner(Bot->Nation) == Bot->Nation;
    const Int32 Squad = Squads[Bot->Nation - 1][Bot->Slot / WAR_BOT_SQUAD_SIZE].Point;
    const Int32 Target = Squad >= 0 ? Squad : Bot->Nation - 1; /* sem alvo: a propria base (pontos 0 e 1) */
    const UInt16* Field = BotField(Bot->Nation, Target);
    const RTPosition Base = BasePosition[Bot->Nation - 1];
    const Int32 BaseDistance = HasBase ? Field[BotCell(Base.X, Base.Y)] : WAR_BOT_NO_PATH;
    NationWarPanel Place;
    if ((Bot->Returning || !HasBase) && BotFindTower(Bot, WAR_TOWER_TYPE_REVIVE, Field, BaseDistance, &Place) &&
        BotTowerCell(Field, &Place, Position)) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bot %s revives at the tower of fort %d", Bot->Name, Place.FortID);
        return true;
    }
    if (HasBase) {
        *Position = Base;
        for (Int32 Try = 0; Try < 12; Try++) {
            const Int32 X = Base.X + RandomRange(&BotsSeed, -5, 5), Y = Base.Y + RandomRange(&BotsSeed, -5, 5);
            if (!BotLineClear(Server, World, Bot->Nation, Base.X, Base.Y, X, Y)) continue;
            Position->X = X;
            Position->Y = Y;
            break;
        }
        return true;
    }

    Int32 BestDistance = WAR_BOT_NO_PATH;
    memset(&Place, 0, sizeof(Place));
    for (Int32 Index = 0; Index < PathPointCount; Index++) {
        NationWarPoint Point;
        if (!NationWarFieldPoint(Server, Index, &Point) || Point.Owner != Bot->Nation) continue;
        const NationWarPanel Core = { .FortID = Point.FortID, .X = Point.X, .Y = Point.Y };
        const Int32 Distance = BotTowerDistance(Field, &Core);
        if (Distance >= BestDistance) continue;
        BestDistance = Distance;
        Place = Core;
    }
    if (BestDistance == WAR_BOT_NO_PATH || !BotTowerCell(Field, &Place, Position)) return false;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bot %s enters at fort %d: the base is lost", Bot->Name, Place.FortID);
    return true;
}

/* Entra no mapa com a vida cheia */
static Bool BotPlace(ServerContextRef Server, RTWorldRef World, WarBot* Bot, Timestamp Now) {
    if (World->CharacterCount >= WAR_BOT_MAX_WORLD_CHARACTERS || !BotCreate(Server, Bot)) return false;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Bot->Entity);
    RTPosition Position;
    if (!BotEntryPosition(Server, World, Bot, &Position)) return false; /* tenta de novo em 5 s */
    RTMovementInitialize(Server->Runtime, &Character->Movement, Position.X, Position.Y, WAR_BOT_SPEED, RUNTIME_WORLD_TILE_WALL);
    Character->Info.Position.WorldID = World->WorldIndex;
    Character->Info.Position.X = Position.X;
    Character->Info.Position.Y = Position.Y;
    RTBuffListClear(&Character->BuffList);
    Int32* Values = Character->Attributes.Values;
    memset(Values, 0, sizeof(Character->Attributes.Values));
    Character->Attributes.IsCharacter = true;
    Values[RUNTIME_ATTRIBUTE_HP_MAX] = Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MAX(1000, Server->Config->NationWar.BotHP);
    Values[RUNTIME_ATTRIBUTE_MP_MAX] = Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = 10000;
    Values[RUNTIME_ATTRIBUTE_DEFENSE] = WAR_BOT_DEFENSE;
    Character->Info.Resource.DiffHP = 0;
    Character->Info.Resource.DiffMP = 0;

    Bot->InMap = true;
    Bot->Dead = false;
    Bot->NotifyStop = false;
    Bot->CaptureAt = 0;
    Bot->BuildPoint = -1;
    Bot->TeleportAt = 0;
    Bot->NextTeleportCheck = Now;
    Bot->LastHP = Values[RUNTIME_ATTRIBUTE_HP_MAX];
    Bot->NextThink = Now + (Timestamp)RandomRange(&BotsSeed, 200, 1500); /* para nao sairem todos no mesmo passo */
    Bot->NextAttack = Now;
    Bot->NextRegen = Now;
    Bot->ViewerCount = 0;
    RTWorldSpawnCharacter(Server->Runtime, World, Bot->Entity);
    return true;
}

static Void BotLeaveMap(ServerContextRef Server, RTWorldRef World, WarBot* Bot) {
    if (!Bot->InMap) return;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Bot->Entity);
    NationWarTowerBotCancel(Server, Character);
    Bot->BuildPoint = -1;
    Bot->TeleportAt = 0;
    RTWorldDespawnCharacter(Server->Runtime, World, Bot->Entity); /* avisa quem esta em volta */
    /* Sem vida e fora do mapa, os monstros que o tinham como alvo o largam na proxima volta */
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    Character->Info.Position.WorldID = 0;
    Bot->InMap = false;
    Bot->ViewerCount = 0;
}

static Void BotHalt(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character) {
    RTMovementRef Movement = &Character->Movement;
    if (!Movement->IsMoving && !Bot->NotifyStop) return;
    Movement->PositionEnd = Movement->PositionCurrent;
    RTMovementEndDeadReckoning(Server->Runtime, Movement);
    Bot->NotifyStop = false;
    S2C_DATA_MOVEMENT_END* Packet = PacketInit(S2C_DATA_MOVEMENT_END);
    Packet->Command = S2C_MOVEMENT_END;
    Packet->CharacterIndex = Character->CharacterIndex;
    Packet->Position.X = Movement->PositionCurrent.X;
    Packet->Position.Y = Movement->PositionCurrent.Y;
    BotBroadcast(Server, World, Character, Packet);
}

static Void BotWalk(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, Int32 X, Int32 Y) {
    RTMovementRef Movement = &Character->Movement;
    Movement->PositionBegin = Movement->PositionCurrent;
    Movement->PositionEnd.X = X;
    Movement->PositionEnd.Y = Y;
    Movement->Waypoints[0] = Movement->PositionBegin;
    Movement->Waypoints[1] = Movement->PositionEnd;
    Movement->WaypointCount = 2;
    RTMovementStartDeadReckoning(Server->Runtime, Movement);
    Bot->NotifyStop = false;
    S2C_DATA_MOVEMENT_BEGIN* Packet = PacketInit(S2C_DATA_MOVEMENT_BEGIN);
    Packet->Command = S2C_MOVEMENT_BEGIN;
    Packet->CharacterIndex = Character->CharacterIndex;
    Packet->TickCount = (UInt32)Movement->TickCount;
    Packet->PositionBegin.X = Movement->PositionBegin.X;
    Packet->PositionBegin.Y = Movement->PositionBegin.Y;
    Packet->PositionEnd.X = X;
    Packet->PositionEnd.Y = Y;
    BotBroadcast(Server, World, Character, Packet);
}

/* Desce o mapa de distancias ate WAR_BOT_LEG celulas em linha reta. Devolve o portao inimigo que fecha o caminho, se for o proximo passo. */
static RTMobRef BotFollowPath(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, const UInt16* Field) {
    static const Int8 DX[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, DY[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
    const Int32 StartX = Character->Movement.PositionCurrent.X, StartY = Character->Movement.PositionCurrent.Y;
    Int32 X = StartX, Y = StartY, BestX = StartX, BestY = StartY;
    RTMobRef Gate = NULL;
    for (Int32 Step = 0; Step < WAR_BOT_LEG; Step++) {
        const UInt16 Here = Field[BotCell(X, Y)];
        if (!Here || Here == WAR_BOT_NO_PATH) break;
        /* Entre os vizinhos que aproximam, um ao acaso: o grupo se espalha em vez de andar em fila */
        Int32 NextX = -1, NextY = -1, Choices = 0;
        for (Int32 Side = 0; Side < 8; Side++) {
            const Int32 NX = X + DX[Side], NY = Y + DY[Side];
            if (NX < 0 || NY < 0 || NX >= RUNTIME_WORLD_SIZE || NY >= RUNTIME_WORLD_SIZE || Field[BotCell(NX, NY)] >= Here) continue;
            if (Side >= 4 && (RTWorldIsTileColliding(Server->Runtime, World, NX, Y, RUNTIME_WORLD_TILE_WALL) ||
                RTWorldIsTileColliding(Server->Runtime, World, X, NY, RUNTIME_WORLD_TILE_WALL))) continue;
            if (RandomRange(&BotsSeed, 0, Choices++) == 0) {
                NextX = NX;
                NextY = NY;
            }
        }
        if (!Choices) break;
        if (GateMap[BotCell(NextX, NextY)]) {
            Gate = NationWarFieldClosedGate(Server, NextX, NextY, Bot->Nation);
            if (Gate) break;
        }
        if (!BotLineClear(Server, World, Bot->Nation, StartX, StartY, NextX, NextY)) break;
        X = BestX = NextX;
        Y = BestY = NextY;
    }
    if (BestX == StartX && BestY == StartY) return Gate;
    BotWalk(Server, World, Bot, Character, BestX, BestY);
    return NULL;
}

/* ---- luta ---- */

/* Dano de um golpe, sem passar da vida do alvo */
static Int32 BotRollDamage(ServerContextRef Server, Int32 TargetHP, UInt8* OutAttackType) {
    const Int64 Base = MAX(1, MIN(100000000, Server->Config->NationWar.BotDamage));
    Int64 Damage = Base * RandomRange(&BotsSeed, 80, 120) / 100;
    *OutAttackType = RandomRange(&BotsSeed, 0, 99) < 15 ? RUNTIME_ATTACK_TYPE_CRITICAL : RUNTIME_ATTACK_TYPE_NORMAL;
    if (*OutAttackType == RUNTIME_ATTACK_TYPE_CRITICAL) Damage = Damage * 3 / 2;
    return (Int32)MIN((Int64)TargetHP, MAX(1, Damage));
}

static Void BotNotifyHit(ServerContextRef Server, RTWorldRef World, RTCharacterRef Character, RTEntity Target, UInt8 TargetType, UInt8 AttackType, Int32 TargetHP) {
    S2C_DATA_NFY_ATTACK_TO_MOB* Packet = PacketInit(S2C_DATA_NFY_ATTACK_TO_MOB);
    Packet->Command = S2C_NFY_ATTACK_TO_MOB;
    Packet->AttackType = AttackType;
    Packet->CharacterIndex = Character->CharacterIndex;
    Packet->Mob = Target;
    Packet->MobIDType = TargetType;
    Packet->MobHP = (UInt64)MAX(0, TargetHP);
    Packet->CharacterHP = (UInt64)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    BotBroadcast(Server, World, Character, Packet);
}

static Bool BotCanSwing(WarBot* Bot, Timestamp Now) {
    if (Now < Bot->NextAttack) return false;
    Bot->NextAttack = Now + WAR_BOT_ATTACK_MS + (Timestamp)RandomRange(&BotsSeed, 0, 200);
    return true;
}

static Void BotHitMob(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, RTMobRef Mob, Timestamp Now) {
    if (!RTMobIsAlive(Mob) || RTMobIsWarAlly(Mob, Bot->Nation) || RTWorldMobIsImmune(Server->Runtime, World, Mob) || !BotCanSwing(Bot, Now)) return;
    UInt8 AttackType = 0;
    const Int32 Damage = BotRollDamage(Server, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT], &AttackType);
    RTMobApplyDamage(Server->Runtime, World, Mob, Bot->Entity, Damage);
    BotNotifyHit(Server, World, Character, Mob->ID, RUNTIME_ENTITY_TYPE_MOB, AttackType, Mob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
}

/* Em bot, o dano da configuracao. Em jogador, uma porcentagem da vida dele: um valor fixo mataria uns num golpe e nao faria nada em outros. */
static Void BotHitCharacter(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, RTCharacterRef Target, Timestamp Now) {
    if (!BotCanSwing(Bot, Now)) return;
    const Int32 TargetHP = Target->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];
    UInt8 AttackType = 0;
    Int32 Damage = 0;
    if (Target->IsWarBot) {
        Damage = BotRollDamage(Server, TargetHP, &AttackType);
    } else {
        const Int32 Roll = RandomRange(&BotsSeed, 0, 99);
        const Int64 Percent = MAX(0, MIN(100, Server->Config->NationWar.BotPlayerDamagePercent));
        Int64 Wanted = (Int64)Target->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] * Percent / 100 * RandomRange(&BotsSeed, 80, 120) / 100;
        AttackType = Roll < 10 ? RUNTIME_ATTACK_TYPE_MISS : Roll < 25 ? RUNTIME_ATTACK_TYPE_CRITICAL : RUNTIME_ATTACK_TYPE_NORMAL;
        if (AttackType == RUNTIME_ATTACK_TYPE_CRITICAL) Wanted = Wanted * 3 / 2;
        if (Wanted < 1) Wanted = 1;
        if (Wanted > TargetHP) Wanted = TargetHP;
        Damage = AttackType == RUNTIME_ATTACK_TYPE_MISS ? 0 : (Int32)Wanted;
    }
    RTCharacterApplyDamage(Server->Runtime, Target, Bot->Entity, Damage);
    NationWarNotifyHit(Server, World, Character, Target, AttackType, Damage);
    if (RTCharacterIsAlive(Server->Runtime, Target)) return;
    NationWarFieldCountKill(Bot->Nation);
    if (Target->IsWarBot) return;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bot %s killed a player: character_index=%u damage=%d", Bot->Name, (UInt32)Target->CharacterIndex, Damage);
}

/* Bot ou jogador inimigo a vista, o mais perto */
static RTCharacterRef BotNearestEnemy(ServerContextRef Server, RTWorldRef World, const WarBot* Bot, RTCharacterRef Character, Int32* OutDistance) {
    RTCharacterRef Best = NULL;
    Int32 BestDistance = WAR_BOT_SIGHT + 1;
    const Int32 X = Character->Movement.PositionCurrent.X, Y = Character->Movement.PositionCurrent.Y;
    for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
        WarBot* Enemy = &Bots[2 - Bot->Nation][Index]; /* a outra nacao: 1 -> [1], 2 -> [0] */
        if (!Enemy->InMap || Enemy->Dead) continue;
        RTCharacterRef Other = RTRuntimeGetCharacter(Server->Runtime, Enemy->Entity);
        if (!RTCharacterIsAlive(Server->Runtime, Other)) continue;
        const Int32 EX = Other->Movement.PositionCurrent.X, EY = Other->Movement.PositionCurrent.Y;
        const Int32 Distance = RTCalculateDistance(X, Y, EX, EY);
        if (Distance >= BestDistance || !BotLineClear(Server, World, Bot->Nation, X, Y, EX, EY)) continue;
        Best = Other;
        BestDistance = Distance;
    }
    for (Int32 Index = 0; Server->Config->NationWar.BotPlayerDamagePercent > 0 && Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Player = NULL;
        ClientContextRef Client = BotClientAt(Server, Index, &Player);
        /* Enquanto o mapa dele carrega (ViewRefreshTimestamp) ninguem o ataca */
        if (!Client || !Client->ViewChunkValid || Client->ViewRefreshTimestamp || Client->ReturnToSelectionPending || Client->ChannelTransferNotified ||
            Player->Info.Position.WorldID != World->WorldIndex || !NationWarIsEnemy(Character, Player) ||
            !RTCharacterIsAlive(Server->Runtime, Player)) continue;
        RTMovementUpdateDeadReckoning(Server->Runtime, &Player->Movement);
        const Int32 EX = Player->Movement.PositionCurrent.X, EY = Player->Movement.PositionCurrent.Y;
        const Int32 Distance = RTCalculateDistance(X, Y, EX, EY);
        if (Distance >= BestDistance || !BotLineClear(Server, World, Bot->Nation, X, Y, EX, EY)) continue;
        Best = Player;
        BestDistance = Distance;
    }
    *OutDistance = BestDistance;
    return Best;
}

/* ---- decisao ---- */

/* Anda em linha reta ate o alvo ficar ao alcance. false = ha parede ou portao no meio. */
static Bool BotApproach(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, Int32 TargetX, Int32 TargetY) {
    const RTMovementRef Movement = &Character->Movement;
    const Int32 X = Movement->PositionCurrent.X, Y = Movement->PositionCurrent.Y;
    const Int32 Distance = RTCalculateDistance(X, Y, TargetX, TargetY), Steps = MIN(WAR_BOT_LEG, Distance - Bot->Reach + 1);
    if (Distance <= Bot->Reach) return false;
    /* Ja esta indo para perto dele: nao recomeca o passo a cada decisao */
    if (Movement->IsMoving && RTCalculateDistance(Movement->PositionEnd.X, Movement->PositionEnd.Y, TargetX, TargetY) <= Bot->Reach) return true;
    const Int32 EndX = X + (TargetX - X) * Steps / Distance, EndY = Y + (TargetY - Y) * Steps / Distance;
    if ((EndX == X && EndY == Y) || !BotLineClear(Server, World, Bot->Nation, X, Y, EndX, EndY)) return false;
    BotWalk(Server, World, Bot, Character, EndX, EndY);
    return true;
}

/* true = ha inimigo por perto e o bot cuida dele */
static Bool BotFight(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, Timestamp Now) {
    Int32 Distance = 0;
    RTCharacterRef Enemy = BotNearestEnemy(Server, World, Bot, Character, &Distance);
    if (!Enemy) return false;
    Bot->CaptureAt = 0;
    if (Distance <= Bot->Reach) {
        BotHalt(Server, World, Bot, Character);
        BotHitCharacter(Server, World, Bot, Character, Enemy, Now);
        return true;
    }
    return BotApproach(Server, World, Bot, Character, Enemy->Movement.PositionCurrent.X, Enemy->Movement.PositionCurrent.Y);
}

/* ---- Torres Arcanas ---- */

/* O que falta construir na fortaleza e o painel livre mais perto. false = nada a fazer. */
static Bool BotNextPanel(UInt8 Nation, Int32 FortID, Int32 X, Int32 Y, NationWarPanel* Out, Int32* OutKind) {
    Int32 Total = 0, BestDistance = INT32_MAX;
    Bool Has[WAR_TOWER_TYPE_DEBUFF + 1] = { 0 };
    for (Int32 Index = 0; Index < NationWarTowerPanelCount(); Index++) {
        NationWarPanel Panel;
        NationWarTowerPanel(Index, &Panel);
        if (Panel.FortID != FortID) continue;
        Total++;
        if (Panel.Kind) {
            if (Panel.Kind <= WAR_TOWER_TYPE_DEBUFF) Has[Panel.Kind] = true;
            continue;
        }
        const Int32 Distance = RTCalculateDistance(X, Y, Panel.X, Panel.Y);
        if (PanelBlocked[Nation - 1][Panel.PanelID] || Distance >= BestDistance) continue;
        BestDistance = Distance;
        *Out = Panel;
    }
    *OutKind = !Has[WAR_TOWER_TYPE_REVIVE] ? WAR_TOWER_TYPE_REVIVE :
        Total < 3 ? 0 :
        !Has[WAR_TOWER_TYPE_TELEPORT] ? WAR_TOWER_TYPE_TELEPORT :
        !Has[WAR_TOWER_TYPE_ATTACK] ? WAR_TOWER_TYPE_ATTACK : 0;
    return *OutKind && BestDistance != INT32_MAX;
}

/* true = o bot esta cuidando das torres da fortaleza */
static Bool BotBuild(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, Timestamp Now) {
    if (Bot->BuildPoint < 0) return false;
    Bot->CaptureAt = 0;
    Bot->TeleportAt = 0;
    if (NationWarTowerBotWorking(Character)) {
        BotHalt(Server, World, Bot, Character);
        Bot->BuildUntil = Now + WAR_BOT_BUILD_WALK_MS; /* o prazo do proximo painel comeca quando este fica pronto */
        return true;
    }
    const Int32 X = Character->Movement.PositionCurrent.X, Y = Character->Movement.PositionCurrent.Y;
    const UInt16* Field = BotField(Bot->Nation, Bot->BuildPoint);
    const Int32 Distance = Field[BotCell(X, Y)];
    NationWarPoint Point;
    NationWarPanel Panel;
    Int32 Kind = 0;
    if (Distance == WAR_BOT_NO_PATH || !NationWarFieldPoint(Server, Bot->BuildPoint, &Point) || Point.Owner != Bot->Nation ||
        !BotNextPanel(Bot->Nation, Point.FortID, X, Y, &Panel, &Kind)) {
        Bot->BuildPoint = -1;
        return false;
    }
    if (RTCalculateDistance(X, Y, Panel.X, Panel.Y) <= WAR_BOT_PANEL_REACH) {
        BotHalt(Server, World, Bot, Character);
        if (NationWarTowerBotBuild(Server, Character, Panel.PanelID, Kind)) return true;
        PanelBlocked[Bot->Nation - 1][Panel.PanelID] = true; /* este mapa nao tem esse tipo de torre: nao insiste */
        return true;
    }
    if (Now >= Bot->BuildUntil) {
        PanelBlocked[Bot->Nation - 1][Panel.PanelID] = true;
        LogMessageFormat(LOG_LEVEL_WARNING, "NATION_WAR bot %s could not reach panel %d of fort %d from (%d,%d)", Bot->Name, Panel.PanelID,
            Point.FortID, X, Y);
        Bot->BuildPoint = -1;
        return false;
    }
    if (Character->Movement.IsMoving) return true;
    /* Ja na fortaleza: reto ao painel. Com parede no meio, vai ao Nucleo e tenta de la. */
    if (Distance <= 20 && BotApproach(Server, World, Bot, Character, Panel.X, Panel.Y)) return true;
    /* Reto ha parede (fortaleza 21, 02/01/2027): qualquer celula a vista de onde o painel ja esteja ao alcance */
    Int32 BestX = -1, BestY = -1, BestStep = WAR_BOT_LEG + 1;
    for (Int32 CY = Y - WAR_BOT_LEG; Distance <= 20 && CY <= Y + WAR_BOT_LEG; CY++) {
        for (Int32 CX = X - WAR_BOT_LEG; CX <= X + WAR_BOT_LEG; CX++) {
            const Int32 Step = RTCalculateDistance(X, Y, CX, CY);
            if (!Step || Step >= BestStep || RTCalculateDistance(CX, CY, Panel.X, Panel.Y) > WAR_BOT_PANEL_REACH || CX < 0 || CY < 0 ||
                CX >= RUNTIME_WORLD_SIZE || CY >= RUNTIME_WORLD_SIZE || !BotLineClear(Server, World, Bot->Nation, X, Y, CX, CY)) continue;
            BestX = CX;
            BestY = CY;
            BestStep = Step;
        }
    }
    if (BestX >= 0) {
        BotWalk(Server, World, Bot, Character, BestX, BestY);
        return true;
    }
    if (Distance > 0) BotFollowPath(Server, World, Bot, Character, Field);
    if (!Character->Movement.IsMoving) BotHalt(Server, World, Bot, Character);
    return true;
}

/* Espera ao lado de uma torre de teletransporte e sai na mais perto do alvo. true = esperando ou acabou de viajar. */
static Bool BotUseTeleport(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, const UInt16* Field, Timestamp Now) {
    if (Bot->TeleportAt ? Now < Bot->TeleportAt : Now < Bot->NextTeleportCheck) return Bot->TeleportAt != 0;
    Bot->NextTeleportCheck = Now + 1000;
    const Int32 X = Character->Movement.PositionCurrent.X, Y = Character->Movement.PositionCurrent.Y;
    const Int32 Here = Field[BotCell(X, Y)];
    const Bool Waited = Bot->TeleportAt != 0;
    Bot->TeleportAt = 0;
    NationWarPanel Target;
    if (Here == WAR_BOT_NO_PATH || Here <= WAR_BOT_TELEPORT_GAIN ||
        !BotFindTower(Bot, WAR_TOWER_TYPE_TELEPORT, Field, Here - WAR_BOT_TELEPORT_GAIN, &Target)) return false;
    Bool Beside = false;
    for (Int32 Index = 0; Index < NationWarTowerPanelCount() && !Beside; Index++) {
        NationWarPanel Panel;
        NationWarTowerPanel(Index, &Panel);
        Beside = Panel.Kind == WAR_TOWER_TYPE_TELEPORT && Panel.Ready && Panel.Nation == Bot->Nation && Panel.PanelID != Target.PanelID &&
            RTCalculateDistance(X, Y, Panel.X, Panel.Y) <= Panel.Radius;
    }
    if (!Beside) return false;
    BotHalt(Server, World, Bot, Character);
    if (!Waited) { /* a mesma espera dos jogadores; a viagem e conferida de novo no fim dela */
        Bot->TeleportAt = Now + (Timestamp)MAX(1000, Target.Interval);
        return true;
    }
    RTPosition Position;
    if (!BotTowerCell(Field, &Target, &Position)) return false;
    RTWorldDespawnCharacter(Server->Runtime, World, Bot->Entity);
    RTMovementInitialize(Server->Runtime, &Character->Movement, Position.X, Position.Y, WAR_BOT_SPEED, RUNTIME_WORLD_TILE_WALL);
    Character->Info.Position.X = Position.X;
    Character->Info.Position.Y = Position.Y;
    Bot->ViewerCount = 0; /* quem o ve no destino recebe o bot de novo */
    Bot->NotifyStop = false;
    RTWorldSpawnCharacter(Server->Runtime, World, Bot->Entity);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bot %s teleported to fort %d: (%d,%d) to (%d,%d)", Bot->Name, Target.FortID, X, Y,
        Position.X, Position.Y);
    return true;
}

static Void BotPursueObjective(ServerContextRef Server, RTWorldRef World, WarBot* Bot, RTCharacterRef Character, Timestamp Now) {
    WarBotSquad* Squad = &Squads[Bot->Nation - 1][Bot->Slot / WAR_BOT_SQUAD_SIZE];
    NationWarPoint Point;
    if (Squad->Point < 0 || !NationWarFieldPoint(Server, Squad->Point, &Point)) {
        BotHalt(Server, World, Bot, Character);
        return;
    }
    const UInt16* Field = BotField(Bot->Nation, Squad->Point);
    const UInt16 Distance = Field[BotCell(Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y)];
    if (Distance == WAR_BOT_NO_PATH) { /* fora do chao conhecido: recomeca da base */
        LogMessageFormat(LOG_LEVEL_WARNING, "NATION_WAR bot %s has no path at (%d,%d)", Bot->Name, Character->Movement.PositionCurrent.X,
            Character->Movement.PositionCurrent.Y);
        BotLeaveMap(Server, World, Bot);
        Bot->RespawnAt = Now + 1000;
        return;
    }
    if (Point.Owner != Bot->Nation) {
        if (Point.Target) {
            const Int32 X = Character->Movement.PositionCurrent.X, Y = Character->Movement.PositionCurrent.Y;
            const RTPosition Mob = Point.Target->Movement.PositionCurrent;
            const Bool Moves = Point.Target->Data->CanMove; /* o Guardiao sai do Nucleo atras de quem o ataca */
            /* Barreira e Insignia podem estar sobre celula de parede: ali vale o caminho curto, que garante que nao ha muro no meio */
            const Bool Open = Moves ? BotLineClear(Server, World, Bot->Nation, X, Y, Mob.X, Mob.Y) : Distance <= Bot->Reach;
            if (Open && RTIsMobWithinAttackReach(Bot->Reach + (Moves ? 0 : 1), X, Y, Point.Target)) {
                BotHalt(Server, World, Bot, Character);
                BotHitMob(Server, World, Bot, Character, Point.Target, Now);
                return;
            }
            if (Open && Moves && RTCalculateDistance(X, Y, Mob.X, Mob.Y) <= WAR_BOT_SIGHT + 3 &&
                BotApproach(Server, World, Bot, Character, Mob.X, Mob.Y)) return;
        }
        if (!Point.Target && Point.CanCapture && Distance <= 2) {
            BotHalt(Server, World, Bot, Character);
            if (!Bot->CaptureAt) Bot->CaptureAt = Now + WAR_BOT_CAPTURE_MS;
            else if (Now >= Bot->CaptureAt) {
                Bot->CaptureAt = 0;
                if (NationWarFieldCapture(Server, NULL, Character, Point.FortID) == NATION_WAR_CORE_OK) Squad->NextPlan = 0;
            }
            return;
        }
    }
    Bot->CaptureAt = 0;
    if (Distance <= (Point.Owner == Bot->Nation ? 2 : 0)) {
        BotHalt(Server, World, Bot, Character);
        return;
    }
    if (BotUseTeleport(Server, World, Bot, Character, Field, Now)) return;
    if (Character->Movement.IsMoving) return;
    RTMobRef Gate = BotFollowPath(Server, World, Bot, Character, Field);
    if (Gate) {
        BotHalt(Server, World, Bot, Character);
        BotHitMob(Server, World, Bot, Character, Gate, Now);
    } else if (!Character->Movement.IsMoving) {
        BotHalt(Server, World, Bot, Character);
    }
}

static Void BotUpdateOne(ServerContextRef Server, RTWorldRef World, WarBot* Bot, Timestamp Now) {
    if (!Bot->InMap) {
        if (Now >= Bot->RespawnAt && !BotPlace(Server, World, Bot, Now)) Bot->RespawnAt = Now + 5000;
        return;
    }
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Bot->Entity);
    RTMovementUpdateDeadReckoning(Server->Runtime, &Character->Movement);

    if (!RTCharacterIsAlive(Server->Runtime, Character)) {
        if (!Bot->Dead) {
            Bot->Dead = true;
            Bot->Returning = true;
            Bot->BuildPoint = -1;
            Bot->TeleportAt = 0;
            NationWarTowerBotCancel(Server, Character);
            Bot->DeadAt = Now;
            Bot->NotifyStop = false;
            Character->Movement.PositionEnd = Character->Movement.PositionCurrent;
            RTMovementEndDeadReckoning(Server->Runtime, &Character->Movement);
        }
        if (Now >= Bot->DeadAt + WAR_BOT_CORPSE_MS) {
            BotLeaveMap(Server, World, Bot);
            Bot->RespawnAt = Bot->DeadAt + (Timestamp)MAX(5, MIN(600, Server->Config->NationWar.BotRespawnSeconds)) * 1000;
            return;
        }
        BotSyncViewers(Server, Bot, Character);
        return;
    }

    if (Character->Movement.IsMoving && !Character->Movement.IsDeadReckoning) { /* fim do trecho: decide na hora, sem parar entre um e outro */
        RTMovementEndDeadReckoning(Server->Runtime, &Character->Movement);
        Bot->NotifyStop = true;
        Bot->NextThink = 0;
    }

    /* Recupera a vida longe da luta */
    const Int32 HP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT], MaxHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    if (HP < Bot->LastHP) Bot->NextRegen = Now + WAR_BOT_REGEN_DELAY_MS;
    else if (HP < MaxHP && Now >= Bot->NextRegen) {
        Bot->NextRegen = Now + 1000;
        Character->Info.Resource.DiffHP = MAX(0, MaxHP - HP - (Int32)((Int64)MaxHP * WAR_BOT_REGEN_PERCENT / 100));
        Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = MaxHP - Character->Info.Resource.DiffHP;
    }
    Bot->LastHP = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT];

    BotSyncViewers(Server, Bot, Character);
    if (Now < Bot->NextThink) return;
    Bot->NextThink = Now + WAR_BOT_THINK_MS;
    if (BotFight(Server, World, Bot, Character, Now)) { /* larga a torre e a espera do teletransporte; retoma quando o inimigo cair */
        Bot->TeleportAt = 0;
        NationWarTowerBotCancel(Server, Character);
        return;
    }
    if (BotBuild(Server, World, Bot, Character, Now)) return;
    BotPursueObjective(Server, World, Bot, Character, Now);
}

/* ---- esquadroes ---- */

static Bool SquadHasBots(UInt8 Nation, Int32 Squad) {
    for (Int32 Index = 0; Index < WAR_BOT_SQUAD_SIZE; Index++) if (Bots[Nation - 1][Squad * WAR_BOT_SQUAD_SIZE + Index].Enlisted) return true;
    return false;
}

static Bool SquadPointTaken(UInt8 Nation, Int32 Squad, Int32 Point) {
    for (Int32 Index = 0; Index < WAR_BOT_MAX_SQUADS; Index++) {
        if (Index != Squad && Squads[Nation - 1][Index].Point == Point) return true;
    }
    return false;
}

/* Onde o esquadrao esta: o primeiro vivo no mapa, ou a base */
static Int32 SquadCell(ServerContextRef Server, UInt8 Nation, Int32 Squad) {
    for (Int32 Index = 0; Index < WAR_BOT_SQUAD_SIZE; Index++) {
        const WarBot* Bot = &Bots[Nation - 1][Squad * WAR_BOT_SQUAD_SIZE + Index];
        if (!Bot->InMap || Bot->Dead || Bot->BuildPoint >= 0) continue; /* o construtor ficou para tras */
        RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Bot->Entity);
        return BotCell(Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y);
    }
    return BotCell(BasePosition[Nation - 1].X, BasePosition[Nation - 1].Y);
}

enum {
    SQUAD_NEUTRAL,      /* fortaleza neutra que nenhum outro esquadrao escolheu */
    SQUAD_DEFEND,       /* ponto da nacao sob ataque, perto e sem outro esquadrao a caminho */
    SQUAD_ENEMY,        /* fortaleza inimiga (ou a propria base, se foi tomada) so dele */
    SQUAD_NEUTRAL_ANY,  /* as mesmas, mesmo que outro ja va */
    SQUAD_ENEMY_ANY,
    SQUAD_ENEMY_BASE,   /* por ultimo: nao sobrou nenhum outro ponto fora da nacao */
    SQUAD_CHOICES,
};

static Bool SquadPointFits(const NationWarPoint* Point, UInt8 Nation, Int32 Choice, Bool Taken, UInt16 Distance) {
    const Bool EnemyBase = Point->IsBase && Point->FortID != Nation;
    switch (Choice) {
    case SQUAD_NEUTRAL: return !Point->Owner && !Taken;
    case SQUAD_DEFEND: return Point->Owner == Nation && Point->Attacked && !Taken && Distance <= WAR_BOT_DEFEND_DISTANCE;
    case SQUAD_ENEMY: return Point->Owner == 3 - Nation && !EnemyBase && !Taken;
    case SQUAD_NEUTRAL_ANY: return !Point->Owner;
    case SQUAD_ENEMY_ANY: return Point->Owner == 3 - Nation && !EnemyBase;
    default: return Point->Owner == 3 - Nation && EnemyBase;
    }
}

static Void SquadPlan(ServerContextRef Server, UInt8 Nation, Int32 Index, Timestamp Now) {
    WarBotSquad* Squad = &Squads[Nation - 1][Index];
    if (!SquadHasBots(Nation, Index)) {
        Squad->Point = -1;
        return;
    }
    if (Now < Squad->NextPlan) return;
    Squad->NextPlan = Now + WAR_BOT_PLAN_MS;

    NationWarPoint Points[WAR_BOT_MAX_POINTS];
    for (Int32 Point = 0; Point < PathPointCount; Point++) if (!NationWarFieldPoint(Server, Point, &Points[Point])) return;
    const Int32 Cell = SquadCell(Server, Nation, Index);

    Int32 Best = -1;
    UInt16 BestDistance = WAR_BOT_NO_PATH;
    for (Int32 Choice = 0; Choice < SQUAD_CHOICES && Best < 0; Choice++) {
        /* Termina o que comecou: so troca de alvo quando o ponto muda de dono ou aparece algo de ordem maior */
        if (Squad->Point >= 0 && Points[Squad->Point].Owner == Squad->Owner &&
            SquadPointFits(&Points[Squad->Point], Nation, Choice, SquadPointTaken(Nation, Index, Squad->Point), 0)) return;
        for (Int32 Point = 0; Point < PathPointCount; Point++) {
            const UInt16 Distance = BotField(Nation, Point)[Cell];
            if (Distance >= BestDistance || !SquadPointFits(&Points[Point], Nation, Choice, SquadPointTaken(Nation, Index, Point), Distance)) continue;
            Best = Point;
            BestDistance = Distance;
        }
    }
    if (Best == Squad->Point && (Best < 0 || Points[Best].Owner == Squad->Owner)) return;
    Squad->Point = Best;
    Squad->Owner = Best >= 0 ? Points[Best].Owner : 0;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bots: nation=%u squad=%d goes to fort %d owner=%u distance=%d", (UInt32)Nation, Index + 1,
        Best >= 0 ? Points[Best].FortID : 0, (UInt32)Squad->Owner, Best >= 0 ? (Int32)BestDistance : 0);
}

/* Uma vez por segundo: em cada fortaleza da nacao com torre por construir, chama o bot livre mais perto */
static Void BotAssignBuilders(ServerContextRef Server, UInt8 Nation, Timestamp Now) {
    WarBot* Team = Bots[Nation - 1];
    Bool SquadBusy[WAR_BOT_MAX_SQUADS] = { 0 }, PointBusy[WAR_BOT_MAX_POINTS] = { 0 };
    Int32 Builders = 0;
    for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
        if (!Team[Index].InMap || Team[Index].BuildPoint < 0) continue;
        SquadBusy[Index / WAR_BOT_SQUAD_SIZE] = true;
        PointBusy[Team[Index].BuildPoint] = true;
        Builders++;
    }
    for (Int32 Index = 0; Index < PathPointCount && Builders < WAR_BOT_MAX_BUILDERS; Index++) {
        NationWarPoint Point;
        NationWarPanel Panel;
        Int32 Kind = 0;
        if (PointBusy[Index] || !NationWarFieldPoint(Server, Index, &Point) || Point.IsBase || Point.Owner != Nation || Point.Attacked ||
            !BotNextPanel(Nation, Point.FortID, Point.X, Point.Y, &Panel, &Kind)) continue;
        WarBot* Best = NULL;
        Int32 BestDistance = WAR_BOT_BUILDER_DISTANCE + 1;
        for (Int32 Slot = 0; Slot < WAR_BOT_MAX_PER_NATION; Slot++) {
            WarBot* Bot = &Team[Slot];
            if (!Bot->InMap || Bot->Dead || SquadBusy[Slot / WAR_BOT_SQUAD_SIZE]) continue;
            const RTPosition Position = RTRuntimeGetCharacter(Server->Runtime, Bot->Entity)->Movement.PositionCurrent;
            const Int32 Distance = BotField(Nation, Index)[BotCell(Position.X, Position.Y)];
            if (Distance >= BestDistance) continue;
            Best = Bot;
            BestDistance = Distance;
        }
        if (!Best) continue;
        Best->BuildPoint = Index;
        Best->BuildUntil = Now + WAR_BOT_BUILD_WALK_MS;
        SquadBusy[Best->Slot / WAR_BOT_SQUAD_SIZE] = true;
        Builders++;
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bot %s stays to build at fort %d: distance=%d", Best->Name, Point.FortID, BestDistance);
    }
}

/* ---- quantidade ---- */

/* Sai primeiro quem ninguem ve: morto esperando voltar, depois sem jogador por perto, depois o ultimo */
static Void BotDismissOne(ServerContextRef Server, RTWorldRef World, UInt8 Nation) {
    WarBot* Chosen = NULL;
    Int32 ChosenRank = -1;
    for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
        WarBot* Bot = &Bots[Nation - 1][Index];
        if (!Bot->Enlisted) continue;
        const Int32 Rank = !Bot->InMap ? 2 : !Bot->ViewerCount ? 1 : 0;
        if (Rank < ChosenRank) continue;
        Chosen = Bot;
        ChosenRank = Rank;
    }
    if (!Chosen) return;
    BotLeaveMap(Server, World, Chosen);
    Chosen->Enlisted = false;
}

/* Uma vez por segundo: bots + jogadores = BotsPerNation em cada nacao */
static Void BotRollCall(ServerContextRef Server, RTWorldRef World, Timestamp Now) {
    Int32 Players[3] = { 0 };
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        if (!BotClientAt(Server, Index, &Character)) continue;
        BotsLastPlayerAt = Now; /* o GM tambem conta como alguem assistindo */
        if (Character->Nation == 1 || Character->Nation == 2) Players[Character->Nation]++;
    }
    const Bool Empty = Server->Config->NationWar.BotsNeedPlayer && (!BotsLastPlayerAt || Now > BotsLastPlayerAt + WAR_BOT_NO_PLAYER_MS);
    const Int32 PerNation = MAX(0, MIN(WAR_BOT_MAX_PER_NATION, Server->Config->NationWar.BotsPerNation));
    Bool Changed = false;
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        const Int32 Wanted = Empty ? 0 : MAX(0, PerNation - Players[Nation]);
        Int32 Count = NationWarBotsCount(Nation);
        for (; Count > Wanted; Count--) {
            BotDismissOne(Server, World, Nation);
            Changed = true;
        }
        for (Int32 Index = 0; Index < PerNation && Count < Wanted; Index++) {
            WarBot* Bot = &Bots[Nation - 1][Index];
            if (Bot->Enlisted) continue;
            Bot->Enlisted = true;
            Bot->RespawnAt = Now;
            Count++;
            Changed = true;
        }
        if (Changed) {
            LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bots: nation=%u bots=%d players=%d", (UInt32)Nation, NationWarBotsCount(Nation),
                Players[Nation]);
        }
    }
    if (Changed) NationWarFieldBroadcastScore(Server); /* participantes do painel Informacao */
}

static Void BotsStop(ServerContextRef Server, RTWorldRef World) {
    Int32 Count = 0;
    for (Int32 Nation = 0; Nation < 2; Nation++) {
        for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
            if (Bots[Nation][Index].Enlisted) Count++;
            BotLeaveMap(Server, World, &Bots[Nation][Index]);
            Bots[Nation][Index].Enlisted = false;
        }
    }
    BotsRunning = false;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR bots left the field: %d", Count);
}

Void NationWarBotsUpdate(ServerContextRef Server, Bool InWar, Int32 Level) {
    if (!Server || !Server->Runtime || !Server->ClientSocket) return;
    const Bool Wanted = InWar && BotsEnabled && Server->Config->NationWar.BotsPerNation > 0 && NationWarFieldIsActive();
    if (!Wanted && !BotsRunning) return;
    const Timestamp Now = GetMonotonicMilliseconds();
    if (Wanted && BotsRunning && Now < BotsNextTick) return;
    BotsNextTick = Now + WAR_BOT_TICK_MS;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, Server->Config->NationWar.EntryWorldID);
    if (!World) return;
    if (!Wanted) return BotsStop(Server, World);

    if (!BotsRunning) {
        if (!BotLoadPaths(Server, World)) {
            static Bool Warned = false;
            if (!Warned) LogMessage(LOG_LEVEL_ERROR, "NATION_WAR bots: the war map has no usable paths");
            Warned = true;
            return;
        }
        BotsLevel = MAX(1, MIN(200, Level));
        for (UInt8 Nation = 1; Nation <= 2; Nation++) {
            for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
                Bots[Nation - 1][Index].Nation = Nation;
                Bots[Nation - 1][Index].Slot = Index;
                Bots[Nation - 1][Index].Returning = false;
            }
            for (Int32 Index = 0; Index < WAR_BOT_MAX_SQUADS; Index++) Squads[Nation - 1][Index] = (WarBotSquad){ .Point = -1 };
        }
        memset(PanelBlocked, 0, sizeof(PanelBlocked));
        BotsNextRoll = 0;
        BotsRunning = true;
    }
    if (Now >= BotsNextRoll) {
        BotsNextRoll = Now + 1000;
        BotRollCall(Server, World, Now);
        for (UInt8 Nation = 1; Nation <= 2; Nation++) BotAssignBuilders(Server, Nation, Now);
    }
    for (UInt8 Nation = 1; Nation <= 2; Nation++) {
        for (Int32 Index = 0; Index < WAR_BOT_MAX_SQUADS; Index++) SquadPlan(Server, Nation, Index, Now);
    }
    /* Uma nacao e depois a outra, trocando quem comeca: nenhuma bate sempre primeiro */
    static Int32 First = 0;
    First = 1 - First;
    for (Int32 Index = 0; Index < WAR_BOT_MAX_PER_NATION; Index++) {
        for (Int32 Turn = 0; Turn < 2; Turn++) {
            WarBot* Bot = &Bots[Turn ? 1 - First : First][Index];
            if (Bot->Enlisted) BotUpdateOne(Server, World, Bot, Now);
        }
    }
}
