#pragma once
#include "Base.h"
#include "Constants.h"
#include "Item.h"

#define RUNTIME_STELLAR_MAX_SLOTS 64

#pragma pack(push, 1)
/* Portable EP42 slot payload, also used by 2936/2937. No native pointers. */
struct _RTStellarLinkSlot {
    UInt8 Group, Line, Slot, Grade;
    UInt32 ForceID;
    Int32 Value;
    UInt32 ValueType;
};
#pragma pack(pop)

struct _RTStellarLinkInfo {
    Bool Loaded;
    UInt64 Revision;
    UInt16 Count;
    struct _RTStellarLinkSlot Slots[RUNTIME_STELLAR_MAX_SLOTS];
};

struct _RTStellarLinkRequest {
    Bool Transform;
    UInt8 Group, Line, Slot, Grade;
    UInt32 MaterialCount, MaterialSlotCount;
    UInt16 MaterialSlots[RUNTIME_INVENTORY_TOTAL_SIZE];
    /* Modo Auto (WorldSvr/StellarAuto.c): deixa 1 unidade em cada pilha, porque o cliente nao tem aviso para apagar uma pilha vazia */
    Bool KeepOneUnit;
};

/* Draw returns a ticket in [0, bound), independent of wall clock. */
typedef Bool (*RTStellarDraw)(Void* Context, UInt32 Bound, UInt32* Ticket);

/* EP42 0x14026C6B8 maps 1..6 to words 2237..2242 and 7..11 to
 * messages 2254/2264/2137/2159/2253 respectively. */
enum {
    RUNTIME_STELLAR_SUCCESS=0,
    RUNTIME_STELLAR_INVALID_GROUP=1,
    RUNTIME_STELLAR_INVALID_LINE=2,
    RUNTIME_STELLAR_INVALID_SLOT=3,
    RUNTIME_STELLAR_INVALID_LINK=4,
    RUNTIME_STELLAR_INVALID_FORCE=5,
    RUNTIME_STELLAR_INVALID_VALUE=6,
    RUNTIME_STELLAR_INVALID_MATERIAL=7,
    RUNTIME_STELLAR_MATERIAL_SHORTAGE=8,
    RUNTIME_STELLAR_QUEST_REQUIRED=9,
    RUNTIME_STELLAR_INVALID_REQUEST=10,
    RUNTIME_STELLAR_TRY_AGAIN=11,
};

struct _RTStellarLinkChange {
    struct _RTStellarLinkInfo State;
    struct _RTCharacterInventoryInfo* Inventory; /* caller-owned destination */
    struct _RTStellarLinkSlot Result;
};

Bool RTStellarLinkPrepare(RTRuntimeRef Runtime, const struct _RTStellarLinkInfo* Current,
    RTCharacterInventoryInfoRef Inventory, const struct _RTStellarLinkRequest* Request,
    Int64 NowSeconds, RTStellarDraw Draw, Void* DrawContext, struct _RTStellarLinkChange* Change);
Bool RTStellarLinkPrepareDetailed(RTRuntimeRef Runtime,const struct _RTStellarLinkInfo* Current,
    RTCharacterInventoryInfoRef Inventory,const struct _RTStellarLinkRequest* Request,
    Int64 NowSeconds,RTStellarDraw Draw,Void* DrawContext,struct _RTStellarLinkChange* Change,UInt32* Error);
Bool RTStellarLinkValidate(RTRuntimeDataContextRef Data, const struct _RTStellarLinkInfo* Info);
Bool RTStellarLinkValidateRates(RTRuntimeDataContextRef Data, RTRuntimeDataContextRef Rates);
Void RTStellarLinkApplyAttributes(RTRuntimeDataContextRef Data, const struct _RTStellarLinkInfo* Info, Int32* Values);
Int32 RTStellarLinkStatBonus(RTRuntimeDataContextRef Data, const struct _RTStellarLinkInfo* Info, Int32 StatIndex);

#define RUNTIME_STELLAR_FORCE_PRESET_COUNT 2
#define RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS 5
#define RUNTIME_STELLAR_FORCE_BUFF_SLOTS 15
#define RUNTIME_STELLAR_FORCE_MAX_CRAFT_COUNT 10
#define RUNTIME_STELLAR_FORCE_BUFF_DURATION_MS 30000ULL

#pragma pack(push, 1)
/* EP42 INITIALIZE +11939..12178 (24B per crystal slot) and +12179..12223 (3B per buff slot). */
struct _RTStellarForceCrystalSlot {
    UInt64 ItemID;
    UInt64 ItemSerial;
    UInt64 ItemOptions;
};

struct _RTStellarForceBuffSlot {
    UInt8 Slot;
    UInt8 OptionID;
    UInt8 OptionGrade;
};
#pragma pack(pop)

struct _RTStellarForceInfo {
    Bool Loaded;
    UInt64 Revision;
    UInt32 ActivePreset;
    struct _RTStellarForceCrystalSlot Presets[RUNTIME_STELLAR_FORCE_PRESET_COUNT][RUNTIME_STELLAR_FORCE_CRYSTAL_SLOTS];
    struct _RTStellarForceBuffSlot BuffSlots[RUNTIME_STELLAR_FORCE_BUFF_SLOTS];
    Timestamp StarFallUntil; /* runtime-only monotonic expiration of Skill 715 */
};

/* EP42 0x1402601C0 Stellar Force result codes for 3064..3068, 3103. */
enum {
    RUNTIME_STELLAR_FORCE_RESULT_SUCCESS = 1,
    RUNTIME_STELLAR_FORCE_RESULT_FAIL = 2,
    RUNTIME_STELLAR_FORCE_RESULT_NOT_ENOUGH_COST = 3,
    RUNTIME_STELLAR_FORCE_RESULT_NOT_CLEAR_QUEST = 4,
    RUNTIME_STELLAR_FORCE_RESULT_UPGRADE_CONDITION = 5,
    RUNTIME_STELLAR_FORCE_RESULT_ROLL_CONDITION = 6,
    RUNTIME_STELLAR_FORCE_RESULT_PRESET_CHANGE = 7,
};

struct _RTStellarForceChange {
    struct _RTStellarForceInfo State;
    struct _RTCharacterInventoryInfo* Inventory;
    UInt64 NewItemOptions;
    struct _RTStellarForceBuffSlot RolledBuff;
};

Bool RTStellarForceGetCrystalGrade(RTRuntimeRef Runtime, UInt32 ItemID, Int32* OutGrade);
Int32 RTStellarForceGetCrystalLevel(RTRuntimeDataContextRef Data, Int32 Grade, UInt64 ItemOptions);
Int32 RTStellarForceGetPresetLevelSum(RTRuntimeRef Runtime, const struct _RTStellarForceInfo* Info, UInt32 PresetIndex);
Bool RTStellarForceValidate(RTRuntimeRef Runtime, const struct _RTStellarForceInfo* Info);
Bool RTStellarForcePrepareCraft(
    RTRuntimeRef Runtime,
    const struct _RTStellarForceInfo* Current,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 CrystalInventorySlot,
    UInt32 MaterialSlotCount,
    const UInt16* MaterialSlots,
    Int64 NowSeconds,
    RTStellarDraw Draw,
    Void* DrawContext,
    struct _RTStellarForceChange* Change,
    UInt8* OutResult
);
Bool RTStellarForcePrepareBuffRoll(
    RTRuntimeRef Runtime,
    const struct _RTStellarForceInfo* Current,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 BuffSlot,
    UInt32 MaterialSlotCount,
    const UInt16* MaterialSlots,
    Int64 NowSeconds,
    RTStellarDraw Draw,
    Void* DrawContext,
    struct _RTStellarForceChange* Change,
    UInt8* OutResult
);
Bool RTStellarForcePrepareEquip(
    RTRuntimeRef Runtime,
    const struct _RTStellarForceInfo* Current,
    RTCharacterInventoryInfoRef Inventory,
    UInt16 Command,
    UInt32 PresetIndex,
    UInt16 CrystalSlot,
    UInt16 InventorySlot,
    Int64 NowSeconds,
    struct _RTStellarForceChange* Change,
    UInt8* OutResult
);
Bool RTStellarForcePreparePresetSwitch(
    RTRuntimeRef Runtime,
    const struct _RTStellarForceInfo* Current,
    RTCharacterInventoryInfoRef Inventory,
    UInt32 PresetIndex,
    struct _RTStellarForceChange* Change,
    UInt8* OutResult
);
Int32 RTStellarForceStatBonus(RTRuntimeRef Runtime, const struct _RTStellarForceInfo* Info, Int32 StatIndex, Timestamp NowMs);
Void RTStellarForceApplyAttributes(RTRuntimeRef Runtime, const struct _RTStellarForceInfo* Info, Int32* Values, Timestamp NowMs);
