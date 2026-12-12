#pragma once

#include "Base.h"
#include "Constants.h"

EXTERN_C_BEGIN

#pragma pack(push, 1)

enum {
	RUNTIME_WARP_TYPE_GATE = 0,
	RUNTIME_WARP_TYPE_QUEST_DUNGEON,
	RUNTIME_WARP_TYPE_DUNGEON,
};

enum {
    RUNTIME_TELEPORT_CENTER_WORLD_ID = 30,
    RUNTIME_TELEPORT_CENTER_QUEST_NPC_ID = 4,
    RUNTIME_SAFE_DUNGEON_EXIT_WARP_ID = 12,
};

enum {
    RUNTIME_DUNGEON_EXIT_SUCCESS,
    RUNTIME_DUNGEON_EXIT_FAIL,
    RUNTIME_DUNGEON_EXIT_DEAD,
};

struct _RTWarpIndex {
	Int32 Index;
	Int32 WorldID;
	struct _RTPosition Position;
	struct _RTPosition Target[RUNTIME_NATION_COUNT];
	Int32 Fee;
	Int32 Level;
    Int32 GPSMode; /* cabal.warp_point.warp_index.w_code: 0=not a GPS point */
};

struct _RTWarp {
	Int32 Index;
	Int32 ClientIndex;
	Bool ClientIndexKnown;
	Int32 Ep42TargetDungeonID;
	Int32 Type;
	Int32 WorldID;
	Int32 NpcID;
	Int32 TargetID;
	Int32 Level;
	Int32 Fee;
	UInt32 WarpItemID;
	UInt32 WarpItemOption;
	Int32 QuestID;
};

#pragma pack(pop)

// Restores a character loaded dead on login, where there is no retained dungeon instance.
Bool RTCharacterResurrectAtDeadWarp(
	RTRuntimeRef Runtime,
	RTCharacterRef Character
);

RTWarpRef RTRuntimeFindDungeonEntrance(RTRuntimeRef Runtime, Int32 DungeonID);

Bool RTDungeonMeetsEntryRequirements(RTCharacterRef Character, RTDungeonDataRef Dungeon);

RTWarpIndexRef RTRuntimeGetWarpIndexByID(RTRuntimeRef Runtime, Int32 WarpID);

Bool RTRuntimeGetDungeonEntryWarp(
	RTRuntimeRef Runtime,
	RTDungeonDataRef DungeonData,
	RTWarpIndexRef* WarpIndex,
	RTWorldRef* Destination
);

RTPositionRef RTWarpResolveTargetPosition(RTWarpIndexRef WarpIndex, UInt8 Nation);

RTWarpIndexRef RTRuntimeGetSafeDungeonExitWarp(
	RTRuntimeRef Runtime,
	RTDungeonDataRef DungeonData,
	RTWorldRef World,
	Int32 ExitMode
);

RTWarpIndexRef RTRuntimeGetSafeDungeonExitWarpForNation(
	RTRuntimeRef Runtime,
	RTDungeonDataRef DungeonData,
	RTWorldRef World,
	Int32 ExitMode,
	UInt8 Nation
);

Bool RTRuntimeWarpCharacter(
	RTRuntimeRef Runtime,
	RTEntity Entity,
	Int32 NpcID,
	Int32 WarpIndex,
	Int32 SlotIndex
);

Bool RTRuntimeResolveDungeonEntrancePosition(
	RTRuntimeRef Runtime,
	Int32 DungeonID,
	RTWorldRef FallbackWorld,
	UInt8 Nation,
	Int32* OutWorldID,
	Int32* OutX,
	Int32* OutY
);

Bool RTRuntimeWarpCharacterDirect(
	RTRuntimeRef Runtime,
	RTEntity Entity,
	RTWorldRef DestinationWorld,
	Int32 X,
	Int32 Y,
	Bool CheckCollision
);

EXTERN_C_END
