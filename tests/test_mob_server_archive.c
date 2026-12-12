#include "WorldSvr/MobServerArchive.h"
#include <assert.h>

static Void put(UInt8 *record, Int32 offset, Int32 value) { memcpy(record + offset, &value, 4); }

static UInt8 *archive(Int32 record_size, Int32 count, Int32 length) {
    UInt8 *memory = calloc(1, length);
    assert(memory);
    for (Int32 i = 0; i < count; i++) {
        UInt8 *record = memory + i * record_size;
        put(record, MOB_SERVER_ARCHIVE_OFFSET_LEVEL, i % 200);
        put(record, MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP, i % 7);
        put(record, MOB_SERVER_ARCHIVE_OFFSET_SPECIAL_SKILL_GROUP, 1 + i % 9);
        /* Property follows the groups; a misaligned read lands on it. */
        put(record, 132, 0x7f000020);
    }
    return memory;
}

/* Optional: test_mob_server_archive FILE EXPECTED_RECORD_SIZE EXPECTED_COUNT */
static int check_file(CString path, Int32 expected_size, Int32 expected_count) {
    FILE *file = fopen(path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length > 0 && length <= INT32_MAX && fseek(file, 0, SEEK_SET) == 0);
    UInt8 *memory = malloc(length);
    assert(memory && fread(memory, 1, length, file) == (size_t)length);
    fclose(file);
    Int32 size = 0, count = 0;
    Bool valid = MobServerArchiveLayout(memory, (Int32)length, &size, &count);
    printf("%s: %ld bytes, layout %d, record %d, count %d\n", path, length, valid, size, count);
    free(memory);
    return valid && size == expected_size && count == expected_count ? 0 : 1;
}

static Void put_float(UInt8 *record, Int32 offset, Float32 value) { memcpy(record + offset, &value, 4); }
static Void put_double(UInt8 *record, Int32 offset, Float64 value) { memcpy(record + offset, &value, 8); }

/* Optional: test_mob_server_archive stats FILE — official MaxHP from the EP42 S2C 202 captures. */
static int check_official_hp(CString path) {
    FILE *file = fopen(path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(fseek(file, 0, SEEK_SET) == 0);
    UInt8 *memory = malloc(length);
    assert(memory && fread(memory, 1, length, file) == (size_t)length);
    fclose(file);
    Int32 size = 0, count = 0;
    assert(MobServerArchiveLayout(memory, (Int32)length, &size, &count) && size == MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42);
    struct { Int32 Species; Int32 Level; Int32 HP; } official[] = {
        { 1, 1, 78 }, { 2, 5, 172 }, { 40, 3, 125 }, { 658, 99, 12648000 }, { 1704, 8, 333 }, { 3105, 20, 283400 }, { 3107, 20, 283400 },
    };
    for (Int32 i = 0; i < (Int32)(sizeof(official) / sizeof(official[0])); i++) {
        struct _RTMobData data = { 0 };
        MobServerArchiveApplyStats(memory + (size_t)official[i].Species * size, &data, false);
        printf("species %d: level %d HP %d (official %d)\n", official[i].Species, data.Level, data.HP, official[i].HP);
        if (data.Level != official[i].Level || data.HP != official[i].HP) return 1;
    }
    free(memory);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4) return check_file(argv[1], atoi(argv[2]), atoi(argv[3]));
    if (argc == 3 && strcmp(argv[1], "stats") == 0) return check_official_hp(argv[2]);

    /* Stats of one EP42 record (layout from breaklee's _ArchiveMobServerData, MIT). */
    UInt8 record[MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42] = { 0 };
    put(record, 0, 5);
    put_double(record, 4, 172.0);
    put(record, 12, 7);
    put(record, 16, 83);
    put(record, 20, 9);
    put(record, 24, 82);
    put(record, 28, 26); put(record, 32, 31); put(record, 36, 1); put(record, 40, 2); put_float(record, 44, 2.993f);
    put(record, 48, 76); put(record, 52, 96); put(record, 56, 3); put(record, 60, 4); put_float(record, 64, 0.008f);
    put(record, 68, 10); put(record, 72, 32); put(record, 76, 5); put_float(record, 80, 1.0f);
    put(record, 84, 3); put(record, 88, -1); put(record, 92, 2); put(record, 96, 180); put(record, 100, 1);
    put(record, 104, 49); put(record, 108, 120); put_float(record, 112, 120.0f); put_float(record, 116, 300.0f);
    put(record, 120, 3); put(record, 124, 1); put(record, 128, 13); put(record, 132, 52); put(record, 180, 40);

    struct _RTMobData data = { 0 };
    MobServerArchiveApplyStats(record, &data, false);
    assert(data.Level == 5 && data.HP == 172 && data.HpRecharge == 7);
    assert(data.AttackRate == 83 && data.DefenseRate == 9 && data.Defense == 82);
    assert(data.DefaultSkill.PhysicalAttackMin == 26 && data.DefaultSkill.PhysicalAttackMax == 31);
    assert(data.DefaultSkill.Reach == 1 && data.DefaultSkill.Range == 2 && data.DefaultSkill.Interval == 2990);
    assert(data.SpecialSkill.PhysicalAttackMin == 76 && data.SpecialSkill.Interval == 10);
    assert(data.DefaultSkill.SkillGroup == 1 && data.SpecialSkill.SkillGroup == 13);
    assert(data.DefaultSkill.Stance == 49 && data.SpecialSkill.Stance == 120);
    assert(data.AlertRange == 10 && data.LimitRangeA == 32 && data.LimitRangeB == 40);
    assert(data.FindCount == 5 && data.FindInterval == 1000 && data.AttackPattern == 3);
    assert(data.Cooperate == 2 && data.Exp == 180 && data.AttackType == 1 && data.Scale == 3 && data.Property == 52);
    assert(data.MoveSpeed > 1.199f && data.MoveSpeed < 1.201f && data.ChaseSpeed > 2.999f && data.ChaseSpeed < 3.001f);
    /* Species missing from mob.xml get the defaults; -1 in the file is an aggressive mob. */
    assert(data.AggressiveType == 1 && data.MoveInterval == 500 && data.ChaseInterval == 100);
    assert(data.CanAttack == 1 && data.Boss == 0 && data.Radius > 0.99f);

    /* Fields only mob.xml has are kept when the species already came from it. */
    struct _RTMobData fromXml = { 0 };
    fromXml.Radius = 1.7f; fromXml.AggressiveType = 3; fromXml.MoveInterval = 700; fromXml.CanAttack = 0; fromXml.Boss = 1;
    fromXml.Defense = 12; fromXml.AttackRate = 20; fromXml.DefenseRate = 30;
    fromXml.DefaultSkill.PhysicalAttackMin = 21; fromXml.DefaultSkill.PhysicalAttackMax = 25;
    fromXml.SpecialSkill.PhysicalAttackMin = 22; fromXml.SpecialSkill.PhysicalAttackMax = 27;
    MobServerArchiveApplyStats(record, &fromXml, true);
    assert(fromXml.HP == 172 && fromXml.Exp == 180 && fromXml.Level == 5);
    assert(fromXml.Radius > 1.69f && fromXml.AggressiveType == 3);
    assert(fromXml.MoveInterval == 700 && fromXml.CanAttack == 0 && fromXml.Boss == 1);
    /* Combat stats stay from mob.xml: the runtime damage formula (attack - defense) was tuned for them. */
    assert(fromXml.Defense == 12 && fromXml.AttackRate == 20 && fromXml.DefenseRate == 30);
    assert(fromXml.DefaultSkill.PhysicalAttackMin == 21 && fromXml.DefaultSkill.PhysicalAttackMax == 25);
    assert(fromXml.SpecialSkill.PhysicalAttackMin == 22 && fromXml.SpecialSkill.PhysicalAttackMax == 27);

    /* HP above Int32 (11 EP42 species reach 2.5 billion) is clamped. */
    put_double(record, 4, 2500000000.0);
    MobServerArchiveApplyStats(record, &data, false);
    assert(data.HP == INT32_MAX);
    assert(MobServerArchiveRecordIsEmpty((UInt8[MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42]){ 0 }));
    assert(!MobServerArchiveRecordIsEmpty(record));

    UInt8 placeholder[MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42] = { 0 };
    put(placeholder, MOB_SERVER_ARCHIVE_OFFSET_LEVEL, 1);
    put_double(placeholder, 4, 85.0);
    put(placeholder, 24, 12);
    put(placeholder, 28, 0);
    put(placeholder, 32, 1);
    put(placeholder, 96, 47);
    assert(MobServerArchiveRecordIsPlaceholder(placeholder));

    UInt8 real_lv1[MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42] = { 0 };
    put(real_lv1, MOB_SERVER_ARCHIVE_OFFSET_LEVEL, 1);
    put_double(real_lv1, 4, 78.0);
    put(real_lv1, 24, 12);
    put(real_lv1, 28, 11);
    put(real_lv1, 32, 13);
    put(real_lv1, 96, 36);
    assert(!MobServerArchiveRecordIsPlaceholder(real_lv1));

    Int32 size = 0, count = 0;

    /* EP42: 4523 records of 259 bytes, every one valid. */
    Int32 ep42_length = 4523 * 259;
    UInt8 *ep42 = archive(259, 4523, ep42_length);
    assert(MobServerArchiveLayout(ep42, ep42_length, &size, &count));
    assert(size == 259 && count == 4523);

    /* EP35: 1123801 bytes is also a multiple of 259; only the first 3736
     * records keep the 255-byte stride, the tail must not select 259. */
    Int32 ep35_length = 1123801;
    assert(ep35_length % 259 == 0);
    UInt8 *ep35 = archive(255, 3736, ep35_length);
    memset(ep35 + 3736 * 255, 0x7f, ep35_length - 3736 * 255);
    size = count = 0;
    assert(MobServerArchiveLayout(ep35, ep35_length, &size, &count));
    assert(size == 255 && count == 3736);

    /* A single out-of-range skill group rejects the 259 layout. */
    put(ep42 + 4000 * 259, MOB_SERVER_ARCHIVE_OFFSET_DEFAULT_SKILL_GROUP, MOB_SERVER_ARCHIVE_SKILL_GROUP_COUNT);
    assert(!MobServerArchiveLayout(ep42, ep42_length, &size, &count));

    /* High MoveSpeed (> 4.0) on EP42 species missing from mob.xml normalizes to 3.5. */
    UInt8 fast_record[MOB_SERVER_ARCHIVE_RECORD_SIZE_EP42];
    memcpy(fast_record, record, sizeof(fast_record));
    put_float(fast_record, 112, 700.0f);
    struct _RTMobData fast_data = { 0 };
    MobServerArchiveApplyStats(fast_record, &fast_data, false);
    assert(fast_data.MoveSpeed > 3.499f && fast_data.MoveSpeed < 3.501f);

    /* Truncated or empty files are refused without reading past the end. */
    assert(!MobServerArchiveLayout(ep35, 3735 * 255, &size, &count));
    assert(!MobServerArchiveLayout(NULL, 0, &size, &count));
    assert(!MobServerArchiveLayout(ep35, 100, &size, &count));

    free(ep42);
    free(ep35);
    return 0;
}
