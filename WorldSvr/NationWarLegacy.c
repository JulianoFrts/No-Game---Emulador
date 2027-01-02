#include "NationWar.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "Notification.h"
#include "CoreLib/Util.h"
#include "RuntimeLib/Item.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* Missao de Guerra: Bau do Legado e Arma do Legado.
 *
 * Cada base e fortaleza tem um Bau do Legado (monstro 649) ao lado do centro. Ele nasce quando uma nacao a toma e so ela o quebra e pega o
 * que cai: a arma e as tres pocoes de guerra (itens: Warmap6.scp [Link_Info] e World_drop.scp [World_BoxDrop] do mapa 15, EP36).
 * Os arquivos nao dizem quando o bau nasce (SpawnDefault 0): na tomada e deducao nossa, pela ajuda do jogo ("se voce ocupar uma base").
 *
 * A arma muda de forma e de bonus com a classe. Os 32 bits baixos das opcoes escolhem o grupo do Linkweapon.enc (1 a 5 = faixa do mapa); aqui
 * vai o 7, o mais forte que o cliente tem. Os 32 altos guardam a guerra em que ela nasceu.
 * Bonus do servidor: RuntimeLib/ItemEffects.c.
 *
 * Um jogador leva uma so. Se morrer, ela cai no chao e qualquer nacao pega (regra do usuario). Nada do bau, arma ou
 * pocao, sai da guerra: some ao deixar o campo, ao cair ou trocar de canal (login) e no fim da guerra. */

#define WAR_LEGACY_CHEST 649
#define WAR_LEGACY_OPTION_GROUP 7
#define WAR_LEGACY_CHEST_DELAY_MS 1000
#define WAR_LEGACY_GROUND_MS 180000 /* quanto a arma fica no chao; os outros itens somem em RUNTIME_DROP_LIFETIME_MS */
#define WAR_LEGACY_POTION_MAX 50
#define WAR_LEGACY_FIELD_WORLD 15

enum { WAR_LEGACY_STORAGE_INVENTORY = 1, WAR_LEGACY_STORAGE_EQUIPMENT = 2 };

_Static_assert(sizeof(S2C_DATA_NFY_ITEM_REMOVED) == 17, "S2C 423 size");
_Static_assert(offsetof(S2C_DATA_NFY_ITEM_REMOVED, SlotIndex) == 15, "S2C 423 slot");

/* Warmap6.scp [MMap] 32..44: o indice do monstro e a posicao do bau de cada fortaleza */
typedef struct {
    Int32 FortID;
    Int32 Mmid;
    Int32 X;
    Int32 Y;
    Int32 MobIndex;
    UInt8 Nation;
    Bool Alive;
} WarLegacyChest;

static WarLegacyChest Chests[] = {
    { 1, 32, 208, 208, -1, 0, false },
    { 2, 33, 48, 48, -1, 0, false },
    { 11, 34, 165, 180, -1, 0, false },
    { 12, 35, 180, 138, -1, 0, false },
    { 13, 36, 145, 231, -1, 0, false },
    { 14, 37, 112, 231, -1, 0, false },
    { 21, 38, 105, 34, -1, 0, false },
    { 22, 39, 134, 18, -1, 0, false },
    { 25, 40, 173, 54, -1, 0, false },
    { 26, 41, 94, 74, -1, 0, false },
    { 27, 42, 75, 119, -1, 0, false },
    { 28, 43, 122, 135, -1, 0, false },
    { 29, 44, 82, 201, -1, 0, false },
};
#define CHEST_COUNT ((Int32)(sizeof(Chests) / sizeof(Chests[0])))

static Int32 LegacyWorldID = 0;
static UInt32 LegacyStamp = 0; /* identifica a guerra em andamento */

static ClientContextRef LegacyClientAt(ServerContextRef Server, Int32 Index, RTCharacterRef* OutCharacter) {
    SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
    ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
    if (!Client || !Client->Connection || !Client->CharacterEntity.Serial ||
        (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) return NULL;
    *OutCharacter = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    return *OutCharacter ? Client : NULL;
}

Void NationWarLegacyLoad(ServerContextRef Server, Int32 WorldID) {
    LegacyWorldID = 0;
    LegacyStamp = 0;
    for (Int32 Index = 0; Index < CHEST_COUNT; Index++) {
        Chests[Index].MobIndex = -1;
        Chests[Index].Nation = 0;
        Chests[Index].Alive = false;
    }
    RTWorldRef World = Server && Server->Runtime ? RTRuntimeGetWorldByID(Server->Runtime, WorldID) : NULL;
    if (!World) return;
    LegacyWorldID = WorldID;
    Server->Runtime->Config.LegacyWeaponWorldID = WorldID;
    RTItemDataRef Weapon = RTRuntimeGetItemDataByIndex(Server->Runtime, RUNTIME_ITEM_LEGACY_WEAPON_ID);
    Int32 Created = 0;
    for (Int32 Index = 0; Weapon && WorldID == WAR_LEGACY_FIELD_WORLD && Index < CHEST_COUNT; Index++) {
        WarLegacyChest* Chest = &Chests[Index];
        Chest->MobIndex = NationWarFieldCreateMob(Server->Runtime, World, Chest->Mmid, WAR_LEGACY_CHEST, Chest->X, Chest->Y, 1);
        RTMobRef Mob = NationWarFieldMob(Server, Chest->MobIndex);
        if (!Mob) continue;
        Mob->NoDrop = true;
        Created++;
    }
    LogMessageFormat(Created ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "NATION_WAR legacy chests loaded: chests=%d weapon_type=%d", Created,
        Weapon ? Weapon->ItemType : 0);
}

static Void LegacyClearChests(ServerContextRef Server) {
    for (Int32 Index = 0; Index < CHEST_COUNT; Index++) {
        NationWarFieldDespawnMob(Server, NationWarFieldMob(Server, Chests[Index].MobIndex));
        Chests[Index].Nation = 0;
        Chests[Index].Alive = false;
    }
}

Bool NationWarLegacyHolds(RTCharacterRef Character) {
    for (UInt32 Index = 0; Index < Character->EquipmentInfo.Count; Index++) {
        if (RTItemIsLegacyWeapon(Character->EquipmentInfo.Slots[Index].Item)) return true;
    }
    for (UInt32 Index = 0; Index < Character->InventoryInfo.Count; Index++) {
        if (RTItemIsLegacyWeapon(Character->InventoryInfo.Slots[Index].Item)) return true;
    }
    return false;
}

static Void LegacyNotifyRemoved(ServerContextRef Server, ClientContextRef Client, const struct _RTItemSlot* Slot, UInt8 Storage) {
    S2C_DATA_NFY_ITEM_REMOVED* Packet = PacketInit(S2C_DATA_NFY_ITEM_REMOVED);
    Packet->Command = S2C_NFY_ITEM_REMOVED;
    Packet->ItemSerial = Slot->Item.Serial;
    Packet->Storage = Storage;
    Packet->SlotIndex = (UInt16)Slot->SlotIndex;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

/* Tira do jogador, no servidor e na tela, a arma (WeaponOnly) ou tudo o que veio do bau. Devolve quantos slots limpou. */
static Int32 LegacyTake(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character, Bool WeaponOnly) {
    Int32 Taken = 0;
    Bool Equipped = false;
    for (Int32 Index = (Int32)Character->EquipmentInfo.Count - 1; Index >= 0; Index--) {
        struct _RTItemSlot Slot = Character->EquipmentInfo.Slots[Index];
        if (!RTItemIsLegacyWeapon(Slot.Item) || !RTEquipmentClearSlot(Server->Runtime, &Character->EquipmentInfo, Slot.SlotIndex)) continue;
        LegacyNotifyRemoved(Server, Client, &Slot, WAR_LEGACY_STORAGE_EQUIPMENT);
        Equipped = true;
        Taken++;
    }
    for (Int32 Index = (Int32)Character->InventoryInfo.Count - 1; Index >= 0; Index--) {
        struct _RTItemSlot Slot = Character->InventoryInfo.Slots[Index];
        if (WeaponOnly ? !RTItemIsLegacyWeapon(Slot.Item) : !RTItemIsWarOnly(Slot.Item)) continue;
        if (!RTInventoryClearSlot(Server->Runtime, &Character->InventoryInfo, Slot.SlotIndex)) continue;
        LegacyNotifyRemoved(Server, Client, &Slot, WAR_LEGACY_STORAGE_INVENTORY);
        Taken++;
    }
    if (!Taken) return 0;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_EQUIPMENT | RUNTIME_CHARACTER_SYNC_INVENTORY;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
    if (Equipped) {
        RTCharacterRefreshEquipmentAttributes(Server->Runtime, Character);
        if (RTCharacterIsAlive(Server->Runtime, Character)) ServerBroadcastWardrobeAppearance(Server, Client);
    }
    return Taken;
}

static RTWorldItemRef LegacyDropItem(ServerContextRef Server, RTWorldRef World, UInt32 ItemID, UInt64 Options, Int32 X, Int32 Y, UInt8 Nation) {
    RTItem Item = { .Serial = ItemID };
    RTWorldItemRef Dropped = RTWorldSpawnItem(Server->Runtime, World, kEntityNull, Item, Options, X, Y);
    if (!Dropped) return NULL;
    Dropped->DurationIndex = 31; /* sem prazo */
    Dropped->ReservedNation = Nation;
    return Dropped;
}

/* A hora no futuro so adia a limpeza do RTWorldUpdate */
static Void LegacyDropWeapon(ServerContextRef Server, RTWorldRef World, Int32 X, Int32 Y, UInt8 Nation) {
    RTWorldItemRef Dropped = LegacyDropItem(Server, World, RUNTIME_ITEM_LEGACY_WEAPON_ID,
        ((UInt64)LegacyStamp << 32) | WAR_LEGACY_OPTION_GROUP, X, Y, Nation);
    if (Dropped) Dropped->Timestamp += WAR_LEGACY_GROUND_MS - RUNTIME_DROP_LIFETIME_MS;
}

/* As tres pocoes de guerra, LegacyPotionCount de cada (pedido do usuario em 02/01/2027). No oficial eram duas sorteadas, 3 de cada
 * (World_BoxDrop do mapa 15: Esquiva 34%, Ataque 33% e Mestre 33%). */
static Void LegacyOpenChest(ServerContextRef Server, RTWorldRef World, const WarLegacyChest* Chest) {
    static const struct { UInt32 ItemID; Int8 DX; Int8 DY; } Potions[] = { { 1532, -1, 0 }, { 33556186, 1, 0 }, { 33556187, 0, 1 } };
    const Int32 Count = MAX(1, MIN(WAR_LEGACY_POTION_MAX, Server->Config->NationWar.LegacyPotionCount));
    LegacyDropWeapon(Server, World, Chest->X, Chest->Y, Chest->Nation);
    for (Int32 Index = 0; Index < (Int32)(sizeof(Potions) / sizeof(Potions[0])); Index++) {
        /* Acima da pilha do item, o numero deixaria de valer como quantidade (RTItemOptionsAreStackCount) */
        RTItemDataRef Data = RTRuntimeGetItemDataByIndex(Server->Runtime, Potions[Index].ItemID);
        if (!Data) continue;
        const Int32 Stack = MAX(1, MIN(Count, Data->MaxStackSize));
        Int32 X = Chest->X + Potions[Index].DX, Y = Chest->Y + Potions[Index].DY;
        if (RTWorldIsTileColliding(Server->Runtime, World, X, Y, RUNTIME_WORLD_TILE_WALL)) {
            X = Chest->X;
            Y = Chest->Y;
        }
        LegacyDropItem(Server, World, Potions[Index].ItemID, (UInt64)Stack, X, Y, Chest->Nation);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy potion dropped: item=%u count=%d max_stack=%d", Potions[Index].ItemID, Stack,
            Data->MaxStackSize);
    }
    LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy chest opened: fort=%d nation=%u position=(%d,%d)", Chest->FortID,
        (UInt32)Chest->Nation, Chest->X, Chest->Y);
}

Void NationWarLegacyStart(ServerContextRef Server) {
    NationWarLegacyStop(Server); /* !war start no meio de outra guerra */
    LegacyStamp = (UInt32)time(NULL);
}

Void NationWarLegacyStop(ServerContextRef Server) {
    if (!LegacyWorldID || !Server || !Server->Runtime || !Server->ClientSocket) return;
    LegacyClearChests(Server);
    LegacyStamp = 0;
    Int32 Ground = 0, Players = 0;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, LegacyWorldID);
    for (Int32 Index = World ? World->ItemCount - 1 : -1; Index >= 0; Index--) {
        if (!RTItemIsWarOnly(World->Items[Index].Item)) continue;
        RTWorldDespawnItem(Server->Runtime, World, &World->Items[Index]);
        Ground++;
    }
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = LegacyClientAt(Server, Index, &Character);
        if (Client && LegacyTake(Server, Client, Character, false)) Players++;
    }
    if (Ground || Players) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy items destroyed: players=%d ground=%d", Players, Ground);
    }
}

Void NationWarLegacyOnMapReady(ServerContextRef Server, ClientContextRef Client) {
    RTCharacterRef Character = LegacyWorldID ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
    if (!Character || Character->Info.Position.WorldID == LegacyWorldID) return;
    Int32 Taken = LegacyTake(Server, Client, Character, false);
    if (Taken) LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy items removed on leaving the field: character=%d slots=%d",
        Client->CharacterDatabaseID, Taken);
}

Void NationWarLegacyOnCapture(ServerContextRef Server, Int32 FortID, UInt8 Nation) {
    if (!LegacyStamp || (Nation != 1 && Nation != 2)) return;
    for (Int32 Index = 0; Index < CHEST_COUNT; Index++) {
        WarLegacyChest* Chest = &Chests[Index];
        if (Chest->FortID != FortID) continue;
        RTMobRef Mob = NationWarFieldMob(Server, Chest->MobIndex);
        if (!Mob) return;
        /* O bau que a antiga dona nao abriu passa para a nova */
        NationWarFieldDespawnMob(Server, Mob);
        Chest->Alive = false;
        Chest->Nation = Nation;
        NationWarFieldSpawnMob(Mob, 0);
        Mob->WarOnlyNation = Nation;
        Mob->EventSpawnTimestamp += WAR_LEGACY_CHEST_DELAY_MS;
        return;
    }
}

Void NationWarLegacyUpdate(ServerContextRef Server) {
    RTWorldRef World = LegacyWorldID ? RTRuntimeGetWorldByID(Server->Runtime, LegacyWorldID) : NULL;
    if (!World || !LegacyStamp || !Server->ClientSocket) return;
    for (Int32 Index = 0; Index < CHEST_COUNT; Index++) {
        WarLegacyChest* Chest = &Chests[Index];
        RTMobRef Mob = NationWarFieldMob(Server, Chest->MobIndex);
        if (!Mob) continue;
        Bool Alive = RTMobIsAlive(Mob);
        /* KilledBy e nao so o Alive da volta anterior: o bau pode nascer e ser quebrado entre duas voltas */
        if (!Alive && Mob->KilledBy.Serial && Chest->Nation) {
            LegacyOpenChest(Server, World, Chest);
            Chest->Nation = 0;
            Mob->KilledBy = kEntityNull;
        }
        Chest->Alive = Alive;
    }

    /* Quem morreu com a arma: ela cai onde o jogador esta */
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        RTCharacterRef Character = NULL;
        ClientContextRef Client = LegacyClientAt(Server, Index, &Character);
        if (!Client || Character->Info.Position.WorldID != LegacyWorldID || RTCharacterIsAlive(Server->Runtime, Character)) continue;
        if (!LegacyTake(Server, Client, Character, true)) continue;
        Int32 X = Character->Movement.PositionCurrent.X, Y = Character->Movement.PositionCurrent.Y;
        LegacyDropWeapon(Server, World, X, Y, 0);
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy weapon dropped on death: character=%d nation=%u position=(%d,%d)",
            Client->CharacterDatabaseID, (UInt32)Character->Nation, X, Y);
    }
}

Void NationWarLegacyPurge(RTCharacterEquipmentInfoRef Equipment, RTCharacterInventoryInfoRef Inventory, Int32 CharacterID,
    Bool* OutEquipment, Bool* OutInventory) {
    *OutEquipment = *OutInventory = false;
    for (Int32 Index = (Int32)Equipment->Count - 1; Index >= 0; Index--) {
        const struct _RTItemSlot* Slot = &Equipment->Slots[Index];
        if (!RTItemIsWarOnly(Slot->Item)) continue;
        if (RTEquipmentClearSlot(NULL, Equipment, Slot->SlotIndex)) *OutEquipment = true;
    }
    for (Int32 Index = (Int32)Inventory->Count - 1; Index >= 0; Index--) {
        const struct _RTItemSlot* Slot = &Inventory->Slots[Index];
        if (!RTItemIsWarOnly(Slot->Item)) continue;
        if (RTInventoryClearSlot(NULL, Inventory, Slot->SlotIndex)) *OutInventory = true;
    }
    if (*OutEquipment || *OutInventory) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "NATION_WAR legacy items removed on login: character=%d", CharacterID);
    }
}
