#include "Runtime.h"
#include "Dungeon.h"
#include "World.h"
#include "Mob.h"
#include "EventLog.h"
#include "Character.h"
#include "Inventory.h"
#include "DungeonPlanDump.h"
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define PlanMakeDirectory(Path) _mkdir(Path)
#else
#define PlanMakeDirectory(Path) mkdir(Path, 0755)
#endif

#define DUNGEON_PLAN_BUFFER_SIZE (512 * 1024)

typedef struct {
    Char* Data;
    Int32 Length;
    Bool Overflow;
} PlanBuffer;

static Void PlanAppend(PlanBuffer* Buffer, CString Format, ...) {
    if (Buffer->Overflow) return;
    va_list Arguments;
    va_start(Arguments, Format);
    Int32 Written = vsnprintf(Buffer->Data + Buffer->Length, DUNGEON_PLAN_BUFFER_SIZE - Buffer->Length, Format, Arguments);
    va_end(Arguments);
    if (Written < 0 || Buffer->Length + Written >= DUNGEON_PLAN_BUFFER_SIZE) {
        Buffer->Overflow = true;
        return;
    }
    Buffer->Length += Written;
}

static Bool PlanIsGateMob(RTDungeonDataRef DungeonData, RTMobRef Mob) {
    if (Mob->Spawn.MissionGate > 0) return true;
    return RTDungeonGetGateControl(DungeonData, Mob->ID.EntityIndex) != NULL;
}

/* A dungeon quest: listed in the quest's dungeon entries, or a party quest hunting a species of this instance. */
static Bool PlanQuestBelongsToDungeon(RTQuestDataRef Quest, RTWorldRef World) {
    for (Int32 Index = 0; Index < Quest->DungeonEntryCount && Index < RUNTIME_QUEST_MAX_DUNGEON_ENTRIES; Index++) {
        if (Quest->DungeonEntries[Index] == World->DungeonID) return true;
    }
    /* Party quest: every species it hunts must live in this instance (a shared species alone is not enough). */
    if (!Quest->Party || Quest->MissionMobCount <= 0) return false;
    for (Int32 MobIndex = 0; MobIndex < Quest->MissionMobCount && MobIndex < RUNTIME_MAX_QUEST_COUNTER_COUNT; MobIndex++) {
        Bool Present = false;
        for (Int32 Index = 0; Index < World->MobTable.Count && !Present; Index++) {
            Present = World->MobTable.Mobs[Index].Spawn.MobSpeciesID == Quest->MissionMobs[MobIndex].Value[0];
        }
        if (!Present) return false;
    }
    return true;
}

/* Owner state the bot cannot see from packets: free inventory/quest slots and quest progress. */
static Void PlanAppendOwnerState(PlanBuffer* Buffer, RTRuntimeRef Runtime, RTWorldRef World) {
    if (World->Owner.EntityType != RUNTIME_ENTITY_TYPE_CHARACTER || World->Owner.EntityIndex == 0) return;
    Int32 EntityIndex = World->Owner.EntityIndex - 1;
    if (EntityIndex >= RUNTIME_MEMORY_MAX_ENTITY_COUNT || Runtime->Entities[EntityIndex].Serial != World->Owner.Serial) return;
    Int32 CharacterIndex = Runtime->EntityToCharacter[EntityIndex];
    if (CharacterIndex < 0 || CharacterIndex >= Runtime->CharacterCount) return;
    RTCharacterRef Character = &Runtime->Characters[CharacterIndex];
    if (Character->ID.Serial != World->Owner.Serial) return;

    PlanAppend(Buffer, ",\"free_slots\":[");
    Int32 Written = 0;
    for (Int32 Slot = 0; Slot < RUNTIME_INVENTORY_TOTAL_SIZE && Written < 32; Slot++) {
        if (!RTInventoryIsSlotEmpty(Runtime, &Character->InventoryInfo, Slot)) continue;
        PlanAppend(Buffer, "%s%d", Written++ ? "," : "", Slot);
    }
    PlanAppend(Buffer, "],\"free_quest_slots\":[");
    Written = 0;
    for (Int32 Slot = 0; Slot < RUNTIME_CHARACTER_MAX_QUEST_SLOT_COUNT; Slot++) {
        Bool Used = false;
        for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
            RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[Index];
            if (QuestSlot->QuestIndex > 0 && Index == Slot) Used = true;
        }
        if (!Used) PlanAppend(Buffer, "%s%d", Written++ ? "," : "", Slot);
    }
    PlanAppend(Buffer, "],\"active_quests\":[");
    Written = 0;
    for (Int32 Index = 0; Index < Character->QuestSlotInfo.Count; Index++) {
        RTQuestSlotRef QuestSlot = &Character->QuestSlotInfo.QuestSlot[Index];
        if (QuestSlot->QuestIndex <= 0) continue;
        PlanAppend(Buffer, "%s{\"quest\":%u,\"slot\":%d,\"npc_order\":%u}", Written++ ? "," : "",
            (UInt32)QuestSlot->QuestIndex, Index, (UInt32)QuestSlot->NpcActionIndex);
    }
    PlanAppend(Buffer, "],\"done_quests\":[");
    Written = 0;
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        RTQuestDataRef Quest = &Runtime->QuestData[Index];
        if (!PlanQuestBelongsToDungeon(Quest, World) || !RTCharacterQuestFlagIsSet(Character, Quest->ID)) continue;
        PlanAppend(Buffer, "%s%d", Written++ ? "," : "", Quest->ID);
    }
    PlanAppend(Buffer, "]");
}

Bool RTDungeonDumpTiles(RTWorldRef World, CString Path) {
    if (!World || !World->Tiles || !Path) return false;

    FILE* File = fopen(Path, "wb");
    if (!File) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Test bot tile dump could not be written: %s", Path);
        return false;
    }
    UInt32 Size[2] = { RUNTIME_WORLD_SIZE, RUNTIME_WORLD_SIZE };
    Bool Success = fwrite(Size, sizeof(Size), 1, File) == 1;
    for (Int32 Index = 0; Success && Index < RUNTIME_WORLD_SIZE * RUNTIME_WORLD_SIZE; Index++) {
        UInt8 Wall = (World->Tiles[Index] & RUNTIME_WORLD_TILE_WALL) ? 1 : 0;
        Success = fwrite(&Wall, 1, 1, File) == 1;
    }
    return fclose(File) == 0 && Success;
}

Void RTDungeonDumpEntries(RTRuntimeRef Runtime) {
    if (!RTEventLogEnabled() || !Runtime) return;
    for (Int32 Index = 0; Index < Runtime->WarpCount; Index++) {
        RTWarpRef Warp = &Runtime->Warps[Index];
        if (Warp->Type != RUNTIME_WARP_TYPE_QUEST_DUNGEON && Warp->Type != RUNTIME_WARP_TYPE_DUNGEON) continue;
        RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, Warp->TargetID);
        Char Fields[320];
        snprintf(Fields, sizeof(Fields),
            "\"entry_world\":%d,\"npc\":%d,\"order\":%d,\"warp\":%d,\"warp_type\":%d,\"dungeon_world\":%d,\"level\":%d,\"entry_item\":%u",
            Warp->WorldID, Warp->NpcID, (Warp->ClientIndexKnown && Warp->ClientIndex >= 0) ? Warp->ClientIndex : Warp->Index, Warp->Index, Warp->Type,
            DungeonData ? DungeonData->WorldID : -1, DungeonData ? DungeonData->EntryConditionLevel : -1,
            DungeonData ? DungeonData->EntryItem.ID : 0);
        RTEventLogWrite("dungeon_entry", Warp->TargetID, -1, Fields);
    }
}

Void RTDungeonDumpSummaries(RTRuntimeRef Runtime) {
    if (!RTEventLogEnabled() || !Runtime) return;
    for (Int32 Index = 0; Index < Runtime->DungeonDataCount; Index++) {
        RTDungeonDataRef DungeonData = &Runtime->DungeonData[Index];
        Char Parts[2048] = "";
        Int32 PartsLength = 0, Mobs = 0;
        for (Int32 PartIndex = 0; PartIndex < DungeonData->PatternPartCount; PartIndex++) {
            Int32 PartID = DungeonData->PatternPartIndices[PartIndex];
            RTMissionDungeonPatternPartDataRef Part = RTRuntimeGetPatternPartByID(Runtime, PartID);
            PartsLength += snprintf(Parts + PartsLength, sizeof(Parts) - (size_t)PartsLength, "%s%d:",
                PartIndex ? "|" : "", PartID);
            if (!Part) {
                PartsLength += snprintf(Parts + PartsLength, sizeof(Parts) - (size_t)PartsLength, "missing");
                continue;
            }
            Mobs += Part->MobTable.Count;
            Bool Wrote = false;
            for (Int32 MobIndex = 0; MobIndex < Part->MissionMobCount && MobIndex < RUNTIME_MAX_QUEST_COUNTER_COUNT; MobIndex++) {
                Int32 Required = Part->MissionMobs[MobIndex].MaxCount > 0
                    ? Part->MissionMobs[MobIndex].MaxCount : Part->MissionMobs[MobIndex].Count;
                PartsLength += snprintf(Parts + PartsLength, sizeof(Parts) - (size_t)PartsLength, "%sm%dx%d",
                    Wrote ? "," : "", Part->MissionMobs[MobIndex].MobID, Required);
                Wrote = true;
            }
            if (Part->MissionNpcID > 0) {
                PartsLength += snprintf(Parts + PartsLength, sizeof(Parts) - (size_t)PartsLength, "%sn%d",
                    Wrote ? "," : "", Part->MissionNpcID);
            }
            if (PartsLength >= (Int32)sizeof(Parts)) {
                PartsLength = (Int32)sizeof(Parts) - 1;
                break;
            }
        }
        Char Fields[2304];
        snprintf(Fields, sizeof(Fields), "\"mobs\":%d,\"triggers\":%d,\"actions\":%d,\"gates\":%d,\"parts\":\"%s\"",
            Mobs, DungeonData->TriggerCount, DungeonData->TriggerActionCount, DungeonData->GateControlCount, Parts);
        RTEventLogWrite("dungeon_summary", DungeonData->DungeonID, -1, Fields);
    }
}

Void RTQuestDumpSummaries(RTRuntimeRef Runtime) {
    if (!RTEventLogEnabled() || !Runtime) return;
    PlanBuffer Buffer = { .Data = malloc(DUNGEON_PLAN_BUFFER_SIZE) };
    if (!Buffer.Data) return;
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        RTQuestDataRef Quest = &Runtime->QuestData[Index];
        Buffer.Length = 0;
        Buffer.Overflow = false;
        Buffer.Data[0] = 0;
        PlanAppend(&Buffer, "\"quest\":%d,\"qtype\":%d,\"party\":%d,\"level\":%d,\"mobs\":\"", Quest->ID, Quest->Type,
            Quest->Party, Quest->Condition.Level);
        for (Int32 Mob = 0; Mob < Quest->MissionMobCount && Mob < RUNTIME_MAX_QUEST_COUNTER_COUNT; Mob++) {
            PlanAppend(&Buffer, "%s%d:%d", Mob ? "," : "", Quest->MissionMobs[Mob].Value[0], Quest->MissionMobs[Mob].Value[1]);
        }
        PlanAppend(&Buffer, "\",\"items\":\"");
        for (Int32 Item = 0; Item < Quest->MissionItemCount && Item < RUNTIME_MAX_QUEST_COUNTER_COUNT; Item++) {
            PlanAppend(&Buffer, "%s%d:%d:%d", Item ? "," : "", Quest->MissionItems[Item].Value[0],
                Quest->MissionItems[Item].Value[1], Quest->MissionItems[Item].Value[2]);
        }
        PlanAppend(&Buffer, "\",\"dungeons\":\"");
        for (Int32 Dungeon = 0; Dungeon < Quest->MissionDungeonCount && Dungeon < RUNTIME_MAX_QUEST_COUNTER_COUNT; Dungeon++) {
            PlanAppend(&Buffer, "%s%d:%d", Dungeon ? "," : "", Quest->MissionDungeons[Dungeon].Value[0],
                Quest->MissionDungeons[Dungeon].Value[1]);
        }
        PlanAppend(&Buffer, "\",\"entries\":\"");
        for (Int32 Entry = 0; Entry < Quest->DungeonEntryCount && Entry < RUNTIME_QUEST_MAX_DUNGEON_ENTRIES; Entry++) {
            PlanAppend(&Buffer, "%s%d", Entry ? "," : "", Quest->DungeonEntries[Entry]);
        }
        PlanAppend(&Buffer, "\",\"npcs\":%d", Quest->NpcSet.Count);
        RTEventLogWrite("quest_summary", 0, -1, Buffer.Data);
    }
    free(Buffer.Data);
}

static Void PlanTilePath(RTRuntimeRef Runtime, RTWorldRef World, Char* Path, Int32 Length, Bool Directory) {
    if (Directory) snprintf(Path, (size_t)Length, "%s/tiles", RTEventLogDirectory());
    else snprintf(Path, (size_t)Length, "%s/tiles/%d-%d.bin", RTEventLogDirectory(), World->DungeonID,
        RTDungeonInstanceIndex(Runtime, World));
}

Void RTDungeonRefreshTiles(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!RTEventLogEnabled() || !World || !World->TelemetryEnabled || !World->Tiles || !RTEventLogDirectory()[0]) return;
    Char Path[1200];
    PlanTilePath(Runtime, World, Path, sizeof(Path), true);
    PlanMakeDirectory(Path);
    PlanTilePath(Runtime, World, Path, sizeof(Path), false);
    RTDungeonDumpTiles(World, Path);
}

Void RTDungeonDumpPlan(RTRuntimeRef Runtime, RTWorldRef World) {
    if (!RTEventLogEnabled() || !Runtime || !World || !World->TelemetryEnabled) return;

    RTDungeonDataRef DungeonData = RTRuntimeGetDungeonDataByID(Runtime, World->DungeonID);
    if (!DungeonData) return;

    Int32 Instance = RTDungeonInstanceIndex(Runtime, World);
    Char TileName[128];
    snprintf(TileName, sizeof(TileName), "tiles/%d-%d.bin", World->DungeonID, Instance);

    PlanBuffer Buffer = { .Data = malloc(DUNGEON_PLAN_BUFFER_SIZE) };
    if (!Buffer.Data) return;

    PlanAppend(&Buffer, "\"world\":%d,\"owner\":%u,\"tiles\":\"%s\",\"triggers\":[", World->WorldIndex,
        (UInt32)World->Owner.Serial, TileName);
    for (Int32 Index = 0; Index < DungeonData->TriggerCount; Index++) {
        RTDungeonTriggerDataRef Trigger = &DungeonData->TriggerData[Index];
        if (Trigger->TriggerType == 3) {
            PlanAppend(&Buffer, "%s{\"trigger\":%d,\"group\":%d,\"kind\":3,\"npc\":%d}", Index ? "," : "",
                Trigger->TriggerID, Trigger->ActionGroupID, Trigger->TriggerNpcID);
        } else {
            PlanAppend(&Buffer, "%s{\"trigger\":%d,\"group\":%d}", Index ? "," : "", Trigger->TriggerID, Trigger->ActionGroupID);
        }
    }
    PlanAppend(&Buffer, "],\"actions\":[");
    for (Int32 Index = 0; Index < DungeonData->TriggerActionCount; Index++) {
        RTDungeonTriggerActionDataRef Action = &DungeonData->TriggerActionData[Index];
        PlanAppend(&Buffer, "%s{\"group\":%d,\"target\":%d,\"action\":%d}", Index ? "," : "",
            Action->ActionGroupID, Action->TargetID, Action->ActionType);
    }

    PlanAppend(&Buffer, "],\"gates\":[");
    Int32 Written = 0;
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (!PlanIsGateMob(DungeonData, Mob)) continue;
        PlanAppend(&Buffer, "%s%u", Written++ ? "," : "", (UInt32)Mob->ID.EntityIndex);
    }

    PlanAppend(&Buffer, "],\"bosses\":[");
    Written = 0;
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        if (!Mob->Data || !Mob->Data->Boss) continue;
        PlanAppend(&Buffer, "%s%u", Written++ ? "," : "", (UInt32)Mob->ID.EntityIndex);
    }

    PlanAppend(&Buffer, "],\"mobs\":[");
    for (Int32 Index = 0; Index < World->MobTable.Count; Index++) {
        RTMobRef Mob = &World->MobTable.Mobs[Index];
        PlanAppend(&Buffer,
            "%s{\"idx\":%u,\"species\":%d,\"x\":%d,\"y\":%d,\"boss\":%d,\"gate\":%d,\"default\":%d,\"kill_trigger\":%d}",
            Index ? "," : "", (UInt32)Mob->ID.EntityIndex, Mob->Spawn.MobSpeciesID,
            Mob->Spawn.AreaX + Mob->Spawn.AreaWidth / 2, Mob->Spawn.AreaY + Mob->Spawn.AreaHeight / 2,
            (Mob->Data && Mob->Data->Boss) ? 1 : 0, PlanIsGateMob(DungeonData, Mob) ? 1 : 0,
            Mob->Spawn.SpawnDefault, Mob->Spawn.KillTriggerID);
    }

    PlanAppend(&Buffer, "],\"parts\":[");
    for (Int32 Index = 0; Index < DungeonData->PatternPartCount; Index++) {
        RTMissionDungeonPatternPartDataRef Part = RTRuntimeGetPatternPartByID(Runtime, DungeonData->PatternPartIndices[Index]);
        PlanAppend(&Buffer, "%s{\"id\":%d,\"npc\":%d,\"mobs\":[", Index ? "," : "",
            DungeonData->PatternPartIndices[Index], Part ? Part->MissionNpcID : 0);
        for (Int32 MobIndex = 0; Part && MobIndex < Part->MissionMobCount; MobIndex++) {
            PlanAppend(&Buffer, "%s{\"species\":%d,\"count\":%d}", MobIndex ? "," : "",
                Part->MissionMobs[MobIndex].MobID, Part->MissionMobs[MobIndex].MaxCount);
        }
        PlanAppend(&Buffer, "]}");
    }
    PlanAppend(&Buffer, "],\"npcs\":[");
    Written = 0;
    for (Int32 Index = 0; Index < Runtime->NpcCount; Index++) {
        RTNpcRef Npc = &Runtime->Npcs[Index];
        if (Npc->WorldID != World->WorldIndex) continue;
        PlanAppend(&Buffer, "%s{\"id\":%d,\"x\":%d,\"y\":%d}", Written++ ? "," : "", Npc->ID, Npc->X, Npc->Y);
    }

    PlanAppend(&Buffer, "],\"portals\":[");
    Written = 0;
    for (Int32 Index = 0; Index < Runtime->WarpCount; Index++) {
        RTWarpRef Warp = &Runtime->Warps[Index];
        if (Warp->WorldID != World->WorldIndex || Warp->Type != RUNTIME_WARP_TYPE_GATE) continue;
        RTWarpIndexRef Destination = RTRuntimeGetWarpIndexByID(Runtime, Warp->TargetID);
        RTNpcRef Npc = RTRuntimeGetNpcByWorldNpcID(Runtime, Warp->WorldID, Warp->NpcID);
        if (!Npc || !Destination || Destination->WorldID != World->WorldIndex) continue;
        Int32 Order = Warp->ClientIndexKnown && Warp->ClientIndex >= 0 ? Warp->ClientIndex : Warp->Index;
        PlanAppend(&Buffer, "%s{\"npc\":%d,\"order\":%d,\"x\":%d,\"y\":%d}",
            Written++ ? "," : "", Npc->ID, Order, Npc->X, Npc->Y);
    }

    PlanAppend(&Buffer, "],\"quests\":[");
    Written = 0;
    for (Int32 Index = 0; Index < Runtime->QuestDataCount; Index++) {
        RTQuestDataRef Quest = &Runtime->QuestData[Index];
        if (!PlanQuestBelongsToDungeon(Quest, World)) continue;
        Int32 BeginNpc = (Quest->QuestBeginNpcIndex >= 0 && Quest->QuestBeginNpcIndex < Quest->NpcSet.Count)
            ? Quest->NpcSet.Npcs[Quest->QuestBeginNpcIndex].NpcID : -1;
        PlanAppend(&Buffer, "%s{\"id\":%d,\"party\":%d,\"begin_npc\":%d,\"npc_set\":%d,\"npcs\":[", Written++ ? "," : "",
            Quest->ID, Quest->Party ? 1 : 0, BeginNpc, Quest->NpcSet.ID);
        for (Int32 NpcIndex = 0; NpcIndex < Quest->NpcSet.Count && NpcIndex < RUNTIME_MEMORY_MAX_QUEST_NPC_COUNT; NpcIndex++) {
            RTQuestNpcDataRef Npc = &Quest->NpcSet.Npcs[NpcIndex];
            PlanAppend(&Buffer, "%s{\"world\":%d,\"npc\":%d,\"order\":%d,\"action\":%d}", NpcIndex ? "," : "",
                Npc->WorldID, Npc->NpcID, Npc->NpcActionOrder, Npc->ActionType);
        }
        PlanAppend(&Buffer, "],\"mobs\":[");
        for (Int32 MobIndex = 0; MobIndex < Quest->MissionMobCount && MobIndex < RUNTIME_MAX_QUEST_COUNTER_COUNT; MobIndex++) {
            PlanAppend(&Buffer, "%s{\"species\":%d,\"count\":%d}", MobIndex ? "," : "",
                Quest->MissionMobs[MobIndex].Value[0], Quest->MissionMobs[MobIndex].Value[1]);
        }
        PlanAppend(&Buffer, "],\"items\":[");
        for (Int32 ItemIndex = 0; ItemIndex < Quest->MissionItemCount && ItemIndex < RUNTIME_MAX_QUEST_COUNTER_COUNT; ItemIndex++) {
            PlanAppend(&Buffer, "%s{\"item\":%d,\"option\":%d,\"count\":%d}", ItemIndex ? "," : "",
                Quest->MissionItems[ItemIndex].Value[0], Quest->MissionItems[ItemIndex].Value[1],
                Quest->MissionItems[ItemIndex].Value[2]);
        }
        PlanAppend(&Buffer, "]}");
    }
    PlanAppend(&Buffer, "]");
    PlanAppendOwnerState(&Buffer, Runtime, World);

    RTDungeonRefreshTiles(Runtime, World);

    if (Buffer.Overflow) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Test bot dungeon plan too large: dungeon=%d", World->DungeonID);
        RTEventLogWrite("dungeon_plan", World->DungeonID, Instance, "\"error\":\"overflow\"");
    } else {
        RTEventLogWrite("dungeon_plan", World->DungeonID, Instance, Buffer.Data);
    }
    free(Buffer.Data);
}
