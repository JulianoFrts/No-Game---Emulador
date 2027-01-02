#include "EventPass.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Notification.h"
#include <CoreLib/Archive.h>
#include <CoreLib/ParsePrimitives.h>
#include <CoreLib/ServerDataArchive.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Tempo maximo aceito nas 5 datas de cada temporada (int64 positivo) */
#define EVENT_PASS_MAX_TIME 0x7FFFFFFFFFFFFFFFULL
#define EVENT_PASS_LOGIN_DELAY_MS 1000

static UInt8* kEventPassBlob = NULL;
static UInt32 kEventPassBlobLength = 0;
static Bool kEventPassEnabled = false;
static Bool kAutoShift = false;
static Bool kActivateAll = false;
static UInt32 kAnchorSeasonIndex = 0;
static UInt64 kShiftBackSeconds = 0;
static Bool kEmptyTable = true;

static EventPassSeason kSeasons[EVENT_PASS_MAX_SEASONS];
static UInt32 kSeasonCount = 0;
static EventPassSetting kSettings[EVENT_PASS_MAX_SETTINGS];
static UInt32 kSettingCount = 0;
static EventPassMission kMissions[EVENT_PASS_MAX_MISSIONS];
static UInt32 kMissionCount = 0;
static EventPassGrade kGrades[EVENT_PASS_MAX_GRADES];
static UInt32 kGradeCount = 0;
static EventPassReward kRewards[EVENT_PASS_MAX_REWARDS];
static UInt32 kRewardCount = 0;

/* Missoes ativas agora (grupos do mission_season atual de cada temporada), na ordem temporada/grupo/indice. A posicao na lista
 * e a mesma no EventPassProgress e nas mascaras de cada cliente. */
typedef struct {
    UInt8 SeasonIndex;
    Bool Daily;
    const EventPassMission* Mission;
} EventPassActiveMission;
static EventPassActiveMission kActive[EVENT_PASS_MAX_ACTIVE_MISSIONS];
static UInt32 kActiveCount = 0;
static Void EventPassUpdateMissionSeasons(Void);

static UInt16 EventPassRead16(const UInt8* Data) {
    UInt16 Value;
    memcpy(&Value, Data, sizeof(Value));
    return Value;
}

static UInt32 EventPassRead32(const UInt8* Data) {
    UInt32 Value;
    memcpy(&Value, Data, sizeof(Value));
    return Value;
}

static UInt64 EventPassRead64(const UInt8* Data) {
    UInt64 Value;
    memcpy(&Value, Data, sizeof(Value));
    return Value;
}

static Void EventPassWrite16(UInt8* Data, UInt16 Value) {
    memcpy(Data, &Value, sizeof(Value));
}

static Void EventPassWrite32(UInt8* Data, UInt32 Value) {
    memcpy(Data, &Value, sizeof(Value));
}

static Void EventPassFree(Void) {
    free(kEventPassBlob);
    kEventPassBlob = NULL;
    kEventPassBlobLength = 0;
    kEventPassEnabled = false;
    kAutoShift = false;
    kActivateAll = false;
    kAnchorSeasonIndex = 0;
    kShiftBackSeconds = 0;
    kEmptyTable = true;
    memset(kSeasons, 0, sizeof(kSeasons));
    memset(kSettings, 0, sizeof(kSettings));
    memset(kMissions, 0, sizeof(kMissions));
    memset(kGrades, 0, sizeof(kGrades));
    memset(kRewards, 0, sizeof(kRewards));
    kSeasonCount = 0;
    kSettingCount = 0;
    kMissionCount = 0;
    kGradeCount = 0;
    kRewardCount = 0;
    kActiveCount = 0;
}

static Bool EventPassSeasonExists(UInt32 EventPassId) {
    for (UInt32 Index = 0; Index < kSeasonCount; Index++) {
        if (kSeasons[Index].EventPassId == EventPassId) return true;
    }
    return false;
}

/* ---------- leitura de event_pass.xml: monta os bytes do S2C 2999 ---------- */

/* Tipos em que o cliente mostra o nome de um calabouco ou item: Fields[4] traz o ID e Fields[24] a meta */
static Bool EventPassTypeHasIds(UInt32 Type) {
    switch (Type) {
        case EVENT_PASS_MISSION_EXTRACT_ITEM:
        case EVENT_PASS_MISSION_REQUEST_CRAFT:
        case EVENT_PASS_MISSION_DUNGEON_COMPLETE:
        case EVENT_PASS_MISSION_DUNGEON_ENTER:
        case EVENT_PASS_MISSION_LOOT_ITEM:
        case EVENT_PASS_MISSION_USE_ITEM:
        case EVENT_PASS_MISSION_DUNGEON_LIST:
        case EVENT_PASS_MISSION_REQUEST_CRAFT_2:
            return true;
        default:
            return false;
    }
}

/* Proximo registro zerado do pacote; NULL quando passa do tamanho maximo (u16) */
static UInt8* EventPassAppend(UInt8* Data, UInt32* Length, UInt32 Size) {
    if (*Length + Size > 0xFFFFU) return NULL;
    UInt8* Record = Data + *Length;
    memset(Record, 0, Size);
    *Length += Size;
    return Record;
}

static Bool EventPassReadSeasons(Archive* Xml, Int32 Root, UInt8* Data, UInt32* Length, UInt32* Count) {
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "season"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Id = 0, Days = 0, PremiumSkill = 0, Weeks = 0;
        UInt64 StartTime = 0;
        Char Name[1024] = { 0 };
        if (!ParseAttributeUInt32(Xml, It->Index, "id", &Id) || !ParseAttributeString(Xml, It->Index, "name", Name, sizeof(Name)) ||
            !ParseAttributeUInt64(Xml, It->Index, "start_time", &StartTime) || !ParseAttributeUInt32(Xml, It->Index, "days", &Days) ||
            !ParseAttributeUInt32(Xml, It->Index, "premium_skill", &PremiumSkill)) return false;
        for (ArchiveIterator* Week = ArchiveQueryNodeIteratorFirst(Xml, It->Index, "week"); Week; Week = ArchiveQueryNodeIteratorNext(Xml, Week)) Weeks++;
        if (!Name[0] || strlen(Name) >= 30 || !StartTime || StartTime > 0xFFFFFFFFULL || Days < 1 || Days > 3650 || Weeks < 1) return false;

        UInt8* Record = EventPassAppend(Data, Length, EVENT_PASS_SEASON_WIRE_SIZE);
        if (!Record) return false;
        /* Inicio, fim e os tres proximos reinicios, que o EventPassShiftTimes recalcula a cada envio */
        UInt64 EndTime = StartTime + (UInt64)Days * 86400ULL;
        UInt64 Times[5] = { StartTime, EndTime, EndTime, EndTime, EndTime };
        EventPassWrite32(Record, Id);
        memcpy(Record + 4, Name, strlen(Name));
        memcpy(Record + 34, Times, sizeof(Times));
        Record[74] = 1;
        EventPassWrite32(Record + 75, Weeks);
        EventPassWrite32(Record + 79, EVENT_PASS_POINT_STEP);
        EventPassWrite32(Record + 83, PremiumSkill);
        *Count += 1;
    }
    return *Count > 0;
}

/* As semanas de cada temporada vao de 1 em diante, sem pular: o EventPassUpdateMissionSeasons conta por elas */
static Bool EventPassReadWeeks(Archive* Xml, Int32 Root, UInt8* Data, UInt32* Length, UInt32* Count) {
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "season"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Id = 0, PointLimit = 0, Expected = 1;
        if (!ParseAttributeUInt32(Xml, It->Index, "id", &Id) || !ParseAttributeUInt32(Xml, It->Index, "point_limit", &PointLimit) ||
            PointLimit > 0xFFFFU) return false;
        for (ArchiveIterator* Week = ArchiveQueryNodeIteratorFirst(Xml, It->Index, "week"); Week; Week = ArchiveQueryNodeIteratorNext(Xml, Week)) {
            UInt32 Number = 0, Daily = 0, Weekly = 0;
            if (!ParseAttributeUInt32(Xml, Week->Index, "number", &Number) || !ParseAttributeUInt32(Xml, Week->Index, "daily", &Daily) ||
                !ParseAttributeUInt32(Xml, Week->Index, "weekly", &Weekly) || Number != Expected || Number > 0xFFU) return false;
            Expected++;
            UInt8* Record = EventPassAppend(Data, Length, EVENT_PASS_SETTING_WIRE_SIZE);
            if (!Record) return false;
            EventPassWrite32(Record, Id);
            Record[4] = (UInt8)Number;
            EventPassWrite32(Record + 5, Daily);
            EventPassWrite32(Record + 9, Weekly);
            EventPassWrite16(Record + 13, (UInt16)PointLimit);
            *Count += 1;
        }
    }
    return true;
}

static Bool EventPassReadMissions(Archive* Xml, Int32 Root, UInt8* Data, UInt32* Length, UInt32* Count) {
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "missions"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Group = 0;
        if (!ParseAttributeUInt32(Xml, It->Index, "group", &Group)) return false;
        for (ArchiveIterator* Node = ArchiveQueryNodeIteratorFirst(Xml, It->Index, "mission"); Node; Node = ArchiveQueryNodeIteratorNext(Xml, Node)) {
            UInt32 Index = 0, Type = 0, Target = 0, Points = 0;
            Char Ids[1024] = { 0 };
            if (!ParseAttributeUInt32(Xml, Node->Index, "index", &Index) || !ParseAttributeUInt32(Xml, Node->Index, "type", &Type) ||
                !ParseAttributeUInt32(Xml, Node->Index, "target", &Target) || !ParseAttributeUInt32(Xml, Node->Index, "points", &Points) ||
                Type < 1 || Target < 1 || Target == 0xFFFFFFFFU || Points < 1 || Points > 0x7FFFU) return false;
            Bool HasIds = ParseAttributeString(Xml, Node->Index, "ids", Ids, sizeof(Ids));
            if (HasIds != EventPassTypeHasIds(Type)) return false;

            UInt8* Record = EventPassAppend(Data, Length, EVENT_PASS_MISSION_WIRE_SIZE);
            if (!Record) return false;
            EventPassWrite32(Record, Group);
            EventPassWrite32(Record + 4, Index);
            EventPassWrite32(Record + 8, Type);
            EventPassWrite32(Record + 12, 1);
            EventPassWrite32(Record + 24 * 4, 0xFFFFFFFFU);
            EventPassWrite32(Record + 25 * 4, Points);
            if (HasIds) {
                /* Pares ID/opcao a partir de Fields[4], no maximo 10 */
                UInt32 IdCount = 0;
                const Char* Cursor = Ids;
                while (true) {
                    Char* End = NULL;
                    unsigned long long Id = strtoull(Cursor, &End, 10);
                    if (End == Cursor || Id > 0xFFFFFFFFULL || IdCount == 10 || (*End && *End != ',')) return false;
                    EventPassWrite32(Record + (4 + IdCount * 2) * 4, (UInt32)Id);
                    IdCount++;
                    if (!*End) break;
                    Cursor = End + 1;
                }
                EventPassWrite32(Record + 12, IdCount);
                EventPassWrite32(Record + 24 * 4, Target);
            } else {
                EventPassWrite32(Record + 4 * 4, Target);
                if (Type == EVENT_PASS_MISSION_COUPON) EventPassWrite32(Record + 24 * 4, Target);
            }
            *Count += 1;
        }
    }
    return *Count > 0;
}

static Bool EventPassReadGrades(Archive* Xml, Int32 Root, UInt8* Data, UInt32* Length, UInt32* Count) {
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "season"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Id = 0, Levels = 0, Points = 0;
        if (!ParseAttributeUInt32(Xml, It->Index, "id", &Id) || !ParseAttributeUInt32(Xml, It->Index, "levels", &Levels) ||
            !ParseAttributeUInt32(Xml, It->Index, "level_points", &Points) ||
            Levels < 1 || Levels >= EVENT_PASS_GRADE_LIMIT || Points < 1 || Points > 0xFFFFU) return false;
        for (UInt32 Level = 1; Level <= Levels; Level++) {
            UInt8* Record = EventPassAppend(Data, Length, EVENT_PASS_GRADE_WIRE_SIZE);
            if (!Record) return false;
            EventPassWrite32(Record, Id);
            EventPassWrite32(Record + 4, Level);
            EventPassWrite32(Record + 8, Points);
            *Count += 1;
        }
    }
    return true;
}

/* <level>: "free"/"premium" = item, com "_count" (pilha) opcional; "free_effect"/"premium_effect" = tecnica passiva */
static Bool EventPassReadRewards(Archive* Xml, Int32 Root, UInt8* Data, UInt32* Length, UInt32* Count) {
    static const struct { CString Item; CString Quantity; CString Effect; } Names[2] = {
        { "free", "free_count", "free_effect" }, { "premium", "premium_count", "premium_effect" } };
    for (ArchiveIterator* It = ArchiveQueryNodeIteratorFirst(Xml, Root, "levels"); It; It = ArchiveQueryNodeIteratorNext(Xml, It)) {
        UInt32 Season = 0;
        if (!ParseAttributeUInt32(Xml, It->Index, "season", &Season)) return false;
        for (ArchiveIterator* Node = ArchiveQueryNodeIteratorFirst(Xml, It->Index, "level"); Node; Node = ArchiveQueryNodeIteratorNext(Xml, Node)) {
            UInt32 Level = 0;
            if (!ParseAttributeUInt32(Xml, Node->Index, "number", &Level) || Level < 1 || Level > EVENT_PASS_GRADE_LIMIT) return false;
            for (UInt32 Track = 0; Track < 2; Track++) {
                UInt32 Item = 0, Quantity = 0, Effect = 0;
                Bool HasItem = ParseAttributeUInt32(Xml, Node->Index, Names[Track].Item, &Item);
                Bool HasEffect = ParseAttributeUInt32(Xml, Node->Index, Names[Track].Effect, &Effect);
                Bool HasQuantity = ParseAttributeUInt32(Xml, Node->Index, Names[Track].Quantity, &Quantity);
                if (!HasItem && !HasEffect && !HasQuantity) continue;
                if (HasItem == HasEffect || (HasItem && !Item) || (HasEffect && !Effect) ||
                    (HasQuantity && (!HasItem || Quantity < 1 || Quantity > 0xFFFFU))) return false;
                UInt8* Record = EventPassAppend(Data, Length, EVENT_PASS_REWARD_WIRE_SIZE);
                if (!Record) return false;
                EventPassWrite32(Record, Season);
                EventPassWrite32(Record + 4, Level);
                EventPassWrite32(Record + 8, Track);
                EventPassWrite32(Record + 12, Item);
                EventPassWrite32(Record + 20, Quantity);
                EventPassWrite32(Record + 28, HasItem ? 1U : 0U); /* slots ocupados no inventario */
                EventPassWrite32(Record + 36, Effect);
                *Count += 1;
            }
        }
    }
    return *Count > 0;
}

/* Devolve o S2C 2999 montado (malloc) ou NULL. Ordem dos registros: temporadas, semanas, missoes, niveis, premios. */
static UInt8* EventPassBuildFromXml(CString Path, Int32* OutLength) {
    if (!ServerDataArchiveExists(Path)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: file missing: %s", Path);
        return NULL;
    }
    Archive Xml = { 0 };
    if (!ServerDataLoadArchive(&Xml, Path, false)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: failed to parse: %s", Path);
        return NULL;
    }
    UInt8* Data = (UInt8*)calloc(1, 0x10000);
    UInt32 Length = 30;
    UInt32 Counts[5] = { 0 };
    const Char* Invalid = NULL;
    Int32 Root = ArchiveNodeGetChildByPath(&Xml, -1, "event_pass");
    if (!Data) Invalid = "memory";
    else if (Root < 0) Invalid = "event_pass";
    else if (!EventPassReadSeasons(&Xml, Root, Data, &Length, &Counts[0])) Invalid = "season";
    else if (!EventPassReadWeeks(&Xml, Root, Data, &Length, &Counts[1])) Invalid = "week";
    else if (!EventPassReadMissions(&Xml, Root, Data, &Length, &Counts[2])) Invalid = "missions";
    else if (!EventPassReadGrades(&Xml, Root, Data, &Length, &Counts[3])) Invalid = "season levels";
    else if (!EventPassReadRewards(&Xml, Root, Data, &Length, &Counts[4])) Invalid = "levels";
    ArchiveUnload(&Xml);
    if (Invalid) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: invalid <%s> in %s", Invalid, Path);
        free(Data);
        return NULL;
    }
    EventPassWrite16(Data, 0xB7E2);
    EventPassWrite16(Data + 2, (UInt16)Length);
    EventPassWrite16(Data + 4, EVENT_PASS_OPCODE_REQUEST);
    EventPassWrite32(Data + 6, 1);
    for (Int32 Index = 0; Index < 5; Index++) EventPassWrite32(Data + 10 + Index * 4, Counts[Index]);
    *OutLength = (Int32)Length;
    return Data;
}

/* Valida o S2C 2999 montado e preenche as listas do servidor */
static Bool EventPassParseBlob(const UInt8* Data, Int32 Length) {
    if (Length < 30) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: S2C 2999 too short (%d bytes)", Length);
        return false;
    }
    if (EventPassRead16(Data) != 0xB7E2 || EventPassRead16(Data + 4) != EVENT_PASS_OPCODE_REQUEST) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: S2C 2999 magic/opcode mismatch");
        return false;
    }
    if ((Int32)EventPassRead16(Data + 2) != Length) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: S2C 2999 length field %u != file size %d",
            (unsigned)EventPassRead16(Data + 2), Length);
        return false;
    }

    UInt32 SeasonCount = EventPassRead32(Data + 10);
    UInt32 SettingCount = EventPassRead32(Data + 14);
    UInt32 MissionCount = EventPassRead32(Data + 18);
    UInt32 GradeCount = EventPassRead32(Data + 22);
    UInt32 RewardCount = EventPassRead32(Data + 26);
    if (SeasonCount == 0 || SeasonCount > EVENT_PASS_MAX_SEASONS ||
        SettingCount > EVENT_PASS_MAX_SETTINGS || MissionCount > EVENT_PASS_MAX_MISSIONS ||
        GradeCount > EVENT_PASS_MAX_GRADES || RewardCount > EVENT_PASS_MAX_REWARDS) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: S2C 2999 counts out of range seasons=%u settings=%u missions=%u grades=%u rewards=%u",
            (unsigned)SeasonCount, (unsigned)SettingCount, (unsigned)MissionCount, (unsigned)GradeCount, (unsigned)RewardCount);
        return false;
    }

    UInt64 Expected = 30ULL +
        (UInt64)SeasonCount * EVENT_PASS_SEASON_WIRE_SIZE +
        (UInt64)SettingCount * EVENT_PASS_SETTING_WIRE_SIZE +
        (UInt64)MissionCount * EVENT_PASS_MISSION_WIRE_SIZE +
        (UInt64)GradeCount * EVENT_PASS_GRADE_WIRE_SIZE +
        (UInt64)RewardCount * EVENT_PASS_REWARD_WIRE_SIZE;
    if (Expected != (UInt64)Length) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: S2C 2999 size mismatch expected=%llu file=%d",
            (unsigned long long)Expected, Length);
        return false;
    }

    UInt32 Pos = 30;
    for (UInt32 Index = 0; Index < SeasonCount; Index++, Pos += EVENT_PASS_SEASON_WIRE_SIZE) {
        const UInt8* Record = Data + Pos;
        EventPassSeason* Season = &kSeasons[Index];
        Season->EventPassId = EventPassRead32(Record + 0);
        memcpy(Season->Name, Record + 4, 30);
        Season->Name[30] = '\0';
        for (Int32 Time = 0; Time < 5; Time++) {
            Season->Times[Time] = EventPassRead64(Record + 34 + Time * 8);
            if (Season->Times[Time] == 0 || Season->Times[Time] > EVENT_PASS_MAX_TIME) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: season %u has invalid time[%d]",
                    (unsigned)Season->EventPassId, Time);
                return false;
            }
        }
        Season->MissionSeason = Record[74];
        for (Int32 Param = 0; Param < 4; Param++) {
            Season->Param[Param] = EventPassRead32(Record + 75 + Param * 4);
        }
        if (Season->Times[0] == 0 || Season->Times[1] == 0 || Season->MissionSeason == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: season %u has zero start/end/mission season",
                (unsigned)Season->EventPassId);
            return false;
        }
        for (UInt32 Extra = 0; Extra < Index; Extra++) {
            if (kSeasons[Extra].EventPassId == Season->EventPassId) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: duplicated season id %u", (unsigned)Season->EventPassId);
                return false;
            }
        }
    }
    kSeasonCount = SeasonCount;

    for (UInt32 Index = 0; Index < SettingCount; Index++, Pos += EVENT_PASS_SETTING_WIRE_SIZE) {
        const UInt8* Record = Data + Pos;
        EventPassSetting* Setting = &kSettings[Index];
        Setting->EventPassId = EventPassRead32(Record + 0);
        Setting->MissionSeason = Record[4];
        Setting->DailyGroup = EventPassRead32(Record + 5);
        Setting->WeeklyGroup = EventPassRead32(Record + 9);
        Setting->PointLimit = EventPassRead16(Record + 13);
        Setting->Tail0 = Record[15];
        Setting->Tail1 = Record[16];
        if (!EventPassSeasonExists(Setting->EventPassId) || Setting->MissionSeason == 0 ||
            Setting->DailyGroup == 0 || Setting->WeeklyGroup == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: invalid mission setting %u (pass=%u season=%u daily=%u weekly=%u)",
                (unsigned)Index, (unsigned)Setting->EventPassId, (unsigned)Setting->MissionSeason,
                (unsigned)Setting->DailyGroup, (unsigned)Setting->WeeklyGroup);
            return false;
        }
    }
    kSettingCount = SettingCount;

    for (UInt32 Index = 0; Index < MissionCount; Index++, Pos += EVENT_PASS_MISSION_WIRE_SIZE) {
        const UInt8* Record = Data + Pos;
        EventPassMission* Mission = &kMissions[Index];
        for (Int32 Field = 0; Field < 26; Field++) {
            Mission->Fields[Field] = EventPassRead32(Record + Field * 4);
        }
        Mission->Group = Mission->Fields[0];
        Mission->Index = Mission->Fields[1];
        Mission->Type = Mission->Fields[2];
        Mission->Param = Mission->Fields[3];
        Mission->Target = Mission->Fields[24] != 0xFFFFFFFFU ? Mission->Fields[24] : Mission->Fields[4];
        Mission->Points = (Int32)(Int16)(UInt16)(Mission->Fields[25] & 0xFFFFU);
        if (Mission->Group == 0 || Mission->Index == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: mission %u has zero group/index", (unsigned)Index);
            return false;
        }
    }
    kMissionCount = MissionCount;

    for (UInt32 Index = 0; Index < GradeCount; Index++, Pos += EVENT_PASS_GRADE_WIRE_SIZE) {
        const UInt8* Record = Data + Pos;
        EventPassGrade* Grade = &kGrades[Index];
        Grade->EventPassId = EventPassRead32(Record + 0);
        Grade->Grade = EventPassRead32(Record + 4);
        Grade->RequiredPoint = EventPassRead32(Record + 8);
        if (!EventPassSeasonExists(Grade->EventPassId) || Grade->Grade == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: invalid grade record %u (pass=%u grade=%u)",
                (unsigned)Index, (unsigned)Grade->EventPassId, (unsigned)Grade->Grade);
            return false;
        }
    }
    kGradeCount = GradeCount;

    for (UInt32 Index = 0; Index < RewardCount; Index++, Pos += EVENT_PASS_REWARD_WIRE_SIZE) {
        const UInt8* Record = Data + Pos;
        EventPassReward* Reward = &kRewards[Index];
        Reward->EventPassId = EventPassRead32(Record + 0);
        Reward->Grade = EventPassRead32(Record + 4);
        Reward->Track = EventPassRead32(Record + 8);
        Reward->ItemIdx = EventPassRead32(Record + 12);
        Reward->ItemOpt = EventPassRead32(Record + 16);
        Reward->ItemDataLow = EventPassRead32(Record + 20);
        Reward->ItemDataHigh = EventPassRead32(Record + 24);
        Reward->ItemCount = EventPassRead32(Record + 28);
        Reward->DurationIdx = EventPassRead32(Record + 32);
        Reward->SpecialReward = EventPassRead32(Record + 36);
        if (!EventPassSeasonExists(Reward->EventPassId) || Reward->Grade == 0 || Reward->Track > 1) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: invalid reward record %u (pass=%u grade=%u track=%u)",
                (unsigned)Index, (unsigned)Reward->EventPassId, (unsigned)Reward->Grade, (unsigned)Reward->Track);
            return false;
        }
    }
    kRewardCount = RewardCount;

    if (Pos != (UInt32)Length) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS disabled: trailing bytes pos=%u length=%d", Pos, Length);
        return false;
    }
    return true;
}

static UInt32 EventPassFindSeasonIndex(UInt32 EventPassId) {
    for (UInt32 Index = 0; Index < kSeasonCount; Index++) {
        if (kSeasons[Index].EventPassId == EventPassId) return Index;
    }
    return kSeasonCount;
}

Void EventPassLoad(ServerContextRef Server) {
    EventPassFree();
    if (!Server || !Server->Config->EventPass.Enabled) return;

    Char Path[MAX_PATH] = { 0 };
    if (Server->Config->EventPass.DataPath[0]) snprintf(Path, sizeof(Path), "%s", Server->Config->EventPass.DataPath);
    else PathCombine(Server->Config->WorldSvr.ServerDataPath, "event_pass.xml", Path);

    Int32 Length = 0;
    UInt8* Data = EventPassBuildFromXml(Path, &Length);
    if (!Data) return;
    if (!EventPassParseBlob(Data, Length)) {
        free(Data);
        EventPassFree();
        return;
    }

    kEventPassBlob = Data;
    kEventPassBlobLength = (UInt32)Length;
    kShiftBackSeconds = Server->Config->EventPass.ShiftBackSeconds;
    kActivateAll = Server->Config->EventPass.ActivateAllSeasons;
    kEmptyTable = Server->Config->EventPass.EmptyTable;
    kAutoShift = false;
    kAnchorSeasonIndex = 0;
    if (Server->Config->EventPass.AutoShift) {
        UInt32 Anchor = EventPassFindSeasonIndex(Server->Config->EventPass.AnchorEventPassId);
        if (Anchor >= kSeasonCount || kSeasons[Anchor].Times[0] == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift disabled: anchor season %u not found in %s",
                (unsigned)Server->Config->EventPass.AnchorEventPassId, Path);
        } else {
            kAutoShift = true;
            kAnchorSeasonIndex = Anchor;
        }
    }
    kEventPassEnabled = true;
    EventPassUpdateMissionSeasons();
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS enabled: bytes=%u seasons=%u settings=%u missions=%u grades=%u rewards=%u autoshift=%d activateall=%d anchor=%u back=%llu emptytable=%d",
        (unsigned)kEventPassBlobLength, (unsigned)kSeasonCount, (unsigned)kSettingCount, (unsigned)kMissionCount,
        (unsigned)kGradeCount, (unsigned)kRewardCount, kAutoShift ? 1 : 0, kActivateAll ? 1 : 0,
        (unsigned)Server->Config->EventPass.AnchorEventPassId,
        (unsigned long long)kShiftBackSeconds, kEmptyTable ? 1 : 0);
}

Bool EventPassEnabled(Void) {
    return kEventPassEnabled;
}

const EventPassSeason* EventPassFindSeason(UInt32 EventPassId) {
    UInt32 Index = EventPassFindSeasonIndex(EventPassId);
    return Index < kSeasonCount ? &kSeasons[Index] : NULL;
}

/* Uma linha por (pass, nivel, faixa); devolve a primeira encontrada */
const EventPassReward* EventPassFindReward(UInt32 EventPassId, UInt32 Grade, UInt32 Track) {
    for (UInt32 Index = 0; Index < kRewardCount; Index++) {
        const EventPassReward* Reward = &kRewards[Index];
        if (Reward->EventPassId == EventPassId && Reward->Grade == Grade && Reward->Track == Track) return Reward;
    }
    return NULL;
}

/* Grupo diario/semanal -> temporada conforme as configuracoes de missao do proprio 2999 */
Bool EventPassPassForGroup(UInt32 MissionGroup, UInt32* EventPassId) {
    for (UInt32 Index = 0; Index < kSettingCount; Index++) {
        const EventPassSetting* Setting = &kSettings[Index];
        if (Setting->DailyGroup == MissionGroup || Setting->WeeklyGroup == MissionGroup) {
            if (EventPassId) *EventPassId = Setting->EventPassId;
            return true;
        }
    }
    return false;
}

/* Missoes diarias e limite de compra de pontos: reiniciam todo dia as 13:00 UTC (10:00 de Brasilia). Missoes semanais:
 * quarta-feira no mesmo horario. */
#define EVENT_PASS_DAY_SECONDS          86400ULL
#define EVENT_PASS_WEEK_SECONDS         (7ULL * EVENT_PASS_DAY_SECONDS)
#define EVENT_PASS_RESET_OFFSET_SECONDS 46800ULL

static UInt64 EventPassLastPurchaseReset(Void) {
    time_t Now = time(NULL);
    if (Now < (time_t)EVENT_PASS_RESET_OFFSET_SECONDS) return 0;
    UInt64 Elapsed = (UInt64)Now - EVENT_PASS_RESET_OFFSET_SECONDS;
    return Elapsed - Elapsed % EVENT_PASS_DAY_SECONDS + EVENT_PASS_RESET_OFFSET_SECONDS;
}

static UInt64 EventPassNextPurchaseReset(Void) {
    return EventPassLastPurchaseReset() + EVENT_PASS_DAY_SECONDS;
}

/* 01/01/1970 foi quinta-feira: a quarta anterior a um dia fica (dia + 1) % 7 dias atras */
static UInt64 EventPassLastWeeklyReset(Void) {
    UInt64 Daily = EventPassLastPurchaseReset();
    if (Daily < EVENT_PASS_WEEK_SECONDS) return 0;
    return Daily - (Daily / EVENT_PASS_DAY_SECONDS + 1) % 7 * EVENT_PASS_DAY_SECONDS;
}

/* AutoShift EP39: desloca todas as temporadas pelo mesmo delta para o anchor (original) cair em agora - ShiftBackSeconds.
 * Com ActivateAllSeasons cada temporada usa o proprio inicio como anchor: todas ficam ativas ao mesmo tempo, com a duracao original.
 * A data original (start_time do event_pass.xml) continua sendo a chave da temporada no banco.
 * Times[2..4] (proximo reinicio diario, semanal e do limite de compra) sao sempre os proximos reinicios reais do servidor. */
static Void EventPassShiftTimes(const EventPassSeason* Season, UInt64 Out[5]) {
    memcpy(Out, Season->Times, sizeof(UInt64) * 5);
    Out[2] = EventPassNextPurchaseReset();
    Out[3] = EventPassLastWeeklyReset() + EVENT_PASS_WEEK_SECONDS;
    Out[4] = Out[2];
    if (!kAutoShift) return;

    time_t NowRaw = time(NULL);
    if (NowRaw <= 0) {
        LogMessage(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: invalid system clock");
        return;
    }
    UInt64 Now = (UInt64)NowRaw;
    UInt64 Target = Now > kShiftBackSeconds ? Now - kShiftBackSeconds : Now;
    UInt64 Anchor = kActivateAll ? Season->Times[0] : kSeasons[kAnchorSeasonIndex].Times[0];
    if (Anchor == 0 || Anchor > EVENT_PASS_MAX_TIME || Target == 0 || Target > EVENT_PASS_MAX_TIME) {
        LogMessage(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: anchor/target out of range");
        return;
    }

    Bool Add = Target >= Anchor;
    UInt64 Magnitude = Add ? Target - Anchor : Anchor - Target;
    UInt64 Shifted[5];
    for (Int32 Index = 0; Index < 5; Index++) {
        UInt64 Raw = Season->Times[Index];
        if (Raw > EVENT_PASS_MAX_TIME) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: season %u time out of range",
                (unsigned)Season->EventPassId);
            return;
        }
        if (Add) {
            if (Raw > EVENT_PASS_MAX_TIME - Magnitude) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: season %u time overflow",
                    (unsigned)Season->EventPassId);
                return;
            }
            Shifted[Index] = Raw + Magnitude;
        } else {
            if (Raw <= Magnitude) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: season %u time underflow",
                    (unsigned)Season->EventPassId);
                return;
            }
            Shifted[Index] = Raw - Magnitude;
        }
        if (Shifted[Index] == 0) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS AutoShift ignored: season %u time zero",
                (unsigned)Season->EventPassId);
            return;
        }
    }
    /* So o inicio e o fim da temporada sao deslocados */
    Out[0] = Shifted[0];
    Out[1] = Shifted[1];
}

Bool EventPassSeasonEnded(const EventPassSeason* Season) {
    UInt64 Times[5];
    EventPassShiftTimes(Season, Times);
    time_t Now = time(NULL);
    return Now > 0 && Times[1] < (UInt64)Now;
}

static Bool EventPassSeasonRunning(const EventPassSeason* Season) {
    UInt64 Times[5];
    EventPassShiftTimes(Season, Times);
    time_t Now = time(NULL);
    return Now > 0 && Times[0] <= (UInt64)Now && (UInt64)Now <= Times[1];
}

#define EVENT_PASS_TABLE_HEADER_SIZE 30

static Int32 EventPassTableWireLength(Void) {
    return kEmptyTable ? EVENT_PASS_TABLE_HEADER_SIZE : (Int32)kEventPassBlobLength;
}

/* Monta o S2C 2999: em EmptyTable envia so o cabecalho de 30 bytes com os 5 contadores zerados
 * (seasons/settings/missions/grades/rewards em +0Ah..+1Ah), que o cliente 684 itera como zero e nao consulta o mapa de
 * temporadas; senao copia a tabela montada do event_pass.xml e troca as 5 datas e o mission_season de cada temporada. */
static PacketRef EventPassBuildTable(Void) {
    if (!kEventPassBlob || kEventPassBlobLength < EVENT_PASS_TABLE_HEADER_SIZE) return NULL;
    if (kEmptyTable) {
        PacketRef Empty = _PacketInit(EVENT_PASS_TABLE_HEADER_SIZE, false);
        UInt8* Out = (UInt8*)Empty;
        memcpy(Out + 6, kEventPassBlob + 6, 4);
        UInt16 Command = EVENT_PASS_OPCODE_REQUEST;
        memcpy(Out + 4, &Command, sizeof(Command));
        return Empty;
    }
    PacketRef Packet = _PacketInit((Int32)kEventPassBlobLength, false);
    UInt8* Out = (UInt8*)Packet;
    memcpy(Out + 6, kEventPassBlob + 6, kEventPassBlobLength - 6);
    UInt16 Command = EVENT_PASS_OPCODE_REQUEST;
    memcpy(Out + 4, &Command, sizeof(Command));
    for (UInt32 Index = 0; Index < kSeasonCount; Index++) {
        UInt64 Shifted[5];
        EventPassShiftTimes(&kSeasons[Index], Shifted);
        UInt32 RecordOffset = 30 + Index * EVENT_PASS_SEASON_WIRE_SIZE;
        memcpy(Out + RecordOffset + 34, Shifted, sizeof(Shifted));
        Out[RecordOffset + 74] = kSeasons[Index].MissionSeason;
    }
    return Packet;
}

/* Cabe no buffer de envio da conexao? (SocketSend desconecta quando nao cabe) */
static Bool EventPassFits(const SocketConnectionRef Connection, Int32 Length) {
    return Connection && Length <= SOCKET_MAX_PACKET_SIZE - Connection->WriteBufferOffset;
}

static Void EventPassSendProgress(ServerContextRef Server, ClientContextRef Client, UInt32 EventPassId,
    UInt32 MissionGroup, UInt32 MissionIndex, UInt32 Progress) {
    S2C_DATA_NFY_EVENT_PASS_PROGRESS* Packet = PacketInit(S2C_DATA_NFY_EVENT_PASS_PROGRESS);
    Packet->Command = S2C_NFY_EVENT_PASS_PROGRESS;
    Packet->EventPassId = EventPassId;
    Packet->MissionGroup = MissionGroup;
    Packet->MissionIndex = MissionIndex;
    Packet->Progress = Progress;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void EventPassSendResume(ServerContextRef Server, ClientContextRef Client, UInt32 EventPassId, const EventPassState* State) {
    S2C_DATA_NFY_EVENT_PASS_RESUME* Packet = PacketInit(S2C_DATA_NFY_EVENT_PASS_RESUME);
    Packet->Command = S2C_NFY_EVENT_PASS_RESUME;
    Packet->EventPassId = EventPassId;
    Packet->Level = State->Level;
    Packet->Point = State->Point;
    Packet->PurchasedPoint = State->PurchasedPoint;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Void EventPassSendPremium(ServerContextRef Server, ClientContextRef Client, UInt32 Result, UInt32 EventPassId) {
    S2C_DATA_NFY_EVENT_PASS_PREMIUM* Packet = PacketInit(S2C_DATA_NFY_EVENT_PASS_PREMIUM);
    Packet->Command = S2C_NFY_EVENT_PASS_PREMIUM;
    Packet->Result = Result;
    Packet->EventPassId = EventPassId;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
}

static Bool EventPassSendTableNow(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventPassEnabled || !kEventPassBlob || !Server || !Server->ClientSocket || !Client || !Client->Connection) return false;
    if (!EventPassFits(Client->Connection, EventPassTableWireLength())) return false;
    PacketRef Packet = EventPassBuildTable();
    if (!Packet) return false;
    SocketSend(Server->ClientSocket, Client->Connection, Packet);
    return true;
}

/* Marca para envio (EventPassUpdate) o 3001 de todas as missoes com progresso */
static Void EventPassNotifyAllProgress(ClientContextRef Client) {
    if (!Client->EventPassMissionsLoaded) return;
    for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
        if (Client->EventPassProgress[Slot]) Client->EventPassNotifyMask |= 1ULL << Slot;
    }
}

/* Estado persistido (3002 e, se premium, 3005 Result=2) de todas as temporadas */
static Void EventPassSendSeasonStates(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventPassEnabled || kEmptyTable || !Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    EventPassNotifyAllProgress(Client); /* a tabela nova zera as missoes no cliente: reenvia os 3001 */
    for (UInt32 Index = 0; Index < kSeasonCount; Index++) {
        const EventPassSeason* Season = &kSeasons[Index];
        EventPassState State;
        if (!EventPassLoadState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS: state not readable at request: character=%d pass=%u season_key=%llu",
                Client->CharacterDatabaseID, (unsigned)Season->EventPassId, (unsigned long long)Season->Times[0]);
            continue;
        }
        if (!EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_RESUME))) {
            LogMessageFormat(LOG_LEVEL_WARNING, "EVENT_PASS: no buffer space for 3002 pass=%u", (unsigned)Season->EventPassId);
            return;
        }
        EventPassSendResume(Server, Client, Season->EventPassId, &State);
        if (State.Premium) {
            if (!EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_PREMIUM))) {
                LogMessageFormat(LOG_LEVEL_WARNING, "EVENT_PASS: no buffer space for 3005 pass=%u", (unsigned)Season->EventPassId);
                return;
            }
            EventPassSendPremium(Server, Client, 2, Season->EventPassId);
        }
    }
}

Void EventPassRequestTable(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventPassEnabled || !Server || !Server->ClientSocket || !Client || !Client->Connection) return;
    if (EventPassSendTableNow(Server, Client)) {
        Client->EventPassTablePending = false;
        EventPassSendSeasonStates(Server, Client);
        return;
    }
    Client->EventPassTablePending = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS table deferred: account=%d character=%d bytes=%d offset=%u",
        Client->Account.AccountID, Client->CharacterDatabaseID, EventPassTableWireLength(),
        (unsigned)Client->Connection->WriteBufferOffset);
}

/* ---------- bloco EventPass da S2C 142 (INITIALIZE) ----------
 * Layout do cliente EP42: apos os registros do NewbieSupport e antes do Armario,
 * kSeasonCount registros de 68 B, N registros de 16 B e M registros de 10 B; os contadores ficam no prefixo fixo em
 * +0x300E/+0x3012/+0x3016 (os tres u32 anteriores ao contador do Armario em +0x301A). Ver EventPass.h. */
#define EVENT_PASS_INIT_SEASON_SIZE          68U
#define EVENT_PASS_INIT_MISSION_SIZE         16U
#define EVENT_PASS_INIT_GRADE_SIZE           10U
#define EVENT_PASS_INIT_SEASON_COUNT_OFFSET  0x300EU
#define EVENT_PASS_INIT_MISSION_COUNT_OFFSET 0x3012U
#define EVENT_PASS_INIT_GRADE_COUNT_OFFSET   0x3016U
#define EVENT_PASS_INIT_COUNTERS_END         0x301AU
#define EVENT_PASS_INIT_MAX_GRADE            EVENT_PASS_GRADE_LIMIT

/* Configuracao de missoes do mission_season atual da temporada (define os grupos diario/semanal ativos) */
static const EventPassSetting* EventPassInitSetting(const EventPassSeason* Season) {
    for (UInt32 Index = 0; Index < kSettingCount; Index++) {
        if (kSettings[Index].EventPassId == Season->EventPassId &&
            kSettings[Index].MissionSeason == Season->MissionSeason) return &kSettings[Index];
    }
    return NULL;
}

UInt32 EventPassPointLimit(const EventPassSeason* Season) {
    const EventPassSetting* Setting = EventPassInitSetting(Season);
    return Setting ? Setting->PointLimit : 0;
}

static const EventPassGrade* EventPassFindGrade(UInt32 EventPassId, UInt32 Grade) {
    for (UInt32 Index = 0; Index < kGradeCount; Index++) {
        if (kGrades[Index].EventPassId == EventPassId && kGrades[Index].Grade == Grade) return &kGrades[Index];
    }
    return NULL;
}

UInt32 EventPassPointsToMaxLevel(UInt32 EventPassId, const EventPassState* State) {
    UInt32 Total = 0;
    const EventPassGrade* Next;
    for (UInt32 Level = State->Level; (Next = EventPassFindGrade(EventPassId, Level + 1)) != NULL; Level++) {
        Total += Next->RequiredPoint;
    }
    return Total > State->Point ? Total - State->Point : 0;
}

/* Point e o resto dentro do nivel atual: cada nivel desconta o custo do proximo, ate acabar os pontos ou os niveis */
Void EventPassAddPoints(UInt32 EventPassId, EventPassState* State, UInt32 Points) {
    State->Point += Points;
    const EventPassGrade* Next;
    while ((Next = EventPassFindGrade(EventPassId, State->Level + 1)) != NULL && State->Point >= Next->RequiredPoint) {
        State->Point -= Next->RequiredPoint;
        State->Level += 1;
    }
}

/* Missoes dos grupos diario/semanal do mission_season atual, sem duplicatas e ordenadas por (grupo, indice) */
static UInt32 EventPassInitCollectMissions(const EventPassSeason* Season, UInt16* Matched, UInt32 MaxMatched) {
    const EventPassSetting* Setting = EventPassInitSetting(Season);
    if (!Setting || !Matched) return 0;
    UInt32 Count = 0;
    for (UInt32 Index = 0; Index < kMissionCount && Count < MaxMatched; Index++) {
        const EventPassMission* Mission = &kMissions[Index];
        if (Mission->Group != Setting->DailyGroup && Mission->Group != Setting->WeeklyGroup) continue;
        Bool Duplicate = false;
        for (UInt32 Other = 0; Other < Count; Other++) {
            const EventPassMission* Seen = &kMissions[Matched[Other]];
            if (Seen->Group == Mission->Group && Seen->Index == Mission->Index) { Duplicate = true; break; }
        }
        if (Duplicate) continue;
        Matched[Count++] = (UInt16)Index;
    }
    for (UInt32 Index = 1; Index < Count; Index++) {
        UInt16 Key = Matched[Index];
        UInt32 Pos = Index;
        while (Pos > 0) {
            const EventPassMission* Prev = &kMissions[Matched[Pos - 1]];
            const EventPassMission* Cur = &kMissions[Key];
            if (Prev->Group < Cur->Group || (Prev->Group == Cur->Group && Prev->Index <= Cur->Index)) break;
            Matched[Pos] = Matched[Pos - 1];
            Pos--;
        }
        Matched[Pos] = Key;
    }
    return Count;
}

/* mission_season desta semana: conta as semanas reais desde o inicio original da temporada e da a volta nos <week> do
 * event_pass.xml. Refaz a lista de missoes ativas. */
static Void EventPassUpdateMissionSeasons(Void) {
    UInt64 Weekly = EventPassLastWeeklyReset();
    kActiveCount = 0;
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        EventPassSeason* Season = &kSeasons[SeasonIndex];
        UInt32 SettingCount = 0;
        for (UInt32 Index = 0; Index < kSettingCount; Index++) {
            if (kSettings[Index].EventPassId == Season->EventPassId) SettingCount += 1;
        }
        if (SettingCount == 0) continue;
        UInt64 Weeks = Weekly > Season->Times[0] ? (Weekly - Season->Times[0]) / EVENT_PASS_WEEK_SECONDS : 0;
        UInt8 MissionSeason = (UInt8)(Weeks % SettingCount + 1);
        for (UInt32 Index = 0; Index < kSettingCount; Index++) {
            if (kSettings[Index].EventPassId == Season->EventPassId && kSettings[Index].MissionSeason == MissionSeason) {
                Season->MissionSeason = MissionSeason;
            }
        }

        const EventPassSetting* Setting = EventPassInitSetting(Season);
        UInt16 Matched[EVENT_PASS_MAX_MISSIONS];
        UInt32 Count = EventPassInitCollectMissions(Season, Matched, EVENT_PASS_MAX_MISSIONS);
        for (UInt32 Position = 0; Position < Count; Position++) {
            if (kActiveCount == EVENT_PASS_MAX_ACTIVE_MISSIONS) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS missions: more than %d active, the rest is ignored",
                    EVENT_PASS_MAX_ACTIVE_MISSIONS);
                break;
            }
            EventPassActiveMission* Active = &kActive[kActiveCount++];
            Active->SeasonIndex = (UInt8)SeasonIndex;
            Active->Mission = &kMissions[Matched[Position]];
            Active->Daily = Active->Mission->Group == Setting->DailyGroup;
        }
        LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS missions: pass=%u mission_season=%u/%u daily_group=%u weekly_group=%u missions=%u point_limit=%u",
            (unsigned)Season->EventPassId, (unsigned)Season->MissionSeason, (unsigned)SettingCount,
            Setting ? (unsigned)Setting->DailyGroup : 0, Setting ? (unsigned)Setting->WeeklyGroup : 0,
            (unsigned)Count, (unsigned)EventPassPointLimit(Season));
    }
}

/* Maior nivel coberto por niveis e recompensas da temporada (inclui o nivel bonus das recompensas) */
UInt32 EventPassMaxGrade(UInt32 EventPassId) {
    UInt32 MaxGrade = 0;
    for (UInt32 Index = 0; Index < kGradeCount; Index++) {
        if (kGrades[Index].EventPassId == EventPassId && kGrades[Index].Grade > MaxGrade) MaxGrade = kGrades[Index].Grade;
    }
    for (UInt32 Index = 0; Index < kRewardCount; Index++) {
        if (kRewards[Index].EventPassId == EventPassId && kRewards[Index].Grade > MaxGrade) MaxGrade = kRewards[Index].Grade;
    }
    return MaxGrade;
}

Bool EventPassGradeUnlocked(UInt32 EventPassId, UInt32 Level, UInt32 Grade) {
    return Grade <= Level || (Grade == Level + 1 && Grade == EventPassMaxGrade(EventPassId));
}

static Bool EventPassLoadMissions(Int32 CharacterID, UInt32 Progress[EVENT_PASS_MAX_ACTIVE_MISSIONS],
    UInt64 UpdatedAt[EVENT_PASS_MAX_ACTIVE_MISSIONS]);

UInt32 EventPassWriteInitialize(Int32 CharacterID, UInt8* Frame, UInt32 Length, UInt32 Capacity) {
    if (!kEventPassEnabled || kEmptyTable || !Frame || Length > Capacity || Capacity > 65535U ||
        Length < EVENT_PASS_INIT_COUNTERS_END) return Length;
    UInt16 WireLength = 0;
    memcpy(&WireLength, Frame + 2, sizeof(WireLength));
    if (WireLength != (UInt16)Length || kSeasonCount == 0 || kSeasonCount > EVENT_PASS_MAX_SEASONS) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE: invalid frame length=%u wire=%u seasons=%u",
            (unsigned)Length, (unsigned)WireLength, (unsigned)kSeasonCount);
        return Length;
    }

    UInt32 GradeCounts[EVENT_PASS_MAX_SEASONS];
    UInt32 MissionRecords = kActiveCount;
    UInt64 GradeRecords = 0;
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        UInt32 MaxGrade = EventPassMaxGrade(kSeasons[SeasonIndex].EventPassId);
        if (MaxGrade > EVENT_PASS_INIT_MAX_GRADE) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE: pass=%u grade=%u exceeds limit %u",
                (unsigned)kSeasons[SeasonIndex].EventPassId, (unsigned)MaxGrade, (unsigned)EVENT_PASS_INIT_MAX_GRADE);
            return Length;
        }
        GradeCounts[SeasonIndex] = MaxGrade;
        GradeRecords += MaxGrade;
    }
    UInt64 TotalBytes = (UInt64)kSeasonCount * EVENT_PASS_INIT_SEASON_SIZE +
        (UInt64)MissionRecords * EVENT_PASS_INIT_MISSION_SIZE +
        GradeRecords * EVENT_PASS_INIT_GRADE_SIZE;
    if (TotalBytes > (UInt64)(65535U - Length) || TotalBytes > (UInt64)(Capacity - Length)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE omitted: frame=%u need=%llu capacity=%u",
            (unsigned)Length, (unsigned long long)TotalBytes, (unsigned)Capacity);
        return Length;
    }

    UInt8* Out = Frame + Length;
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        const EventPassSeason* Season = &kSeasons[SeasonIndex];
        EventPassState State;
        if (!EventPassLoadState(CharacterID, Season->EventPassId, Season->Times[0], &State)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE: state not readable character=%d pass=%u; using zero",
                CharacterID, (unsigned)Season->EventPassId);
            memset(&State, 0, sizeof(State));
        }
        UInt64 Times[5];
        EventPassShiftTimes(Season, Times);
        UInt8* Record = Out;
        memset(Record, 0, EVENT_PASS_INIT_SEASON_SIZE);
        EventPassWrite32(Record + 0, Season->EventPassId);
        EventPassWrite16(Record + 4, (UInt16)(State.Level > 0xFFFFU ? 0xFFFFU : State.Level));
        EventPassWrite16(Record + 8, (UInt16)(State.Point > 0xFFFFU ? 0xFFFFU : State.Point));
        EventPassWrite32(Record + 12, State.Premium ? 1U : 0U);
        memcpy(Record + 16, Times, sizeof(Times));
        Out += EVENT_PASS_INIT_SEASON_SIZE;
    }

    UInt32 Progress[EVENT_PASS_MAX_ACTIVE_MISSIONS];
    UInt64 UpdatedAt[EVENT_PASS_MAX_ACTIVE_MISSIONS];
    if (!EventPassLoadMissions(CharacterID, Progress, UpdatedAt)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE: missions not readable character=%d; sent as zero", CharacterID);
        memset(Progress, 0, sizeof(Progress));
    }
    for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
        UInt8* Record = Out;
        EventPassWrite32(Record + 0, kSeasons[kActive[Slot].SeasonIndex].EventPassId);
        EventPassWrite32(Record + 4, kActive[Slot].Mission->Group);
        EventPassWrite32(Record + 8, kActive[Slot].Mission->Index);
        EventPassWrite32(Record + 12, Progress[Slot]);
        Out += EVENT_PASS_INIT_MISSION_SIZE;
    }

    /* +8/+9 = recompensa gratis/premium ja resgatada (receptor EP42 0x1401867BC) */
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        const EventPassSeason* Season = &kSeasons[SeasonIndex];
        UInt8 Claims[EVENT_PASS_GRADE_LIMIT + 1];
        if (!EventPassLoadClaims(CharacterID, Season->EventPassId, Season->Times[0], Claims)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS INITIALIZE: claims not readable character=%d pass=%u; sent as unclaimed",
                CharacterID, (unsigned)Season->EventPassId);
        }
        for (UInt32 Grade = 1; Grade <= GradeCounts[SeasonIndex]; Grade++) {
            UInt8* Record = Out;
            memset(Record, 0, EVENT_PASS_INIT_GRADE_SIZE);
            EventPassWrite32(Record + 0, Season->EventPassId);
            EventPassWrite16(Record + 4, (UInt16)Grade);
            Record[8] = (Claims[Grade] & 1U) ? 1 : 0;
            Record[9] = (Claims[Grade] & 2U) ? 1 : 0;
            Out += EVENT_PASS_INIT_GRADE_SIZE;
        }
    }

    EventPassWrite32(Frame + EVENT_PASS_INIT_SEASON_COUNT_OFFSET, kSeasonCount);
    EventPassWrite32(Frame + EVENT_PASS_INIT_MISSION_COUNT_OFFSET, MissionRecords);
    EventPassWrite32(Frame + EVENT_PASS_INIT_GRADE_COUNT_OFFSET, (UInt32)GradeRecords);
    UInt32 NewLength = Length + (UInt32)TotalBytes;
    ((PacketRef)Frame)->Length = (UInt16)NewLength;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS INITIALIZE: character=%d frame=%u seasons=%u missions=%u grades=%u bytes=%llu",
        CharacterID, (unsigned)NewLength, (unsigned)kSeasonCount, (unsigned)MissionRecords,
        (unsigned)GradeRecords, (unsigned long long)TotalBytes);
    return NewLength;
}

/* ---------- estado no PostgreSQL (migracao 0081) ---------- */
#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* EventPassDatabase(Void) {
    static PGconn* DB;
    if (DB && PQstatus(DB) != CONNECTION_OK) { PQfinish(DB); DB = NULL; }
    if (!DB) DB = ServerOptionsConnectDatabase("cabal-event-pass");
    return DB && PQstatus(DB) == CONNECTION_OK ? DB : NULL;
}

static Bool EventPassParseLong(const Char* Text, Int64 Min, Int64 Max, Int64* Out) {
    if (!Text || !*Text) return false;
    Char* End = NULL;
    long long Value = strtoll(Text, &End, 10);
    if (End == Text || *End != '\0' || Value < Min || Value > Max) return false;
    *Out = (Int64)Value;
    return true;
}
#endif

Bool EventPassLoadState(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, EventPassState* State) {
    if (!State) return false;
    memset(State, 0, sizeof(*State));
    if (CharacterID <= 0 || SeasonKey == 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    Char CharacterText[16], PassText[16], KeyText[32];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    const Char* Values[] = { CharacterText, PassText, KeyText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT level, point, purchased_point, premium, updated_at FROM event_pass_state "
        "WHERE character_id = $1::int AND event_pass_id = $2::int AND season_key = $3::bigint",
        3, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
        if (Rows) PQclear(Rows);
        return false;
    }
    Bool Ok = true;
    if (PQntuples(Rows) == 1) {
        Int64 Level = 0, Point = 0, PurchasedPoint = 0, UpdatedAt = 0;
        if (!EventPassParseLong(PQgetvalue(Rows, 0, 0), 0, 0xFFFF, &Level) ||
            !EventPassParseLong(PQgetvalue(Rows, 0, 1), 0, 0xFFFF, &Point) ||
            !EventPassParseLong(PQgetvalue(Rows, 0, 2), 0, 0xFFFF, &PurchasedPoint) ||
            !EventPassParseLong(PQgetvalue(Rows, 0, 4), 0, 0x7FFFFFFFFFFFFFFFLL, &UpdatedAt)) {
            Ok = false;
        } else {
            const Char* PremiumText = PQgetvalue(Rows, 0, 3);
            State->Level = (UInt32)Level;
            State->Point = (UInt32)Point;
            /* Toda gravacao parte deste estado, entao uma linha anterior ao reinicio so tem compras do periodo passado */
            State->PurchasedPoint = (UInt64)UpdatedAt < EventPassLastPurchaseReset() ? 0 : (UInt32)PurchasedPoint;
            State->Premium = PremiumText && (PremiumText[0] == 't' || PremiumText[0] == '1');
        }
    }
    PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

Bool EventPassSaveState(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, const EventPassState* State) {
    if (!State || CharacterID <= 0 || SeasonKey == 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    Char CharacterText[16], PassText[16], KeyText[32], LevelText[16], PointText[16], PurchasedText[16];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    snprintf(LevelText, sizeof(LevelText), "%u", (unsigned)(State->Level & 0xFFFF));
    snprintf(PointText, sizeof(PointText), "%u", (unsigned)(State->Point & 0xFFFF));
    snprintf(PurchasedText, sizeof(PurchasedText), "%u", (unsigned)(State->PurchasedPoint & 0xFFFF));
    const Char* PremiumText = State->Premium ? "true" : "false";
    const Char* Values[] = { CharacterText, PassText, KeyText, LevelText, PointText, PurchasedText, PremiumText };
    PGresult* Rows = PQexecParams(DB,
        "INSERT INTO event_pass_state (character_id, event_pass_id, season_key, level, point, purchased_point, premium, updated_at) "
        "VALUES ($1::int, $2::int, $3::bigint, $4::int, $5::int, $6::int, $7::boolean, "
        "floor(extract(epoch FROM statement_timestamp()))::bigint) "
        "ON CONFLICT (character_id, event_pass_id, season_key) DO UPDATE SET "
        "level = EXCLUDED.level, point = EXCLUDED.point, purchased_point = EXCLUDED.purchased_point, "
        "premium = EXCLUDED.premium, updated_at = EXCLUDED.updated_at",
        7, NULL, Values, NULL, NULL, 0);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_COMMAND_OK;
    if (Rows) PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

/* Progresso salvo das missoes ativas, por posicao do kActive. Linha gravada antes do ultimo reinicio do grupo (diario ou
 * semanal) vale zero, mas UpdatedAt volta mesmo assim (a missao de login usa para contar um dia so uma vez). */
static Bool EventPassLoadMissions(Int32 CharacterID, UInt32 Progress[EVENT_PASS_MAX_ACTIVE_MISSIONS],
    UInt64 UpdatedAt[EVENT_PASS_MAX_ACTIVE_MISSIONS]) {
    memset(Progress, 0, sizeof(UInt32) * EVENT_PASS_MAX_ACTIVE_MISSIONS);
    memset(UpdatedAt, 0, sizeof(UInt64) * EVENT_PASS_MAX_ACTIVE_MISSIONS);
    if (CharacterID <= 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    UInt64 LastDaily = EventPassLastPurchaseReset(), LastWeekly = EventPassLastWeeklyReset();
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        const EventPassSeason* Season = &kSeasons[SeasonIndex];
        PGconn* DB = EventPassDatabase();
        if (!DB) return false;
        Char CharacterText[16], PassText[16], KeyText[32];
        snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
        snprintf(PassText, sizeof(PassText), "%u", (unsigned)Season->EventPassId);
        snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)Season->Times[0]);
        const Char* Values[] = { CharacterText, PassText, KeyText };
        PGresult* Rows = PQexecParams(DB,
            "SELECT mission_group, mission_index, progress, updated_at FROM event_pass_mission "
            "WHERE character_id = $1::int AND event_pass_id = $2::int AND season_key = $3::bigint",
            3, NULL, Values, NULL, NULL, 0);
        if (!Rows || PQresultStatus(Rows) != PGRES_TUPLES_OK) {
            if (Rows) PQclear(Rows);
            return false;
        }
        for (Int32 Row = 0; Row < PQntuples(Rows); Row++) {
            Int64 Group = 0, Index = 0, Saved = 0, Updated = 0;
            if (!EventPassParseLong(PQgetvalue(Rows, Row, 0), 1, 0xFFFFFFFFLL, &Group) ||
                !EventPassParseLong(PQgetvalue(Rows, Row, 1), 1, 0xFFFFFFFFLL, &Index) ||
                !EventPassParseLong(PQgetvalue(Rows, Row, 2), 0, 0xFFFFFFFFLL, &Saved) ||
                !EventPassParseLong(PQgetvalue(Rows, Row, 3), 0, 0x7FFFFFFFFFFFFFFFLL, &Updated)) continue;
            for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
                const EventPassActiveMission* Active = &kActive[Slot];
                if (Active->SeasonIndex != SeasonIndex || Active->Mission->Group != (UInt32)Group ||
                    Active->Mission->Index != (UInt32)Index) continue;
                UpdatedAt[Slot] = (UInt64)Updated;
                if ((UInt64)Updated >= (Active->Daily ? LastDaily : LastWeekly)) Progress[Slot] = (UInt32)Saved;
                break;
            }
        }
        PQclear(Rows);
    }
    return true;
#else
    return false;
#endif
}

Bool EventPassSaveMissionProgress(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey,
    UInt32 MissionGroup, UInt32 MissionIndex, UInt32 Progress) {
    if (CharacterID <= 0 || SeasonKey == 0 || MissionGroup == 0 || MissionIndex == 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    Char CharacterText[16], PassText[16], KeyText[32], GroupText[16], IndexText[16], ProgressText[16];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    snprintf(GroupText, sizeof(GroupText), "%u", (unsigned)MissionGroup);
    snprintf(IndexText, sizeof(IndexText), "%u", (unsigned)MissionIndex);
    PGresult* Rows = NULL;
    if (Progress == 0) {
        const Char* Values[] = { CharacterText, PassText, KeyText, GroupText, IndexText };
        Rows = PQexecParams(DB,
            "DELETE FROM event_pass_mission WHERE character_id = $1::int AND event_pass_id = $2::int "
            "AND season_key = $3::bigint AND mission_group = $4::int AND mission_index = $5::int",
            5, NULL, Values, NULL, NULL, 0);
    } else {
        snprintf(ProgressText, sizeof(ProgressText), "%u", (unsigned)Progress);
        const Char* Values[] = { CharacterText, PassText, KeyText, GroupText, IndexText, ProgressText };
        Rows = PQexecParams(DB,
            "INSERT INTO event_pass_mission (character_id, event_pass_id, season_key, mission_group, mission_index, progress, updated_at) "
            "VALUES ($1::int, $2::int, $3::bigint, $4::int, $5::int, $6::bigint, "
            "floor(extract(epoch FROM statement_timestamp()))::bigint) "
            "ON CONFLICT (character_id, event_pass_id, season_key, mission_group, mission_index) DO UPDATE SET "
            "progress = EXCLUDED.progress, updated_at = EXCLUDED.updated_at",
            6, NULL, Values, NULL, NULL, 0);
    }
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_COMMAND_OK;
    if (Rows) PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

Int32 EventPassAcquireClaim(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt32 Grade, UInt32 Track) {
    if (CharacterID <= 0 || SeasonKey == 0) return -1;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return -1;
    Char CharacterText[16], PassText[16], KeyText[32], GradeText[16], TrackText[8];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    snprintf(GradeText, sizeof(GradeText), "%u", (unsigned)Grade);
    snprintf(TrackText, sizeof(TrackText), "%u", (unsigned)Track);
    const Char* Values[] = { CharacterText, PassText, KeyText, GradeText, TrackText };
    PGresult* Rows = PQexecParams(DB,
        "INSERT INTO event_pass_claim (character_id, event_pass_id, season_key, grade, track) "
        "VALUES ($1::int, $2::int, $3::bigint, $4::int, $5::int) "
        "ON CONFLICT (character_id, event_pass_id, season_key, grade, track) DO NOTHING RETURNING 1",
        5, NULL, Values, NULL, NULL, 0);
    if (!Rows) return -1;
    Int32 Result = -1;
    if (PQresultStatus(Rows) == PGRES_TUPLES_OK) {
        Result = PQntuples(Rows) == 1 ? 1 : 0;
    }
    PQclear(Rows);
    return Result;
#else
    return -1;
#endif
}

Void EventPassRollbackClaim(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt32 Grade, UInt32 Track) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return;
    Char CharacterText[16], PassText[16], KeyText[32], GradeText[16], TrackText[8];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    snprintf(GradeText, sizeof(GradeText), "%u", (unsigned)Grade);
    snprintf(TrackText, sizeof(TrackText), "%u", (unsigned)Track);
    const Char* Values[] = { CharacterText, PassText, KeyText, GradeText, TrackText };
    PGresult* Rows = PQexecParams(DB,
        "DELETE FROM event_pass_claim WHERE character_id = $1::int AND event_pass_id = $2::int "
        "AND season_key = $3::bigint AND grade = $4::int AND track = $5::int",
        5, NULL, Values, NULL, NULL, 0);
    if (!Rows || PQresultStatus(Rows) != PGRES_COMMAND_OK) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS: claim rollback failed character=%d pass=%u grade=%u track=%u",
            CharacterID, (unsigned)EventPassId, (unsigned)Grade, (unsigned)Track);
    }
    if (Rows) PQclear(Rows);
#else
    (Void)CharacterID; (Void)EventPassId; (Void)SeasonKey; (Void)Grade; (Void)Track;
#endif
}

Bool EventPassLoadClaims(Int32 CharacterID, UInt32 EventPassId, UInt64 SeasonKey, UInt8 Claims[EVENT_PASS_GRADE_LIMIT + 1]) {
    memset(Claims, 0, EVENT_PASS_GRADE_LIMIT + 1);
    if (CharacterID <= 0 || SeasonKey == 0) return false;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    Char CharacterText[16], PassText[16], KeyText[32];
    snprintf(CharacterText, sizeof(CharacterText), "%d", CharacterID);
    snprintf(PassText, sizeof(PassText), "%u", (unsigned)EventPassId);
    snprintf(KeyText, sizeof(KeyText), "%llu", (unsigned long long)SeasonKey);
    const Char* Values[] = { CharacterText, PassText, KeyText };
    PGresult* Rows = PQexecParams(DB,
        "SELECT grade, track FROM event_pass_claim "
        "WHERE character_id = $1::int AND event_pass_id = $2::int AND season_key = $3::bigint",
        3, NULL, Values, NULL, NULL, 0);
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK;
    for (Int32 Row = 0; Ok && Row < PQntuples(Rows); Row++) {
        Int64 Grade = 0, Track = 0;
        if (EventPassParseLong(PQgetvalue(Rows, Row, 0), 1, EVENT_PASS_GRADE_LIMIT, &Grade) &&
            EventPassParseLong(PQgetvalue(Rows, Row, 1), 0, 1, &Track)) {
            Claims[Grade] |= (UInt8)(1U << Track);
        }
    }
    if (Rows) PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

UInt32 EventPassActiveEffect(Int32 CharacterID, UInt32* EventPassId) {
    if (EventPassId) *EventPassId = 0;
    if (!kEventPassEnabled || kEmptyTable) return 0;
    for (UInt32 SeasonIndex = 0; SeasonIndex < kSeasonCount; SeasonIndex++) {
        const EventPassSeason* Season = &kSeasons[SeasonIndex];
        Bool HasSpecial = false;
        for (UInt32 Index = 0; Index < kRewardCount && !HasSpecial; Index++) {
            HasSpecial = kRewards[Index].EventPassId == Season->EventPassId && kRewards[Index].SpecialReward != 0;
        }
        if (!HasSpecial || EventPassSeasonEnded(Season)) continue;

        UInt8 Claims[EVENT_PASS_GRADE_LIMIT + 1];
        if (!EventPassLoadClaims(CharacterID, Season->EventPassId, Season->Times[0], Claims)) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS effect: claims not readable character=%d pass=%u",
                CharacterID, (unsigned)Season->EventPassId);
            continue;
        }
        UInt32 BestGrade = 0, Effect = 0;
        for (UInt32 Index = 0; Index < kRewardCount; Index++) {
            const EventPassReward* Reward = &kRewards[Index];
            if (Reward->EventPassId != Season->EventPassId || Reward->SpecialReward == 0) continue;
            if (Reward->Grade > EVENT_PASS_GRADE_LIMIT || !(Claims[Reward->Grade] & (1U << Reward->Track))) continue;
            if (Reward->Grade > BestGrade) {
                BestGrade = Reward->Grade;
                Effect = Reward->SpecialReward;
            }
        }
        if (Effect) {
            if (EventPassId) *EventPassId = Season->EventPassId;
            return Effect;
        }
    }
    return 0;
}

Bool EventPassBeginClaims(Void) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    PGresult* Rows = PQexec(DB, "BEGIN");
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_COMMAND_OK;
    if (Rows) PQclear(Rows);
    return Ok;
#else
    return false;
#endif
}

Bool EventPassEndClaims(Bool Commit) {
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = EventPassDatabase();
    if (!DB) return false;
    PGresult* Rows = PQexec(DB, Commit ? "COMMIT" : "ROLLBACK");
    /* COMMIT de uma transacao com erro volta como sucesso, mas com o comando "ROLLBACK" */
    Bool Ok = Rows && PQresultStatus(Rows) == PGRES_COMMAND_OK &&
        (!Commit || strcmp(PQcmdStatus(Rows), "COMMIT") == 0);
    if (Rows) PQclear(Rows);
    return Ok;
#else
    (Void)Commit;
    return false;
#endif
}

/* ---------- contagem das missoes ---------- */
#define EVENT_PASS_MISSIONS_FLUSH_MS 5000
#define EVENT_PASS_MISSIONS_RETRY_MS 30000

static Void EventPassAddProgress(ClientContextRef Client, UInt32 Slot, UInt64 Amount) {
    UInt32 Target = kActive[Slot].Mission->Target;
    UInt32 Progress = Client->EventPassProgress[Slot];
    if (Amount == 0 || Progress >= Target || !EventPassSeasonRunning(&kSeasons[kActive[Slot].SeasonIndex])) return;
    Client->EventPassProgress[Slot] = Amount >= Target - Progress ? Target : Progress + (UInt32)Amount;
    UInt64 Bit = 1ULL << Slot;
    Client->EventPassNotifyMask |= Bit;
    if (Client->EventPassProgress[Slot] == Target) {
        /* O valor completo so vai para o banco junto com os pontos (EventPassPayMission) */
        Client->EventPassCompleteMask |= Bit;
        Client->EventPassDirtyMask &= ~Bit;
    } else {
        Client->EventPassDirtyMask |= Bit;
    }
}

/* Tipos com lista guardam os pares ID/opcao a partir de Fields[4] (Param = quantos) e a meta em Fields[24]; ID 0 = qualquer um.
 * No cupom (56) os dois campos trazem a quantidade, entao nao ha ID. */
static Bool EventPassMissionMatches(const EventPassMission* Mission, UInt32 Type, UInt32 ID) {
    if (Mission->Type != Type) return false;
    if (Mission->Fields[24] == 0xFFFFFFFFU || Type == EVENT_PASS_MISSION_COUPON) return true;
    UInt32 Count = MIN(MAX(Mission->Param, 1U), 10U);
    for (UInt32 Index = 0; Index < Count; Index++) {
        UInt32 Wanted = Mission->Fields[4 + Index * 2];
        if (Wanted == ID || (Index == 0 && Wanted == 0)) return true;
    }
    return false;
}

Void EventPassCountMission(ServerContextRef Server, ClientContextRef Client, UInt32 Type, UInt32 ID, UInt64 Amount) {
    (Void)Server;
    if (!kEventPassEnabled || !Client || !Client->EventPassMissionsLoaded) return;
    for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
        if (EventPassMissionMatches(kActive[Slot].Mission, Type, ID)) EventPassAddProgress(Client, Slot, Amount);
    }
}

static Bool EventPassReadResources(ServerContextRef Server, ClientContextRef Client, Int64 Values[5]) {
    if (!Server->Runtime || Client->CharacterEntity.Serial < 1) return false;
    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
    if (!Character) return false;
    Values[0] = (Int64)Character->Info.Ability.Point;
    Values[1] = (Int64)Character->Info.Resource.DP;
    Values[2] = (Int64)Character->Info.Honor.Exp;
    Values[3] = (Int64)Character->Info.Honor.Point;
    Values[4] = (Int64)Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level;
    return true;
}

/* AP, DP, WEXP, honra e nivel mudam em muitos lugares (combate, calabouco, loja, itens): conta pela diferenca desde a ultima volta */
static Void EventPassCountResources(ServerContextRef Server, ClientContextRef Client, Bool Baseline) {
    static const UInt32 GainTypes[5] = { EVENT_PASS_MISSION_GAIN_AP, EVENT_PASS_MISSION_GAIN_DP, EVENT_PASS_MISSION_GAIN_WEXP,
        EVENT_PASS_MISSION_HONOR_POINT, EVENT_PASS_MISSION_LEVEL_UP };
    static const UInt32 UseTypes[5] = { EVENT_PASS_MISSION_USE_AP, EVENT_PASS_MISSION_USE_DP, EVENT_PASS_MISSION_USE_WEXP, 0, 0 };
    Int64 Values[5];
    if (!EventPassReadResources(Server, Client, Values)) return;
    Int64 Last[5] = { Client->EventPassResources.AP, Client->EventPassResources.DP, Client->EventPassResources.WarExp,
        Client->EventPassResources.HonorPoint, Client->EventPassResources.Level };
    for (Int32 Index = 0; !Baseline && Index < 5; Index++) {
        Int64 Change = Values[Index] - Last[Index];
        if (Change > 0) EventPassCountMission(Server, Client, GainTypes[Index], 0, (UInt64)Change);
        else if (Change < 0 && UseTypes[Index]) EventPassCountMission(Server, Client, UseTypes[Index], 0, (UInt64)-Change);
    }
    Client->EventPassResources.AP = Values[0];
    Client->EventPassResources.DP = Values[1];
    Client->EventPassResources.WarExp = Values[2];
    Client->EventPassResources.HonorPoint = Values[3];
    Client->EventPassResources.Level = Values[4];
}

static Void EventPassClearMissions(ClientContextRef Client) {
    Client->EventPassMissionsLoaded = false;
    memset(Client->EventPassProgress, 0, sizeof(Client->EventPassProgress));
    Client->EventPassDirtyMask = 0;
    Client->EventPassNotifyMask = 0;
    Client->EventPassCompleteMask = 0;
}

/* Le o progresso salvo e conta o login do dia (tipo 9): so quando a linha da missao ainda nao foi gravada neste dia */
static Bool EventPassStartMissions(ServerContextRef Server, ClientContextRef Client) {
    EventPassClearMissions(Client);
    UInt64 UpdatedAt[EVENT_PASS_MAX_ACTIVE_MISSIONS];
    if (!EventPassLoadMissions(Client->CharacterDatabaseID, Client->EventPassProgress, UpdatedAt)) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS missions: progress not readable character=%d", Client->CharacterDatabaseID);
        EventPassClearMissions(Client);
        return false;
    }
    Client->EventPassMissionsLoaded = true;
    EventPassCountResources(Server, Client, true);
    UInt64 LastDaily = EventPassLastPurchaseReset();
    for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
        if (kActive[Slot].Mission->Type == EVENT_PASS_MISSION_LOGIN && UpdatedAt[Slot] < LastDaily) EventPassAddProgress(Client, Slot, 1);
    }
    return true;
}

/* Missao completa: grava o progresso e os pontos juntos (ou nada), para a missao pagar uma unica vez */
static Bool EventPassPayMission(ServerContextRef Server, ClientContextRef Client, UInt32 Slot, Bool Send) {
    const EventPassSeason* Season = &kSeasons[kActive[Slot].SeasonIndex];
    const EventPassMission* Mission = kActive[Slot].Mission;
    EventPassState State = { 0 };
    if (!EventPassBeginClaims()) return false;
    Bool Ok = EventPassSaveMissionProgress(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0],
        Mission->Group, Mission->Index, Mission->Target) &&
        EventPassLoadState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State);
    UInt32 Points = 0;
    if (Ok) {
        /* No ultimo nivel nao ha mais o que subir: a missao completa sem somar pontos */
        UInt32 Room = EventPassPointsToMaxLevel(Season->EventPassId, &State);
        Points = Mission->Points > 0 ? MIN((UInt32)Mission->Points, Room) : 0;
        if (Points) {
            EventPassAddPoints(Season->EventPassId, &State, Points);
            Ok = EventPassSaveState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State);
        }
    }
    if (!EventPassEndClaims(Ok) || !Ok) {
        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS mission not saved, will retry: character=%d pass=%u group=%u index=%u",
            Client->CharacterDatabaseID, (unsigned)Season->EventPassId, (unsigned)Mission->Group, (unsigned)Mission->Index);
        return false;
    }
    Client->EventPassCompleteMask &= ~(1ULL << Slot);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS mission complete: character=%d pass=%u group=%u index=%u type=%u points=%u level=%u point=%u",
        Client->CharacterDatabaseID, (unsigned)Season->EventPassId, (unsigned)Mission->Group, (unsigned)Mission->Index,
        (unsigned)Mission->Type, (unsigned)Points, (unsigned)State.Level, (unsigned)State.Point);
    if (Send) EventPassSendResume(Server, Client, Season->EventPassId, &State);
    return true;
}

static Void EventPassFlushMissions(ClientContextRef Client) {
    for (UInt32 Slot = 0; Slot < kActiveCount && Client->EventPassDirtyMask; Slot++) {
        UInt64 Bit = 1ULL << Slot;
        if (!(Client->EventPassDirtyMask & Bit)) continue;
        const EventPassSeason* Season = &kSeasons[kActive[Slot].SeasonIndex];
        const EventPassMission* Mission = kActive[Slot].Mission;
        if (!EventPassSaveMissionProgress(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0],
                Mission->Group, Mission->Index, Client->EventPassProgress[Slot])) {
            LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS progress not saved: character=%d pass=%u group=%u index=%u progress=%u",
                Client->CharacterDatabaseID, (unsigned)Season->EventPassId, (unsigned)Mission->Group, (unsigned)Mission->Index,
                (unsigned)Client->EventPassProgress[Slot]);
            return; /* banco fora: tenta tudo de novo na proxima gravacao */
        }
        Client->EventPassDirtyMask &= ~Bit;
    }
}

/* Uma volta do EventPassUpdate para um personagem que ja recebeu os pacotes do login */
static Void EventPassUpdateMissions(ServerContextRef Server, ClientContextRef Client, Timestamp Now) {
    if (kEmptyTable || Client->CharacterDatabaseID <= 0 || Client->CharacterEntity.Serial < 1) return;
    Bool Periodic = Now >= Client->EventPassMissionsTimestamp;
    if (Periodic) Client->EventPassMissionsTimestamp = Now + EVENT_PASS_MISSIONS_FLUSH_MS;
    if (!Client->EventPassMissionsLoaded) {
        if (Periodic && !EventPassStartMissions(Server, Client)) {
            Client->EventPassMissionsTimestamp = Now + EVENT_PASS_MISSIONS_RETRY_MS;
        }
        return;
    }
    EventPassCountResources(Server, Client, false);

    for (UInt32 Slot = 0; Slot < kActiveCount && (Client->EventPassNotifyMask | Client->EventPassCompleteMask); Slot++) {
        UInt64 Bit = 1ULL << Slot;
        if (Client->EventPassNotifyMask & Bit) {
            if (!EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_PROGRESS))) return;
            EventPassSendProgress(Server, Client, kSeasons[kActive[Slot].SeasonIndex].EventPassId,
                kActive[Slot].Mission->Group, kActive[Slot].Mission->Index, Client->EventPassProgress[Slot]);
            Client->EventPassNotifyMask &= ~Bit;
            /* Primeira tentativa logo depois do aviso; se o banco falhar, repete junto com a gravacao periodica */
            if ((Client->EventPassCompleteMask & Bit) && EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_RESUME))) {
                EventPassPayMission(Server, Client, Slot, true);
            }
        } else if (Periodic && (Client->EventPassCompleteMask & Bit) &&
                   EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_RESUME))) {
            if (!EventPassPayMission(Server, Client, Slot, true)) return;
        }
    }
    if (Periodic) EventPassFlushMissions(Client);
}

Void EventPassOnCharacterLeave(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventPassEnabled || !Server || !Client) return;
    if (Client->EventPassMissionsLoaded) {
        EventPassCountResources(Server, Client, false);
        for (UInt32 Slot = 0; Slot < kActiveCount && Client->EventPassCompleteMask; Slot++) {
            if ((Client->EventPassCompleteMask & (1ULL << Slot)) && !EventPassPayMission(Server, Client, Slot, false)) break;
        }
        EventPassFlushMissions(Client);
    }
    EventPassClearMissions(Client);
}

/* ---------- login e envio escalonado ---------- */
Void EventPassOnCharacterLogin(ServerContextRef Server, ClientContextRef Client) {
    if (!kEventPassEnabled || !Client) return;
    Client->EventPassSendTimestamp = 0;
    Client->EventPassLoginStage = 3;
    Client->EventPassSeasonIndex = 0;
    Client->EventPassSeasonSubStep = 0;
    Client->EventPassTablePending = false;
    EventPassClearMissions(Client);
    if (kEmptyTable) return; /* S2C 2999 vazio responde so ao C2S 2999; sem 3002/3005/3001 */
    /* Conta desde ja; os avisos ficam marcados e saem depois da tabela (sem banco, o EventPassUpdate tenta de novo) */
    Bool Started = EventPassStartMissions(Server, Client);
    Client->EventPassMissionsTimestamp = GetMonotonicMilliseconds() + (Started ? EVENT_PASS_MISSIONS_FLUSH_MS : EVENT_PASS_MISSIONS_RETRY_MS);
    Client->EventPassSendTimestamp = GetMonotonicMilliseconds() + EVENT_PASS_LOGIN_DELAY_MS;
    Client->EventPassLoginStage = 0;
}

/* S2C 3004 (receptor EP42 0x1401803CC), por temporada: Type 2 zera os pontos comprados e grava o proximo reinicio (Q2); Type 0
 * zera as missoes diarias (Q0); Type 1, na virada da semana, troca o mission_season (Value) e refaz os dois grupos (Q1) */
static Void EventPassSendResets(ServerContextRef Server, ClientContextRef Client, Bool Weekly) {
    static const UInt32 Types[3] = { 2, 0, 1 };
    for (UInt32 Index = 0; Index < kSeasonCount; Index++) {
        for (Int32 Step = 0; Step < (Weekly ? 3 : 2); Step++) {
            if (!EventPassFits(Client->Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_UPDATE))) {
                LogMessageFormat(LOG_LEVEL_WARNING, "EVENT_PASS: no buffer space for 3004 character=%d", Client->CharacterDatabaseID);
                return;
            }
            S2C_DATA_NFY_EVENT_PASS_UPDATE* Packet = PacketInit(S2C_DATA_NFY_EVENT_PASS_UPDATE);
            Packet->Command = S2C_NFY_EVENT_PASS_UPDATE;
            Packet->Type = Types[Step];
            Packet->EventPassId = kSeasons[Index].EventPassId;
            if (Types[Step] == 2) Packet->Q2 = EventPassNextPurchaseReset();
            if (Types[Step] == 0) Packet->Q0 = EventPassNextPurchaseReset();
            if (Types[Step] == 1) {
                Packet->Value = kSeasons[Index].MissionSeason;
                Packet->Q1 = EventPassLastWeeklyReset() + EVENT_PASS_WEEK_SECONDS;
            }
            SocketSend(Server->ClientSocket, Client->Connection, Packet);
        }
    }
}

/* Virada do dia (ou da semana) com o personagem no mundo: zera o que reinicia e ja conta o login do dia novo. Na virada da semana
 * a lista kActive ja e a nova, por isso nada da antiga pode ficar pendente. */
static Void EventPassResetMissions(ClientContextRef Client, Bool Weekly) {
    if (!Client->EventPassMissionsLoaded) return;
    for (UInt32 Slot = 0; Slot < EVENT_PASS_MAX_ACTIVE_MISSIONS; Slot++) {
        if (!Weekly && (Slot >= kActiveCount || !kActive[Slot].Daily)) continue;
        UInt64 Bit = 1ULL << Slot;
        Client->EventPassProgress[Slot] = 0;
        Client->EventPassDirtyMask &= ~Bit;
        Client->EventPassNotifyMask &= ~Bit;
        Client->EventPassCompleteMask &= ~Bit;
    }
    for (UInt32 Slot = 0; Slot < kActiveCount; Slot++) {
        if (kActive[Slot].Mission->Type == EVENT_PASS_MISSION_LOGIN) EventPassAddProgress(Client, Slot, 1);
    }
}

Void EventPassUpdate(ServerContextRef Server) {
    if (!kEventPassEnabled || !Server || !Server->ClientSocket) return;
    Timestamp Now = GetMonotonicMilliseconds();
    static UInt64 LastReset = 0, LastWeekly = 0;
    UInt64 CurrentReset = EventPassLastPurchaseReset(), CurrentWeekly = EventPassLastWeeklyReset();
    Bool DailyReset = LastReset != 0 && CurrentReset > LastReset && !kEmptyTable;
    Bool WeeklyReset = DailyReset && CurrentWeekly > LastWeekly;
    LastReset = CurrentReset;
    LastWeekly = CurrentWeekly;
    if (WeeklyReset) EventPassUpdateMissionSeasons();
    for (Int32 ConnectionIndex = 0; ConnectionIndex < Server->ClientSocket->Connections.Count; ConnectionIndex += 1) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, ConnectionIndex);
        ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
        if (!Client) continue;
        if (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED) {
            Client->EventPassSendTimestamp = 0;
            Client->EventPassTablePending = false;
            Client->EventPassLoginStage = 3;
            continue;
        }

        /* Virada do dia com o personagem ja no mundo (quem ainda esta entrando recebe o estado novo no login) */
        if (DailyReset && Client->CharacterDatabaseID > 0) {
            EventPassResetMissions(Client, WeeklyReset);
            if (Client->EventPassLoginStage != 0) EventPassSendResets(Server, Client, WeeklyReset);
        }

        /* Pedido C2S 2999 que nao coube no buffer quando chegou */
        if (Client->EventPassTablePending && EventPassSendTableNow(Server, Client)) {
            Client->EventPassTablePending = false;
            EventPassSendSeasonStates(Server, Client);
            LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS table sent (deferred): account=%d character=%d",
                Client->Account.AccountID, Client->CharacterDatabaseID);
        }

        /* Login ja enviado: avisa, paga e grava as missoes */
        if (Client->EventPassLoginStage == 3) EventPassUpdateMissions(Server, Client, Now);

        if (!Client->EventPassSendTimestamp || Now < Client->EventPassSendTimestamp) continue;

        /* Estagio 0: tabela 2999 completa (nao usado com EmptyTable) */
        if (Client->EventPassLoginStage == 0) {
            if (!EventPassFits(Connection, EventPassTableWireLength())) continue;
            if (!EventPassSendTableNow(Server, Client)) {
                LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS login: could not build/send 2999 for character=%d",
                    Client->CharacterDatabaseID);
                Client->EventPassSendTimestamp = 0;
                Client->EventPassLoginStage = 3;
                continue;
            }
            Client->EventPassLoginStage = 1;
            Client->EventPassSeasonIndex = 0;
            Client->EventPassSeasonSubStep = 0;
        }

        /* Estagio 1: por temporada, 3002 e (se premium) 3005 Result=2 */
        if (Client->EventPassLoginStage == 1) {
            while (Client->EventPassSeasonIndex < kSeasonCount) {
                const EventPassSeason* Season = &kSeasons[Client->EventPassSeasonIndex];
                if (Client->EventPassSeasonSubStep == 0) {
                    if (!EventPassFits(Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_RESUME))) break;
                    EventPassState State;
                    if (!EventPassLoadState(Client->CharacterDatabaseID, Season->EventPassId, Season->Times[0], &State)) {
                        LogMessageFormat(LOG_LEVEL_ERROR, "EVENT_PASS login: state not readable character=%d pass=%u",
                            Client->CharacterDatabaseID, (unsigned)Season->EventPassId);
                        Client->EventPassSeasonIndex += 1;
                        Client->EventPassSeasonSubStep = 0;
                        continue;
                    }
                    EventPassSendResume(Server, Client, Season->EventPassId, &State);
                    if (State.Premium) {
                        Client->EventPassSeasonSubStep = 1;
                    } else {
                        Client->EventPassSeasonIndex += 1;
                        Client->EventPassSeasonSubStep = 0;
                    }
                } else {
                    if (!EventPassFits(Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_PREMIUM))) break;
                    EventPassSendPremium(Server, Client, 2, Season->EventPassId);
                    Client->EventPassSeasonIndex += 1;
                    Client->EventPassSeasonSubStep = 0;
                }
            }
            if (Client->EventPassSeasonIndex >= kSeasonCount) {
                /* 3003 Kind 0: religa no cliente a tecnica passiva ja resgatada (sem espaco, tenta de novo na proxima volta) */
                if (!EventPassFits(Connection, (Int32)sizeof(S2C_DATA_NFY_EVENT_PASS_SPECIAL))) continue;
                UInt32 EffectPass = 0;
                UInt32 Effect = EventPassActiveEffect(Client->CharacterDatabaseID, &EffectPass);
                if (Effect) {
                    S2C_DATA_NFY_EVENT_PASS_SPECIAL* Special = PacketInit(S2C_DATA_NFY_EVENT_PASS_SPECIAL);
                    Special->Command = S2C_NFY_EVENT_PASS_SPECIAL;
                    Special->EventPassId = EffectPass;
                    Special->Kind = 0;
                    Special->Id = Effect;
                    Special->Arg = EVENT_PASS_EFFECT_LEVEL;
                    SocketSend(Server->ClientSocket, Connection, Special);
                }
                /* Os 3001 das missoes com progresso saem na proxima volta, pelo EventPassUpdateMissions */
                EventPassNotifyAllProgress(Client);
                Client->EventPassLoginStage = 3;
                Client->EventPassSendTimestamp = 0;
                LogMessageFormat(LOG_LEVEL_CONNECTION, "EVENT_PASS login packets sent: account=%d character=%d",
                    Client->Account.AccountID, Client->CharacterDatabaseID);
            }
        }
    }
}
