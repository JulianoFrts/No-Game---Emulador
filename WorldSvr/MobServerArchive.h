#pragma once
#include "Base.h"
#include <math.h>

/* mobserver.dat: fixed records indexed by mob species, without header.
 * EP35: 255-byte records (struct _ArchiveMobData); only the first 3736 keep that
 * stride, the tail of the file is laid out differently.
 * EP42: 259-byte records, the same 255-byte layout plus 4 zero bytes, 4523 records.
 * The EP35 length (1123801) is also a multiple of 259, so the length alone cannot
 * select the layout: level and skill groups of every record read are validated. */
#define MOB_SERVER_ARCHIVE_RECORD_SIZE_EP35 255
#define MOB_SERVER_ARCHIVE_RECORD_COUNT_EP35 3736
#define MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42 259
#define MOB_SERVER_ARCHIVE_SKILL_GROUP_COUNT 50
#define MOB_SERVER_ARCHIVE_MAX_LEVEL 1000
#define MOB_SERVER_ARCHIVE_OFFSET_LEVEL 0
#define MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP 124
#define MOB_SERVER_ARCHIVE_OFFSET_SPECIAL_SKILL_GROUP 128

static inline Int32 MobServerArchiveReadInt32(const UInt8 *Record, Int32 Offset) {
    Int32 Value;
    memcpy(&Value, Record + Offset, sizeof(Value));
    return Value;
}

static inline Bool MobServerArchiveRecordIsValid(const UInt8 *Record) {
    Int32 Level = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_LEVEL);
    Int32 DefaultSkillGroup = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP);
    Int32 SpecialSkillGroup = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_SPECIAL_SKILL_GROUP);
    return Level >= 0 && Level <= MOB_SERVER_ARCHIVE_MAX_LEVEL &&
        DefaultSkillGroup >= 0 && DefaultSkillGroup < MOB_SERVER_ARCHIVE_SKILL_GROUP_COUNT &&
        SpecialSkillGroup >= 0 && SpecialSkillGroup < MOB_SERVER_ARCHIVE_SKILL_GROUP_COUNT;
}

static inline Bool MobServerArchiveRecordsAreValid(const UInt8 *Memory, Int32 RecordSize, Int32 RecordCount) {
    for (Int32 Index = 0; Index < RecordCount; Index += 1) {
        if (!MobServerArchiveRecordIsValid(Memory + (size_t)Index * RecordSize)) return false;
    }
    return true;
}

/* Record fields (both layouts) from breaklee's struct _ArchiveMobServerData (github.com/notestsoft/breaklee,
 * Copyright (c) 2021 Notestsoft, MIT license), checked against the EP42 file: HP is a Float64 at +4 and matches
 * the official MaxHP of the S2C 202 captures for 7 of 7 species; structural fields match mob.xml 98-100%.
 * Intervals are seconds; round(s * 100) * 10 reproduces the mob.xml milliseconds (99.6%). Speeds are x100. */
static inline Float32 MobServerArchiveReadFloat32(const UInt8 *Record, Int32 Offset) {
    Float32 Value;
    memcpy(&Value, Record + Offset, sizeof(Value));
    return Value;
}

static inline Int32 MobServerArchiveReadInterval(const UInt8 *Record, Int32 Offset) {
    return (Int32)lroundf(MobServerArchiveReadFloat32(Record, Offset) * 100.0f) * 10;
}

static inline Bool MobServerArchiveRecordIsEmpty(const UInt8 *Record) {
    Float64 HP;
    memcpy(&HP, Record + 4, sizeof(HP));
    return MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_LEVEL) == 0 && HP == 0;
}

static inline Bool MobServerArchiveRecordIsPlaceholder(const UInt8 *Record) {
    Float64 HP;
    memcpy(&HP, Record + 4, sizeof(HP));
    return MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_LEVEL) == 1 &&
        HP == 85.0 &&
        MobServerArchiveReadInt32(Record, 24) == 12 &&
        MobServerArchiveReadInt32(Record, 28) == 0 &&
        MobServerArchiveReadInt32(Record, 32) == 1 &&
        MobServerArchiveReadInt32(Record, 96) == 47;
}

/* Official stats of one species. HasServerData: the species also came from mob.xml, which keeps the fields
 * the file does not carry (radius, aggression, escape, movement/chase interval, attack signal, boss, can attack). */
static inline Void MobServerArchiveApplyStats(const UInt8 *Record, RTMobDataRef MobData, Bool HasServerData) {
    Float64 HP;
    memcpy(&HP, Record + 4, sizeof(HP));

    MobData->Level = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_LEVEL);
    // Attributes are Int32: the 11 EP42 species above it (up to 2.5 billion) are clamped
    MobData->HP = HP > (Float64)INT32_MAX ? INT32_MAX : (Int32)HP;
    MobData->HpRecharge = MobServerArchiveReadInt32(Record, 12);
    // Combat stats are in the official scale (a level 5 mob has defense 82 against 12 in mob.xml); the
    // damage formula of this runtime (attack - defense) was tuned for mob.xml and leaves 1 damage per hit
    // with them, so mob.xml keeps them for its species
    if (!HasServerData) {
        MobData->AttackRate = MobServerArchiveReadInt32(Record, 16);
        MobData->DefenseRate = MobServerArchiveReadInt32(Record, 20);
        MobData->Defense = MobServerArchiveReadInt32(Record, 24);
        MobData->DefaultSkill.PhysicalAttackMin = MobServerArchiveReadInt32(Record, 28);
        MobData->DefaultSkill.PhysicalAttackMax = MobServerArchiveReadInt32(Record, 32);
        MobData->SpecialSkill.PhysicalAttackMin = MobServerArchiveReadInt32(Record, 48);
        MobData->SpecialSkill.PhysicalAttackMax = MobServerArchiveReadInt32(Record, 52);
    }
    MobData->DefaultSkill.Reach = MobServerArchiveReadInt32(Record, 36);
    MobData->DefaultSkill.Range = MobServerArchiveReadInt32(Record, 40);
    MobData->DefaultSkill.Interval = MobServerArchiveReadInterval(Record, 44);
    MobData->SpecialSkill.Reach = MobServerArchiveReadInt32(Record, 56);
    MobData->SpecialSkill.Range = MobServerArchiveReadInt32(Record, 60);
    MobData->SpecialSkill.Interval = MobServerArchiveReadInterval(Record, 64);
    MobData->AlertRange = MobServerArchiveReadInt32(Record, 68);
    MobData->LimitRangeA = MobServerArchiveReadInt32(Record, 72);
    MobData->FindCount = MobServerArchiveReadInt32(Record, 76);
    MobData->FindInterval = (Int32)lroundf(MobServerArchiveReadFloat32(Record, 80) * 1000.0f);
    MobData->AttackPattern = MobServerArchiveReadInt32(Record, 84);
    MobData->Cooperate = MobServerArchiveReadInt32(Record, 92);
    MobData->Exp = (UInt64)MAX(MobServerArchiveReadInt32(Record, 96), 0);
    MobData->AttackType = MobServerArchiveReadInt32(Record, 100);
    MobData->DefaultSkill.Stance = MobServerArchiveReadInt32(Record, 104);
    MobData->SpecialSkill.Stance = MobServerArchiveReadInt32(Record, 108);
    MobData->MoveSpeed = MobServerArchiveReadFloat32(Record, 112) / 100.0f;
    MobData->ChaseSpeed = MobServerArchiveReadFloat32(Record, 116) / 100.0f;
    /* Some EP42 species missing from mob.xml carry chase-like MoveSpeed (5.5..7.0 > player base 4.5); normalize idle walk speed. */
    if (!HasServerData && MobData->FindCount > 0 && MobData->FindCount < 100000000 && MobData->MoveSpeed > 4.0f) {
        MobData->MoveSpeed = 3.5f;
    }
    MobData->Scale = MobServerArchiveReadInt32(Record, 120);
    MobData->DefaultSkill.SkillGroup = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP);
    MobData->SpecialSkill.SkillGroup = MobServerArchiveReadInt32(Record, MOB_SERVER_ARCHIVE_OFFSET_SPECIAL_SKILL_GROUP);
    MobData->Property = MobServerArchiveReadInt32(Record, 132);
    MobData->LimitRangeB = MobServerArchiveReadInt32(Record, 180);

    if (!HasServerData) {
        // mob.xml: 1500 species with Aggressive 1 have -1 here, 364 with 0 have 0
        MobData->AggressiveType = MobServerArchiveReadInt32(Record, 88) ? 1 : 0;
        MobData->Radius = 1.0f;
        MobData->Escape = 0;
        MobData->MoveInterval = 500;
        MobData->ChaseInterval = 100;
        MobData->AttackSignal = 0;
        MobData->Boss = 0;
        MobData->CanAttack = 1;
    }
}

static inline Bool MobServerArchiveLayout(const UInt8 *Memory, Int32 Length, Int32 *RecordSize, Int32 *RecordCount) {
    if (!Memory || Length <= 0) return false;

    if (Length % MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42 == 0) {
        Int32 Count = Length / MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42;
        if (MobServerArchiveRecordsAreValid(Memory, MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42, Count)) {
            *RecordSize = MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42;
            *RecordCount = Count;
            return true;
        }
    }

    if (Length >= MOB_SERVER_ARCHIVE_RECORD_SIZE_EP35 * MOB_SERVER_ARCHIVE_RECORD_COUNT_EP35 &&
        MobServerArchiveRecordsAreValid(Memory, MOB_SERVER_ARCHIVE_RECORD_SIZE_EP35, MOB_SERVER_ARCHIVE_RECORD_COUNT_EP35)) {
        *RecordSize = MOB_SERVER_ARCHIVE_RECORD_SIZE_EP35;
        *RecordCount = MOB_SERVER_ARCHIVE_RECORD_COUNT_EP35;
        return true;
    }

    return false;
}
