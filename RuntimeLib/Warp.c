#include "Inventory.h"
#include "Runtime.h"
#include "Warp.h"

Bool RTDungeonMeetsEntryRequirements(RTCharacterRef Character, RTDungeonDataRef Dungeon) {
    enum { HOLIA_EXEDIUM_ID = 4385, FORCE_WING_EPIC_GRADE = 4, FORCE_WING_EPIC_MAX_LEVEL = 100 };
    if (Dungeon->DungeonID == HOLIA_EXEDIUM_ID) {
        RTForceWingInfoRef Wing = &Character->ForceWingInfo.Info;
        if (Wing->Grade < FORCE_WING_EPIC_GRADE ||
            (Wing->Grade == FORCE_WING_EPIC_GRADE && Wing->Level < FORCE_WING_EPIC_MAX_LEVEL)) return false;
    }
    return Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level >= Dungeon->EntryConditionLevel &&
        Character->Info.Style.BattleRank >= Dungeon->EntryConditionClass[1];
}

static RTItemSlotRef FindDungeonEntryItem(RTRuntimeRef Runtime, RTCharacterRef Character,
    RTDungeonDataRef Dungeon, Int32 SlotIndex) {
    if (SlotIndex < 0 || SlotIndex >= RUNTIME_INVENTORY_TOTAL_SIZE) return NULL;
    RTItemSlotRef Item = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
    if (!Item || (Item->Item.ID & RUNTIME_ITEM_MASK_INDEX) != (Dungeon->EntryItem.ID & RUNTIME_ITEM_MASK_INDEX) ||
        (Dungeon->EntryItemOption && Item->ItemOptions != Dungeon->EntryItemOption) ||
        RTItemDurationIsExpired(Item->ItemDuration, GetTimestamp())) return NULL;
    return Item;
}

static Void ReserveDungeonEntryItem(RTCharacterRef Character, RTDungeonDataRef Dungeon, RTItemSlotRef Item) {
    Character->DungeonEntryItemSlotIndex = Dungeon->RemoveItem && Item ? Item->SlotIndex : -1;
    if (Character->DungeonEntryItemSlotIndex < 0) return;
    Character->DungeonEntryItemSerial = Item->Item.Serial;
    Character->DungeonEntryItemOptions = Item->ItemOptions;
    Character->DungeonEntryItemDurationSerial = Item->ItemDuration.Serial;
}

static Void RTWarpJoinPartyDungeon(RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character) {
    RTDungeonPrepareJoin(Runtime, World);
    Character->DungeonEntryItemSlotIndex = -1; /* a reserva do item de entrada, se houver, vem em seguida */
    Character->DungeonBoostRequest = 0; /* a dificuldade e a de quem abriu */
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Dungeon party join: character=%u party=%u dungeon=%d world=%d inside=%d active=%d",
        Character->CharacterIndex, Character->PartyID, World->DungeonID, World->WorldIndex, World->CharacterCount, World->Active);
}

static Void RTCharacterMovementResetForWarp(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 X, Int32 Y) {
    Float32 OldSpeed = Character->Movement.Speed;
    UInt32 CollisionMask = RTCharacterIsGMWall(Character) ? 0 : RUNTIME_WORLD_TILE_WALL;
    RTMovementInitialize(Runtime, &Character->Movement, X, Y, RUNTIME_MOVEMENT_SPEED_BASE, CollisionMask);
    if (OldSpeed > 0.0f) {
        Character->Movement.Speed = OldSpeed;
    }
}

RTWarpRef RTRuntimeFindDungeonEntrance(RTRuntimeRef Runtime, Int32 DungeonID) {
    RTDungeonDataRef Requested = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
    if (!Requested) return NULL;

    RTWarpRef Entrance = NULL;
    Bool Ambiguous = false;
    for (Int32 Index = 0; Index < Runtime->WarpCount; Index++) {
        RTWarpRef Warp = &Runtime->Warps[Index];
        if (Warp->Type != RUNTIME_WARP_TYPE_QUEST_DUNGEON && Warp->Type != RUNTIME_WARP_TYPE_DUNGEON) continue;
        if (Warp->TargetID == DungeonID || Warp->Ep42TargetDungeonID == DungeonID) return Warp;
        if (!Requested->EntryItem.ID || !Requested->FailWarpNpcID) continue;

        // An older item can refer to a dungeon that was replaced in the NPC menu.
        // Match the item and both exits before routing to that same entrance.
        RTDungeonDataRef Candidate = RTRuntimeGetDungeonDataByID(Runtime, Warp->TargetID);
        if (!Candidate || Candidate->EntryItem.ID != Requested->EntryItem.ID ||
            Candidate->FailWarpNpcID != Requested->FailWarpNpcID ||
            Candidate->SuccessWarpNpcID != Requested->SuccessWarpNpcID ||
            Candidate->EntryConditionLevel != Requested->EntryConditionLevel ||
            Candidate->DungeonType != Requested->DungeonType) continue;
        if (Entrance && (Entrance->WorldID != Warp->WorldID || Entrance->NpcID != Warp->NpcID)) Ambiguous = true;
        if (!Entrance || Warp->Level > Entrance->Level) Entrance = Warp;
    }
    return Ambiguous ? NULL : Entrance;
}

RTWarpIndexRef RTRuntimeGetWarpIndexByID(RTRuntimeRef Runtime, Int32 WarpID) {
    if (WarpID < 1) return NULL;
    if (WarpID <= Runtime->WarpIndexCount) return &Runtime->WarpIndices[WarpID - 1];
    if (WarpID <= Runtime->ClientGPSPointCount) return &Runtime->ClientGPSPoints[WarpID - 1];
    return NULL;
}

static Bool RTDungeonWorldMapsMatch(RTWorldRef Left, RTWorldRef Right) {
    if (!Left || !Right || !Left->Tiles || !Right->Tiles || !Left->TownTiles || !Right->TownTiles) return false;
    size_t TileCount = (size_t)RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE;
    return memcmp(Left->Tiles, Right->Tiles, TileCount * sizeof(*Left->Tiles)) == 0 &&
        memcmp(Left->TownTiles, Right->TownTiles, TileCount * sizeof(*Left->TownTiles)) == 0;
}

static inline Bool RTWarpPositionIsValid(RTPositionRef Position) {
    return Position &&
           Position->X >= 0 && Position->X < RUNTIME_WORLD_SIZE &&
           Position->Y >= 0 && Position->Y < RUNTIME_WORLD_SIZE &&
           !(Position->X == 0 && Position->Y == 0);
}

RTPositionRef RTWarpResolveTargetPosition(RTWarpIndexRef WarpIndex, UInt8 Nation) {
    if (!WarpIndex) return NULL;

    RTPositionRef Order[4];
    if (Nation == 1) {
        Order[0] = &WarpIndex->Target[0];
        Order[1] = &WarpIndex->Position;
        Order[2] = &WarpIndex->Target[2];
        Order[3] = &WarpIndex->Target[1];
    } else if (Nation == 2) {
        Order[0] = &WarpIndex->Target[1];
        Order[1] = &WarpIndex->Position;
        Order[2] = &WarpIndex->Target[2];
        Order[3] = &WarpIndex->Target[0];
    } else if (Nation == 3) {
        Order[0] = &WarpIndex->Target[2];
        Order[1] = &WarpIndex->Position;
        Order[2] = &WarpIndex->Target[0];
        Order[3] = &WarpIndex->Target[1];
    } else {
        /* Sem nacao (0): prefere Position quando valido ou Target[2] (Senillinea/Vestigio). */
        Order[0] = &WarpIndex->Position;
        Order[1] = &WarpIndex->Target[2];
        Order[2] = &WarpIndex->Target[0];
        Order[3] = &WarpIndex->Target[1];
    }

    for (Int32 Index = 0; Index < 4; Index++) {
        if (RTWarpPositionIsValid(Order[Index])) return Order[Index];
    }
    return NULL;
}

RTWarpIndexRef RTRuntimeGetSafeDungeonExitWarpForNation(
    RTRuntimeRef Runtime,
    RTDungeonDataRef DungeonData,
    RTWorldRef World,
    Int32 ExitMode,
    UInt8 Nation
) {
    if (!Runtime || !World || ExitMode < RUNTIME_DUNGEON_EXIT_SUCCESS || ExitMode > RUNTIME_DUNGEON_EXIT_DEAD) return NULL;

    Int32 Candidates[6] = { 0 };
    if (ExitMode == RUNTIME_DUNGEON_EXIT_SUCCESS) {
        Candidates[0] = DungeonData ? DungeonData->SuccessWarpNpcID : 0;
        Candidates[1] = DungeonData ? DungeonData->FailWarpNpcID : 0;
        Candidates[2] = DungeonData ? DungeonData->DeadWarpID : 0;
    } else if (ExitMode == RUNTIME_DUNGEON_EXIT_FAIL) {
        Candidates[0] = DungeonData ? DungeonData->FailWarpNpcID : 0;
        Candidates[1] = DungeonData ? DungeonData->DeadWarpID : 0;
        Candidates[2] = DungeonData ? DungeonData->SuccessWarpNpcID : 0;
    } else {
        Candidates[0] = World->DeadWarpIndex;
        Candidates[1] = DungeonData ? DungeonData->DeadWarpID : 0;
        Candidates[2] = DungeonData ? DungeonData->FailWarpNpcID : 0;
        Candidates[3] = World->ReturnWarpIndex;
    }
    if (ExitMode != RUNTIME_DUNGEON_EXIT_DEAD) {
        Candidates[3] = World->DeadWarpIndex;
        Candidates[4] = World->ReturnWarpIndex;
    }
    Candidates[5] = RUNTIME_SAFE_DUNGEON_EXIT_WARP_ID;

    Int32 Requested = Candidates[0];
    for (Int32 Index = 0; Index < sizeof(Candidates) / sizeof(Candidates[0]); Index++) {
        RTWarpIndexRef Warp = RTRuntimeGetWarpIndexByID(Runtime, Candidates[Index]);
        if (!RTWarpResolveTargetPosition(Warp, Nation)) continue;
        RTWorldRef Destination = RTRuntimeGetWorldByID(Runtime, Warp->WorldID);
        if (!Destination || (Destination->Type != RUNTIME_WORLD_TYPE_GLOBAL && Destination->WorldIndex != 30)) continue;
        if (Index > 0 && Candidates[Index] != Requested) {
            LogMessageFormat(LOG_LEVEL_WARNING,
                "Dungeon exit warp fallback: dungeon=%d requested=%d selected=%d world=%d mode=%d",
                DungeonData ? DungeonData->DungeonID : World->DungeonID, Requested, Candidates[Index],
                Warp->WorldID, ExitMode);
        }
        return Warp;
    }

    LogMessageFormat(LOG_LEVEL_ERROR,
        "Dungeon exit unavailable: dungeon=%d requested=%d mode=%d reason=no_loaded_global_destination",
        DungeonData ? DungeonData->DungeonID : World->DungeonID, Requested, ExitMode);
    return NULL;
}

RTWarpIndexRef RTRuntimeGetSafeDungeonExitWarp(
    RTRuntimeRef Runtime,
    RTDungeonDataRef DungeonData,
    RTWorldRef World,
    Int32 ExitMode
) {
    return RTRuntimeGetSafeDungeonExitWarpForNation(Runtime, DungeonData, World, ExitMode, 0);
}

Bool RTRuntimeGetDungeonEntryWarp(
    RTRuntimeRef Runtime,
    RTDungeonDataRef DungeonData,
    RTWarpIndexRef* WarpIndexOut,
    RTWorldRef* DestinationOut
) {
    if (WarpIndexOut) *WarpIndexOut = NULL;
    if (DestinationOut) *DestinationOut = NULL;
    if (!Runtime || !DungeonData || !WarpIndexOut || !DestinationOut) return false;

    RTWarpIndexRef WarpIndex = RTRuntimeGetWarpIndexByID(Runtime, DungeonData->EntryWarpID);
    RTWorldRef WarpWorld = WarpIndex ? RTRuntimeGetWorldByID(Runtime, WarpIndex->WorldID) : NULL;
    RTWorldRef DungeonWorld = RTRuntimeGetWorldByID(Runtime, DungeonData->WorldID);
    if (!WarpIndex || !WarpWorld || !DungeonWorld) {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon entry unavailable: dungeon=%d warp=%d warp_world=%d warp_loaded=%d dungeon_world=%d world_loaded=%d reason=%s",
            DungeonData->DungeonID, DungeonData->EntryWarpID, WarpIndex ? WarpIndex->WorldID : 0,
            WarpWorld ? 1 : 0, DungeonData->WorldID, DungeonWorld ? 1 : 0,
            !WarpIndex ? "missing_warp" : !WarpWorld ? "missing_warp_world" : "missing_dungeon_world");
        return false;
    }

    if (WarpIndex->WorldID != DungeonData->WorldID && !RTDungeonWorldMapsMatch(WarpWorld, DungeonWorld)) {
        LogMessageFormat(LOG_LEVEL_ERROR,
            "Dungeon entry warp rejected: dungeon=%d warp=%d warp_world=%d dungeon_world=%d reason=map_mismatch",
            DungeonData->DungeonID, DungeonData->EntryWarpID, WarpIndex->WorldID, DungeonData->WorldID);
        return false;
    }

    RTPositionRef Position = RTWarpResolveTargetPosition(WarpIndex, 1);
    if (!Position) return false;

    *WarpIndexOut = WarpIndex;
    *DestinationOut = DungeonWorld;
    if (WarpIndex->WorldID != DungeonData->WorldID) {
        LogMessageFormat(LOG_LEVEL_WARNING,
            "Dungeon entry warp remapped: dungeon=%d warp=%d source_world=%d instance_world=%d reason=identical_map",
            DungeonData->DungeonID, DungeonData->EntryWarpID, WarpIndex->WorldID, DungeonData->WorldID);
    }
    return true;
}

static Void RTRuntimeResolveSafeSpawnPosition(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    Int32 InitialX,
    Int32 InitialY,
    Int32* OutX,
    Int32* OutY
) {
    Int32 SpawnX = InitialX;
    Int32 SpawnY = InitialY;
    if (World && World->Tiles && RTWorldIsTileColliding(Runtime, World, SpawnX, SpawnY, RUNTIME_WORLD_TILE_WALL)) {
        Bool Found = false;
        for (Int32 Radius = 1; Radius <= 5 && !Found; Radius++) {
            for (Int32 DY = -Radius; DY <= Radius && !Found; DY++) {
                for (Int32 DX = -Radius; DX <= Radius && !Found; DX++) {
                    Int32 TestX = SpawnX + DX;
                    Int32 TestY = SpawnY + DY;
                    if (TestX >= 0 && TestX < RUNTIME_WORLD_SIZE && TestY >= 0 && TestY < RUNTIME_WORLD_SIZE &&
                        !RTWorldIsTileColliding(Runtime, World, TestX, TestY, RUNTIME_WORLD_TILE_WALL)) {
                        SpawnX = TestX;
                        SpawnY = TestY;
                        Found = true;
                    }
                }
            }
        }
    }
    *OutX = SpawnX;
    *OutY = SpawnY;
}

static Bool RTResolveWalkableWarpPosition(
    RTRuntimeRef Runtime, RTWorldRef World, RTWarpIndexRef Warp, UInt8 Nation, RTPositionRef Out
) {
    RTPositionRef Position = RTWarpResolveTargetPosition(Warp, Nation);
    if (!Position) return false;
    RTRuntimeResolveSafeSpawnPosition(Runtime, World, Position->X, Position->Y, &Out->X, &Out->Y);
    return !World->Tiles || !RTWorldIsTileColliding(Runtime, World, Out->X, Out->Y, RUNTIME_WORLD_TILE_WALL);
}

static RTWorldRef RTResolveDungeonRespawn(
    RTRuntimeRef Runtime, RTWorldRef Instance, RTDungeonDataRef Dungeon, UInt8 Nation, RTPositionRef Out
) {
    if (!Dungeon || Instance->Closed ||
        (Instance->DungeonDeadline && GetMonotonicMilliseconds() >= Instance->DungeonDeadline)) return NULL;

    const Int32 WarpIDs[] = { Instance->DeadWarpIndex, Dungeon->DeadWarpID };
    for (Int32 Index = 0; Index < sizeof(WarpIDs) / sizeof(WarpIDs[0]); Index++) {
        RTWarpIndexRef Warp = RTRuntimeGetWarpIndexByID(Runtime, WarpIDs[Index]);
        if (!Warp) continue;
        if (Warp->WorldID == Instance->WorldIndex) {
            if (RTResolveWalkableWarpPosition(Runtime, Instance, Warp, Nation, Out)) return Instance;
        } else if (WarpIDs[Index] == Dungeon->DeadWarpID) {
            RTWorldRef Destination = RTRuntimeGetWorldByID(Runtime, Warp->WorldID);
            if (Destination && (Destination->Type == RUNTIME_WORLD_TYPE_GLOBAL || Destination->WorldIndex == 30) &&
                RTResolveWalkableWarpPosition(Runtime, Destination, Warp, Nation, Out)) return Destination;
        }
    }

    // Entry warps can point to an identical base map. Apply the position to the live instance.
    RTWarpIndexRef Entry = NULL;
    RTWorldRef BaseWorld = NULL;
    if (RTRuntimeGetDungeonEntryWarp(Runtime, Dungeon, &Entry, &BaseWorld) &&
        BaseWorld->WorldIndex == Instance->WorldIndex &&
        RTResolveWalkableWarpPosition(Runtime, Instance, Entry, Nation, Out)) return Instance;
    return NULL;
}

static RTWorldRef RTResolveResurrectionExit(
    RTRuntimeRef Runtime, RTWorldRef World, RTDungeonDataRef Dungeon, UInt8 Nation, RTPositionRef Out
) {
    RTWarpIndexRef Warp = RTRuntimeGetSafeDungeonExitWarpForNation(
        Runtime, Dungeon, World, RUNTIME_DUNGEON_EXIT_DEAD, Nation);
    RTPositionRef Position = RTWarpResolveTargetPosition(Warp, Nation);
    if (!Position) return NULL;
    *Out = *Position;
    return RTRuntimeGetWorldByID(Runtime, Warp->WorldID);
}

static Void RTCloseVoluntaryExitDungeon(
    RTRuntimeRef Runtime,
    RTWorldRef World,
    RTCharacterRef Character
) {
    if (!Runtime || !World) return;
    if (World->Type != RUNTIME_WORLD_TYPE_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON) return;

    World->HoldKey = 0;
    World->HoldUntil = 0;
    if (Character && Character->DungeonHoldKey > 0 && Runtime->OnDungeonHoldClear) {
        Runtime->OnDungeonHoldClear(Character->DungeonHoldKey);
    }
    if (World->CharacterCount <= 0) {
        World->Active = false;
        World->Closed = true;
        World->DungeonPaused = false;
        World->DungeonPausedAt = 0;
    }
}

static Void RTRestoreCharacterAtRespawn(
    RTRuntimeRef Runtime, RTCharacterRef Character, RTWorldRef World, RTPosition Position
) {
    // Full HP and MP as in breaklee (github.com/notestsoft/breaklee, MIT).
    Character->Info.Resource.DiffHP = 0;
    Character->Info.Resource.DiffMP = 0;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX];
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX];
    Character->Info.Position.X = Position.X;
    Character->Info.Position.Y = Position.Y;
    Character->Info.Position.WorldID = World->WorldIndex;
    RTCharacterMovementResetForWarp(Runtime, Character, Position.X, Position.Y);
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
}

Bool RTCharacterResurrectAtDeadWarp(RTRuntimeRef Runtime, RTCharacterRef Character) {
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) World = RTRuntimeGetWorldByID(Runtime, Character->Info.Position.WorldID);
    if (!World) return false;
    RTDungeonDataRef Dungeon = World->Type == RUNTIME_WORLD_TYPE_GLOBAL
        ? NULL : RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    RTPosition Position;
    RTWorldRef Destination = RTResolveResurrectionExit(Runtime, World, Dungeon, Character->Nation, &Position);
    if (!Destination) return false;
    if (Character->BuffList.Count > 0) {
        RTBuffListClear(&Character->BuffList);
        RTCharacterInitializeAttributes(Runtime, Character);
    }
    RTRestoreCharacterAtRespawn(Runtime, Character, Destination, Position);
    return true;
}

static Bool IsIntraDungeonWarp(RTWorldRef Origin, RTWorldRef Destination, Bool Alive) {
    return Alive && Origin && Destination == Origin &&
        (Origin->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON || Origin->Type == RUNTIME_WORLD_TYPE_DUNGEON);
}

static Bool MandaratAcceptsPortalDestination(
    RTRuntimeRef Runtime, RTWorldRef World, RTCharacterRef Character, Int32 WarpID
) {
    if (!World->Mandarat.Enabled) return true;
    RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!Dungeon || World->Closed) return false;
    Int32 Offset = WarpID - Dungeon->EntryWarpID;
    Int32 From = RTMandaratLegacyAreaAt(Character->Info.Position.X, Character->Info.Position.Y);
    if (From == RUNTIME_MANDARAT_AREA_ENTRANCE) return Offset == 1;
    if (From != World->Mandarat.CurrentRoom || !World->Mandarat.RoomCleared) return false;
    if (World->Mandarat.RoomKind == RUNTIME_MANDARAT_ROOM_REWARD) return Offset == RUNTIME_MANDARAT_ROOM_COUNT + 2;
    if (World->Mandarat.RoomKind != RUNTIME_MANDARAT_ROOM_EXPLORATION) return false;
    if (World->Mandarat.ExplorationsCleared == RUNTIME_MANDARAT_EXPLORATIONS &&
        World->Mandarat.RewardsCleared == RUNTIME_MANDARAT_REWARDS) return Offset == RUNTIME_MANDARAT_ROOM_COUNT + 3;
    if (World->Mandarat.PendingRewardRoom >= 0 &&
        World->Mandarat.PendingRewardRoom < RUNTIME_MANDARAT_ROOM_COUNT) {
        return Offset == 2 + World->Mandarat.PendingRewardRoom;
    }
    return Offset >= 2 && Offset <= RUNTIME_MANDARAT_ROOM_COUNT + 1;
}

Bool RTRuntimeWarpCharacter(
    RTRuntimeRef Runtime,
    RTEntity Entity,
    Int32 NpcID,
    Int32 WarpIndex,
    Int32 SlotIndex
) {
    assert(Entity.EntityType == RUNTIME_ENTITY_TYPE_CHARACTER);

    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
    assert(Character);

    const Bool Alive = RTCharacterIsAlive(Runtime, Character);
    RTWorldRef World = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!World) return false;
    const Bool InDungeon = World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_DUNGEON;
    if (Alive && InDungeon && WarpIndex == 0) {
        Int32 Offset = RTMandaratLegacyPortalWarpOffset(World, Character, NpcID);
        if (Offset > 0) {
            RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
            if (!Dungeon) return false;
            NpcID = RUNTIME_NPC_ID_QUEST_DUNGEON_WARP;
            WarpIndex = Dungeon->EntryWarpID + Offset;
        }
    }
    // The EP42 client also sends the dungeon exit request (57) from the death screen.
    if (!Alive && (NpcID == RUNTIME_NPC_ID_DEAD || (InDungeon && NpcID == RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT))) {
        RTDungeonDataRef Dungeon = InDungeon ? RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID) : NULL;
        RTPosition Position;
        if (World->Mandarat.Enabled && World->Owner.Serial == Character->ID.Serial) RTDungeonFail(Runtime, World);
        RTWorldRef Destination = World->Mandarat.Enabled ? NULL :
            RTResolveDungeonRespawn(Runtime, World, Dungeon, Character->Nation, &Position);
        if (!Destination) Destination = RTResolveResurrectionExit(Runtime, World, Dungeon, Character->Nation, &Position);
        if (!Destination) return false;

        // An instance is located by membership. Resolve the destination before removing the character.
        RTWorldDespawnCharacter(Runtime, World, Entity);
        RTRestoreCharacterAtRespawn(Runtime, Character, Destination, Position);
        Character->DeathBuffsEnded = true;
        Character->RevivedInPlace = false;
        RTWorldSpawnCharacter(Runtime, Destination, Entity);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_HP);
        RTCharacterNotifyData(Runtime, Character, RUNTIME_CHARACTER_DATA_TYPE_MP);
        return true;
    }

    if (!Alive) return false;
    if (RTCharacterIsUnmovable(Runtime, Character)) return false;
    Bool IsGMPrivilegeWarp = RTCharacterIsGM(Character) &&
        (NpcID == RUNTIME_NPC_ID_GM || NpcID == RUNTIME_NPC_ID_GM_EP42);
    if (!IsGMPrivilegeWarp &&
        ((Character->Movement.IsMoving) ||
         (Character->Movement.IsDeadReckoning))) {
        return false;
    }

    if (RUNTIME_NPC_ID_RESERVED_BEGIN <= NpcID && NpcID <= RUNTIME_NPC_ID_RESERVED_END) {
        switch (NpcID) {
        case RUNTIME_NPC_ID_WAR_0: return false;
        case RUNTIME_NPC_ID_WAR_1: return false;
        case RUNTIME_NPC_ID_WAR_WARP: return false;
        case RUNTIME_NPC_ID_WAR_BATTLEFIELD: return false;
        case RUNTIME_NPC_ID_WAR_LOBBY: return false;
        case RUNTIME_NPC_ID_DEAD: return false;
        case RUNTIME_NPC_ID_RETURN: {
            RTItemSlotRef Slot = RTInventoryGetSlot(Runtime, &Character->InventoryInfo, SlotIndex);
            if (!Slot) return false;

            RTWarpIndexRef WarpIndex = NULL;
            if (World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
                World->Type == RUNTIME_WORLD_TYPE_DUNGEON) {
                RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
                WarpIndex = RTRuntimeGetSafeDungeonExitWarpForNation(
                    Runtime, DungeonData, World, RUNTIME_DUNGEON_EXIT_SUCCESS, Character->Nation);
            } else {
                WarpIndex = RTRuntimeGetWarpIndexByID(Runtime, World->ReturnWarpIndex);
            }
            if (!WarpIndex) return false;
            RTPositionRef Position = RTWarpResolveTargetPosition(WarpIndex, Character->Nation);
            if (!Position) return false;
            RTWorldRef NewWorld = RTRuntimeGetWorldByID(Runtime, WarpIndex->WorldID);
            if (!NewWorld || (NewWorld->Type != RUNTIME_WORLD_TYPE_GLOBAL && NewWorld->WorldIndex != 30)) return false;

            // TODO: Check return stone cooldown time!!!

            RTItemDataRef ItemData = RTRuntimeGetItemDataByIndex(Runtime, Slot->Item.ID);
            UInt32 BaseItemID = Slot->Item.ID & RUNTIME_ITEM_MASK_INDEX;

            if ((ItemData && (ItemData->ItemType == RUNTIME_ITEM_TYPE_RETURN_STONE || ItemData->ItemType == RUNTIME_ITEM_TYPE_WARP_STONE)) ||
                BaseItemID == RUNTIME_ITEM_SERIAL_WARP_CONSUMABLE) {
                if (Slot->ItemOptions > 0) {
                    Slot->ItemOptions -= 1;

                    if (Slot->ItemOptions < 1) {
                        RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
                    }
                }
                else {
                    RTInventoryClearSlot(Runtime, &Character->InventoryInfo, SlotIndex);
                }

                Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INVENTORY;
                Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;
            }
            else if ((ItemData && ItemData->ItemType == RUNTIME_ITEM_TYPE_RETURN_CORE) ||
                     BaseItemID == RUNTIME_ITEM_SERIAL_WARP_PERMANENT) {
                // TODO: Check if item is expired
            }
            else {
                return false;
            }

            Int32 SpawnX = Position->X, SpawnY = Position->Y;
            RTRuntimeResolveSafeSpawnPosition(Runtime, NewWorld, Position->X, Position->Y, &SpawnX, &SpawnY);

            RTWorldDespawnCharacter(Runtime, World, Entity);
            RTCloseVoluntaryExitDungeon(Runtime, World, Character);

            Character->Info.Position.X = SpawnX;
            Character->Info.Position.Y = SpawnY;
            Character->Info.Position.WorldID = WarpIndex->WorldID;

            RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

            RTWorldSpawnCharacter(Runtime, NewWorld, Entity);

            return true;
        }

        case RUNTIME_NPC_ID_NAVIGATION: {
            /* GPS destinations are server-loaded warp points, never client
               coordinates. An account service must explicitly grant GPS. */
            Bool UsesClientGPS = Character->ClientVersion == 681;
            Int32 PointCount = UsesClientGPS ? Runtime->ClientGPSPointCount : Runtime->WarpIndexCount;
            Timestamp Now = GetTimestamp();
            Bool PremiumGPS = Character->PremiumGPS && Character->PremiumExpiredAt > Now;
            Bool BeadGPS = UsesClientGPS && RTCharacterHasBlessingBeadGPS(Character, Now);
            Bool GemGPS = UsesClientGPS && Character->GemGPSExpiredAt > Now;
            if ((!PremiumGPS && !BeadGPS && !GemGPS) || World->Type!=RUNTIME_WORLD_TYPE_GLOBAL ||
                WarpIndex<1 || WarpIndex>PointCount) return false;
            RTWarpIndexRef Point = UsesClientGPS ? &Runtime->ClientGPSPoints[WarpIndex-1]
                                                 : &Runtime->WarpIndices[WarpIndex-1];
            if (Point->GPSMode<1 || Point->GPSMode>2 || !Runtime->Context ||
                Runtime->Context->MapCodeCount<0 || Runtime->Context->MapCodeCount>16) return false;
            Bool MapAllowed=false;
            for (Int32 I=0;I<Runtime->Context->MapCodeCount;I++) {
                RTDataMapCodeRef Map=&Runtime->Context->MapCodeList[I];
                if (Map->WorldID==Point->WorldID && Map->WorldID>0 && Map->WorldID<=31 &&
                    Map->WarpIndex>0 && Map->EntryLevel>=0 &&
                    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level>=Map->EntryLevel) MapAllowed=true;
            }
            if (!MapAllowed) return false;
            const struct _RTPosition *Arrival = RTWarpResolveTargetPosition(Point, Character->Nation);
            RTWorldRef Destination=RTRuntimeGetWorldByID(Runtime,Point->WorldID);
            if (!Arrival || !Destination || (Destination->Type!=RUNTIME_WORLD_TYPE_GLOBAL && Destination->WorldIndex != 30) || Point->Fee<0 ||
                Point->Level<0 || Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level<Point->Level ||
                Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]<(UInt64)Point->Fee ||
                Arrival->X<0 || Arrival->X>=RUNTIME_WORLD_SIZE ||
                Arrival->Y<0 || Arrival->Y>=RUNTIME_WORLD_SIZE) return false;
            RTWorldDespawnCharacter(Runtime,World,Entity);
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ]-=(UInt64)Point->Fee;
            Character->Info.Position.WorldID=Point->WorldID;
            Character->Info.Position.X=Arrival->X;
            Character->Info.Position.Y=Arrival->Y;
            RTCharacterMovementResetForWarp(Runtime, Character, Arrival->X, Arrival->Y);
            Character->SyncMask|=RUNTIME_CHARACTER_SYNC_INFO;
            Character->SyncPriority|=RUNTIME_CHARACTER_SYNC_PRIORITY_HIGH;
            RTWorldSpawnCharacter(Runtime,Destination,Entity);
            return true;
        }
        case RUNTIME_NPC_ID_UNKNOWN_1: return false;
        case RUNTIME_NPC_ID_UNKNOWN_2: return false;
        case RUNTIME_NPC_ID_QUEST_DUNGEON_WARP: {
            if (World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_DUNGEON) return false;
            RTWarpIndexRef TargetWarp;
            if (World->Mandarat.Enabled) {
                RTDungeonDataRef Dungeon = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
                if (!Dungeon || World->Closed || WarpIndex <= Dungeon->EntryWarpID ||
                    WarpIndex > Dungeon->EntryWarpID + RUNTIME_MANDARAT_ROOM_COUNT + 3) return false;
                if (!MandaratAcceptsPortalDestination(Runtime, World, Character, WarpIndex)) return false;
                TargetWarp = RTRuntimeGetWarpIndexByID(Runtime, WarpIndex);
                if (!TargetWarp || TargetWarp->WorldID != World->WorldIndex) return false;
            } else {
                if (WarpIndex <= 0 || WarpIndex > Runtime->WarpIndexCount) return false;
                TargetWarp = &Runtime->WarpIndices[WarpIndex - 1];
            }
            RTPositionRef Position = RTWarpResolveTargetPosition(TargetWarp, Character->Nation);
            if (!Position) return false;
            RTWorldRef NewWorld = (TargetWarp->WorldID == World->WorldIndex) ? World : RTRuntimeGetWorldByID(Runtime, TargetWarp->WorldID);
            if (!NewWorld) return false;

            Int32 TargetX = Position->X, TargetY = Position->Y;
            if (World->Mandarat.Enabled && !RTMandaratLegacyResolveWarp(Runtime, World, Character, &TargetX, &TargetY)) return false;
            Int32 SpawnX = TargetX, SpawnY = TargetY;
            RTRuntimeResolveSafeSpawnPosition(Runtime, NewWorld, TargetX, TargetY, &SpawnX, &SpawnY);

            Bool SameDungeon = IsIntraDungeonWarp(World, NewWorld, Alive);
            Character->IntraDungeonWarp = SameDungeon;
            RTWorldDespawnCharacter(Runtime, World, Entity);

            Character->Info.Position.X = SpawnX;
            Character->Info.Position.Y = SpawnY;
            Character->Info.Position.WorldID = TargetWarp->WorldID;

            RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

            RTWorldSpawnCharacter(Runtime, NewWorld, Entity);
            Character->IntraDungeonWarp = false;

            return true;
        }
        case RUNTIME_NPC_ID_QUEST_DUNGEON_EXIT: {
            if (World->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON && World->Type != RUNTIME_WORLD_TYPE_DUNGEON) return false;

            RTDungeonDataRef QuestDungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
            if (!QuestDungeonData) return false;

            Int32 ExitMode = (World->Closed) ? RUNTIME_DUNGEON_EXIT_SUCCESS : RUNTIME_DUNGEON_EXIT_FAIL;
            RTWarpIndexRef ExitWarp = RTRuntimeGetSafeDungeonExitWarpForNation(Runtime, QuestDungeonData, World, ExitMode, Character->Nation);
            if (!ExitWarp) return false;
            RTPositionRef Position = RTWarpResolveTargetPosition(ExitWarp, Character->Nation);
            if (!Position) return false;
            RTWorldRef NewWorld = RTRuntimeGetWorldByID(Runtime, ExitWarp->WorldID);
            if (!NewWorld) return false;

            Int32 SpawnX = Position->X, SpawnY = Position->Y;
            RTRuntimeResolveSafeSpawnPosition(Runtime, NewWorld, Position->X, Position->Y, &SpawnX, &SpawnY);

            RTWorldDespawnCharacter(Runtime, World, Entity);
            RTCloseVoluntaryExitDungeon(Runtime, World, Character);

            Character->Info.Position.X = SpawnX;
            Character->Info.Position.Y = SpawnY;
            Character->Info.Position.WorldID = ExitWarp->WorldID;

            RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

            RTWorldSpawnCharacter(Runtime, NewWorld, Entity);

            return true;
        }
        case RUNTIME_NPC_ID_UNKNOWN_3: return false;
        case RUNTIME_NPC_ID_PRISON: return false;
        case RUNTIME_NPC_ID_UNKNOWN_4: return false;
        case RUNTIME_NPC_ID_UNKNOWN_5: return false;
        case RUNTIME_NPC_ID_GM: return false;
        }
    }

    RTNpcRef Npc = RTRuntimeGetNpcByWorldNpcID(Runtime, Character->Info.Position.WorldID, NpcID);
    if (!Npc) return false;

    // TODO: Distance check if not working for quest dungeons from npcs...
    //if (!RTMovementIsInRange(Runtime, &Character->Movement, Npc->X, Npc->Y)) return false;

    RTWarpRef Warp = RTRuntimeGetWarpByWorldNpcID(Runtime, Character->Info.Position.WorldID, NpcID, WarpIndex);
    if (!Warp) return false;
    assert(Warp->Index == WarpIndex);

    Bool IsFreeAccessPortal = (NpcID == 4 && Character->Info.Position.WorldID == 30);

    if (!IsFreeAccessPortal) {
        if (Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level < Warp->Level) return false;
        if (Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] < Warp->Fee) return false;
    }

    if (Warp->Type == RUNTIME_WARP_TYPE_GATE) {
        RTWarpIndexRef WarpIndex = RTRuntimeGetWarpIndexByID(Runtime, Warp->TargetID);
        if (!WarpIndex) return false;
        RTPositionRef Position = RTWarpResolveTargetPosition(WarpIndex, Character->Nation);
        if (!Position) return false;
        RTWorldRef NewWorld = NULL;
        if ((World->Type == RUNTIME_WORLD_TYPE_QUEST_DUNGEON || World->Type == RUNTIME_WORLD_TYPE_DUNGEON) &&
            WarpIndex->WorldID == World->WorldIndex) {
            NewWorld = World;
        } else {
            NewWorld = RTRuntimeGetWorldByID(Runtime, WarpIndex->WorldID);
        }
        assert(NewWorld);

        Int32 TargetX = Position->X, TargetY = Position->Y;
        if (NewWorld == World && !MandaratAcceptsPortalDestination(Runtime, World, Character, Warp->TargetID)) return false;
        if (NewWorld == World && !RTMandaratLegacyResolveWarp(Runtime, World, Character, &TargetX, &TargetY)) return false;
        Int32 SpawnX = TargetX, SpawnY = TargetY;
        RTRuntimeResolveSafeSpawnPosition(Runtime, NewWorld, TargetX, TargetY, &SpawnX, &SpawnY);

        Bool SameDungeon = IsIntraDungeonWarp(World, NewWorld, Alive);
        Character->IntraDungeonWarp = SameDungeon;
        RTWorldDespawnCharacter(Runtime, World, Entity);

        if (!IsFreeAccessPortal) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Warp->Fee;
        }
        Character->Info.Position.X = SpawnX;
        Character->Info.Position.Y = SpawnY;
        Character->Info.Position.WorldID = WarpIndex->WorldID;

        RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

        RTWorldSpawnCharacter(Runtime, NewWorld, Entity);
        Character->IntraDungeonWarp = false;

        return true;
    }
    else if (Warp->Type == RUNTIME_WARP_TYPE_QUEST_DUNGEON) {
        Bool UseEp42Target = Character->ClientVersion == 681 && Warp->Ep42TargetDungeonID > 0;
        Int32 DungeonID = UseEp42Target ? Warp->Ep42TargetDungeonID : Warp->TargetID;
        RTDungeonDataRef QuestDungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!QuestDungeonData) {
            if (UseEp42Target) return false;
            RTWarpIndexRef TargetWarpIndex = RTRuntimeGetWarpIndexByID(Runtime, Warp->TargetID);
            if (TargetWarpIndex) {
                RTPositionRef TargetPos = RTWarpResolveTargetPosition(TargetWarpIndex, Character->Nation);
                RTWorldRef TargetWorld = RTRuntimeGetWorldByID(Runtime, TargetWarpIndex->WorldID);
                if (TargetWorld && TargetPos) {
                    Int32 SpawnX = TargetPos->X, SpawnY = TargetPos->Y;
                    RTRuntimeResolveSafeSpawnPosition(Runtime, TargetWorld, TargetPos->X, TargetPos->Y, &SpawnX, &SpawnY);
                    RTWorldDespawnCharacter(Runtime, World, Entity);
                    if (!IsFreeAccessPortal) {
                        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Warp->Fee;
                    }
                    Character->Info.Position.X = SpawnX;
                    Character->Info.Position.Y = SpawnY;
                    Character->Info.Position.WorldID = TargetWarpIndex->WorldID;
                    RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);
                    RTWorldSpawnCharacter(Runtime, TargetWorld, Entity);
                    return true;
                }
            }
            return false;
        }

        /* Grupo: entra na instancia que o grupo ja abriu; quem ja pagou a entrada dela volta de graca */
        RTWorldRef PartyWorld = RTRuntimeFindPartyDungeon(Runtime, Character, QuestDungeonData->DungeonID, GetMonotonicMilliseconds());
        /* Volta para a instancia guardada (logout/troca de canal): sem novo item de entrada, como no oficial. */
        RTWorldRef HeldWorld = PartyWorld ? NULL :
            RTRuntimeFindHeldDungeon(Runtime, Character, QuestDungeonData->DungeonID, GetMonotonicMilliseconds());
        Bool Returning = HeldWorld || RTDungeonGetMember(PartyWorld, Character->CharacterIndex, false);
        Bool HasQuestEntry = RTCharacterHasQuestDungeon(Runtime, Character, Warp->TargetID) ||
            RTCharacterHasQuestDungeon(Runtime, Character, QuestDungeonData->DungeonID);
        RTItemSlotRef EntryItem = NULL;
        if (!IsFreeAccessPortal && !Character->TestBotGM && !Returning) {
            Bool RequiresEntryItem = QuestDungeonData->RemoveItem && QuestDungeonData->EntryItem.ID;
            EntryItem = RequiresEntryItem
                ? FindDungeonEntryItem(Runtime, Character, QuestDungeonData, SlotIndex) : NULL;
            if (RequiresEntryItem && !EntryItem) return false;
            /* EP42 ticket entry is a normal authorization path even when the character has no quest link. */
            if (!HasQuestEntry && !EntryItem) return false;
            if (!RTDungeonMeetsEntryRequirements(Character, QuestDungeonData)) return false;
        }

        RTWarpIndexRef WarpIndex = NULL;
        RTWorldRef NewWorld = NULL;
        if (!RTRuntimeGetDungeonEntryWarp(Runtime, QuestDungeonData, &WarpIndex, &NewWorld)) return false;
        RTPosition Position;
        if (NewWorld->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
            !RTResolveWalkableWarpPosition(Runtime, NewWorld, WarpIndex, Character->Nation, &Position)) return false;

        RTWorldRef DungeonWorld = HeldWorld ? HeldWorld : PartyWorld ? PartyWorld :
            RTRuntimeOpenDungeon(Runtime, Character, NewWorld, QuestDungeonData->DungeonID);
        if (!DungeonWorld) return false;
        if (PartyWorld) RTWarpJoinPartyDungeon(Runtime, PartyWorld, Character);
        if (HeldWorld) {
            /* Volta no mesmo lugar de onde saiu (regra do usuario, 22/11) */
            if (HeldWorld->HoldX > 0 && HeldWorld->HoldY > 0) { Position.X = HeldWorld->HoldX; Position.Y = HeldWorld->HoldY; }
            RTDungeonTakeHeld(Runtime, HeldWorld, Character);
            Character->DungeonEntryItemSlotIndex = -1;
        }
        if (EntryItem) ReserveDungeonEntryItem(Character, QuestDungeonData, EntryItem);
        RTWorldDespawnCharacter(Runtime, World, Entity);

        Int32 SpawnX = Position.X, SpawnY = Position.Y;

        if (!IsFreeAccessPortal) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Warp->Fee;
        }
        Character->Info.Position.X = SpawnX;
        Character->Info.Position.Y = SpawnY;
        Character->Info.Position.WorldID = WarpIndex->WorldID;

        RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

        RTWorldSpawnCharacter(Runtime, DungeonWorld, Entity);

        Character->Info.Position.X = SpawnX;
        Character->Info.Position.Y = SpawnY;
        Character->Info.Position.WorldID = QuestDungeonData->WorldID;
        return true;
    }
    else if (Warp->Type == RUNTIME_WARP_TYPE_DUNGEON) {
        Bool UseEp42Target = Character->ClientVersion == 681 && Warp->Ep42TargetDungeonID > 0;
        Int32 DungeonID = UseEp42Target ? Warp->Ep42TargetDungeonID : Warp->TargetID;
        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, DungeonID);
        if (!DungeonData) {
            if (UseEp42Target) return false;
            RTWarpIndexRef TargetWarpIndex = RTRuntimeGetWarpIndexByID(Runtime, Warp->TargetID);
            if (TargetWarpIndex) {
                RTPositionRef TargetPos = RTWarpResolveTargetPosition(TargetWarpIndex, Character->Nation);
                RTWorldRef TargetWorld = RTRuntimeGetWorldByID(Runtime, TargetWarpIndex->WorldID);
                if (TargetWorld && TargetPos) {
                    Int32 SpawnX = TargetPos->X, SpawnY = TargetPos->Y;
                    RTRuntimeResolveSafeSpawnPosition(Runtime, TargetWorld, TargetPos->X, TargetPos->Y, &SpawnX, &SpawnY);
                    RTWorldDespawnCharacter(Runtime, World, Entity);
                    if (!IsFreeAccessPortal) {
                        Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Warp->Fee;
                    }
                    Character->Info.Position.X = SpawnX;
                    Character->Info.Position.Y = SpawnY;
                    Character->Info.Position.WorldID = TargetWarpIndex->WorldID;
                    RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);
                    RTWorldSpawnCharacter(Runtime, TargetWorld, Entity);
                    return true;
                }
            }
            return false;
        }

        RTWorldRef PartyWorld = RTRuntimeFindPartyDungeon(Runtime, Character, DungeonData->DungeonID, GetMonotonicMilliseconds());
        RTWorldRef HeldWorld = PartyWorld ? NULL :
            RTRuntimeFindHeldDungeon(Runtime, Character, DungeonData->DungeonID, GetMonotonicMilliseconds());
        Bool Returning = HeldWorld || RTDungeonGetMember(PartyWorld, Character->CharacterIndex, false);
        RTItemSlotRef EntryItem = NULL;
        if (!IsFreeAccessPortal && !Character->TestBotGM && !Returning) {
            Bool RequiresEntryItem = DungeonData->RemoveItem && DungeonData->EntryItem.ID;
            EntryItem = RequiresEntryItem
                ? FindDungeonEntryItem(Runtime, Character, DungeonData, SlotIndex) : NULL;
            if (RequiresEntryItem && !EntryItem) return false;

            if (!RTDungeonMeetsEntryRequirements(Character, DungeonData)) return false;
        }

        RTWarpIndexRef WarpIndex = NULL;
        RTWorldRef NewWorld = NULL;
        if (!RTRuntimeGetDungeonEntryWarp(Runtime, DungeonData, &WarpIndex, &NewWorld)) return false;
        RTPosition Position;
        if (NewWorld->Type != RUNTIME_WORLD_TYPE_QUEST_DUNGEON ||
            !RTResolveWalkableWarpPosition(Runtime, NewWorld, WarpIndex, Character->Nation, &Position)) return false;

        RTWorldRef DungeonWorld = HeldWorld ? HeldWorld : PartyWorld ? PartyWorld :
            RTRuntimeOpenDungeon(Runtime, Character, NewWorld, DungeonData->DungeonID);
        if (!DungeonWorld) return false;
        if (PartyWorld) RTWarpJoinPartyDungeon(Runtime, PartyWorld, Character);
        if (HeldWorld) {
            /* Volta no mesmo lugar de onde saiu (regra do usuario, 22/11) */
            if (HeldWorld->HoldX > 0 && HeldWorld->HoldY > 0) { Position.X = HeldWorld->HoldX; Position.Y = HeldWorld->HoldY; }
            RTDungeonTakeHeld(Runtime, HeldWorld, Character);
            Character->DungeonEntryItemSlotIndex = -1;
        }
        if (EntryItem) ReserveDungeonEntryItem(Character, DungeonData, EntryItem);
        RTWorldDespawnCharacter(Runtime, World, Entity);

        Int32 SpawnX = Position.X, SpawnY = Position.Y;

        if (!IsFreeAccessPortal) {
            Character->Info.Currency[RUNTIME_CHARACTER_CURRENCY_ALZ] -= Warp->Fee;
        }
        Character->Info.Position.X = SpawnX;
        Character->Info.Position.Y = SpawnY;
        Character->Info.Position.WorldID = WarpIndex->WorldID;

        RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

        RTWorldSpawnCharacter(Runtime, DungeonWorld, Entity);

        Character->Info.Position.X = SpawnX;
        Character->Info.Position.Y = SpawnY;
        Character->Info.Position.WorldID = DungeonData->WorldID;
        return true;
    }

    return false;
}

Bool RTRuntimeResolveDungeonEntrancePosition(
    RTRuntimeRef Runtime,
    Int32 DungeonID,
    RTWorldRef FallbackWorld,
    UInt8 Nation,
    Int32* OutWorldID,
    Int32* OutX,
    Int32* OutY
) {
    if (!Runtime || !OutWorldID || !OutX || !OutY) return false;

    Int32 TargetWorldID = 0, TargetX = 0, TargetY = 0;
    RTDungeonDataRef Requested = DungeonID > 0 ? RTRuntimeGetDungeonDataByID(Runtime, DungeonID) : NULL;

    // FailWarpNpcID in official Cabal data is the warp_point index for the entrance portal outside the dungeon
    if (Requested && Requested->FailWarpNpcID > 0) {
        RTWarpIndexRef WarpIndex = RTRuntimeGetWarpIndexByID(Runtime, Requested->FailWarpNpcID);
        RTPositionRef Pos = WarpIndex ? RTWarpResolveTargetPosition(WarpIndex, Nation) : NULL;
        RTWorldRef Dest = Pos ? RTRuntimeGetWorldByID(Runtime, WarpIndex->WorldID) : NULL;
        if (Dest && (Dest->Type == RUNTIME_WORLD_TYPE_GLOBAL || Dest->WorldIndex == 30)) {
            TargetWorldID = WarpIndex->WorldID;
            TargetX = Pos->X;
            TargetY = Pos->Y;
        }
    }

    if (TargetWorldID <= 0 && DungeonID > 0) {
        RTWarpRef Offer = RTRuntimeFindDungeonEntrance(Runtime, DungeonID);
        RTNpcRef Npc = Offer ? RTRuntimeGetNpcByWorldNpcID(Runtime, Offer->WorldID, Offer->NpcID) : NULL;
        RTWorldRef OfferWorld = Npc ? RTRuntimeGetWorldByID(Runtime, Offer->WorldID) : NULL;
        if (OfferWorld && (OfferWorld->Type == RUNTIME_WORLD_TYPE_GLOBAL || OfferWorld->WorldIndex == 30)) {
            TargetWorldID = Offer->WorldID;
            TargetX = Npc->X;
            TargetY = Npc->Y;
            Int32 BestDistance = 0x7fffffff;
            for (Int32 Index = 0; Index < Runtime->WarpIndexCount; Index++) {
                RTWarpIndexRef Candidate = &Runtime->WarpIndices[Index];
                if (Candidate->WorldID != Offer->WorldID) continue;
                RTPositionRef Pos = RTWarpResolveTargetPosition(Candidate, Nation);
                if (!Pos) continue;
                Int32 DX = Pos->X - Npc->X, DY = Pos->Y - Npc->Y;
                Int32 Distance = DX * DX + DY * DY;
                if (Distance < BestDistance) { BestDistance = Distance; TargetX = Pos->X; TargetY = Pos->Y; }
            }
        }
    }

    if (TargetWorldID <= 0 && FallbackWorld) {
        RTWarpIndexRef SafeWarp = RTRuntimeGetSafeDungeonExitWarpForNation(
            Runtime, Requested, FallbackWorld, RUNTIME_DUNGEON_EXIT_FAIL, Nation);
        RTPositionRef Pos = SafeWarp ? RTWarpResolveTargetPosition(SafeWarp, Nation) : NULL;
        if (Pos) {
            TargetWorldID = SafeWarp->WorldID;
            TargetX = Pos->X;
            TargetY = Pos->Y;
        }
    }

    if (TargetWorldID <= 0) return false;

    RTWorldRef DestWorld = RTRuntimeGetWorldByID(Runtime, TargetWorldID);
    if (!DestWorld) return false;
    RTRuntimeResolveSafeSpawnPosition(Runtime, DestWorld, TargetX, TargetY, &TargetX, &TargetY);

    *OutWorldID = TargetWorldID;
    *OutX = TargetX;
    *OutY = TargetY;
    return true;
}

Bool RTRuntimeWarpCharacterDirect(
    RTRuntimeRef Runtime,
    RTEntity Entity,
    RTWorldRef DestinationWorld,
    Int32 X,
    Int32 Y,
    Bool CheckCollision
) {
    if (!Runtime || !DestinationWorld || Entity.EntityType != RUNTIME_ENTITY_TYPE_CHARACTER) return false;
    if (X < 0 || X >= RUNTIME_WORLD_SIZE || Y < 0 || Y >= RUNTIME_WORLD_SIZE) return false;

    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Entity);
    if (!Character || !RTCharacterIsAlive(Runtime, Character)) return false;

    RTWorldRef Origin = RTRuntimeGetWorldByCharacter(Runtime, Character);
    if (!Origin) return false;

    Int32 SpawnX = X, SpawnY = Y;
    if (CheckCollision) {
        RTRuntimeResolveSafeSpawnPosition(Runtime, DestinationWorld, X, Y, &SpawnX, &SpawnY);
        if (DestinationWorld->Tiles &&
            RTWorldIsTileColliding(Runtime, DestinationWorld, SpawnX, SpawnY, RUNTIME_WORLD_TILE_WALL)) {
            return false;
        }
    }

    RTMovementEndDeadReckoning(Runtime, &Character->Movement);
    Bool PreserveVisitor = Character->GMDungeonVisitor && (DestinationWorld == Origin);

    Bool SameDungeon = IsIntraDungeonWarp(Origin, DestinationWorld, true);
    Character->IntraDungeonWarp = SameDungeon;
    RTWorldDespawnCharacter(Runtime, Origin, Entity);

    Character->GMDungeonVisitor = PreserveVisitor;
    Character->Info.Position.X = SpawnX;
    Character->Info.Position.Y = SpawnY;
    Character->Info.Position.WorldID = DestinationWorld->WorldIndex;
    Character->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
    Character->SyncPriority |= RUNTIME_CHARACTER_SYNC_PRIORITY_LOW;

    RTCharacterMovementResetForWarp(Runtime, Character, SpawnX, SpawnY);

    RTWorldSpawnCharacter(Runtime, DestinationWorld, Entity);
    Character->IntraDungeonWarp = false;
    return true;
}
