#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "RuntimeLib/RuntimeLib.h"
#include "WorldSvr/CharacterSpawn.h"
#include "WorldSvr/ClientProtocolDefinition.h"
#include "GuildWire.h"

static void test_character_spawn_guild_layout(void) {
    struct _RTCharacter Character = { 0 };
    Character.ID.EntityType = RUNTIME_ENTITY_TYPE_CHARACTER;
    Character.ID.EntityIndex = 1;
    Character.Info.Style.RawValue = 0x12345678;
    Character.Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 100;
    Character.Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 5000;
    Character.Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 5000;

    UInt8 DestinationNoGuild[1024] = { 0 };
    UInt32 LenNoGuild = Ep42BuildCharacterSpawn(16, "PlayerOne", &Character, DestinationNoGuild, sizeof(DestinationNoGuild));
    assert(LenNoGuild > 0);
    assert(DestinationNoGuild[8 + 0x6b] == 0); // GuildID == 0
    assert(DestinationNoGuild[8 + 0x9f + 9] == 0); // GuildNameLength == 0

    // Set Guild
    Character.GuildID = 30845;
    strncpy(Character.GuildName, "TESTINGNOGAME", sizeof(Character.GuildName));
    UInt8 DestinationWithGuild[1024] = { 0 };
    UInt32 LenWithGuild = Ep42BuildCharacterSpawn(16, "PlayerOne", &Character, DestinationWithGuild, sizeof(DestinationWithGuild));
    assert(LenWithGuild == LenNoGuild + 13); // exactly 13 extra bytes for "TESTINGNOGAME"
    
    UInt32 SpawnGuildID = 0;
    memcpy(&SpawnGuildID, DestinationWithGuild + 8 + 0x6b, 4);
    assert(SpawnGuildID == 30845);

    UInt8 SpawnGuildNameLen = DestinationWithGuild[8 + 0x9f + 9];
    assert(SpawnGuildNameLen == 13);
    assert(memcmp(DestinationWithGuild + 8 + 0x9f + 9 + 1, "TESTINGNOGAME", 13) == 0);
    printf("test_character_spawn_guild_layout: PASSED\n");
}

static void test_guild_protocol_sizes(void) {
    assert(sizeof(C2S_DATA_GUILD_CREATE) == 35);
    assert(sizeof(S2C_DATA_GUILD_CREATE) == 47);
    assert(sizeof(S2C_DATA_GUILD_INITIALIZE) == 7);
    printf("test_guild_protocol_sizes: PASSED\n");
}

static uint16_t read_u16(const uint8_t* Buf, size_t Offset) {
    uint16_t Value = 0;
    memcpy(&Value, Buf + Offset, sizeof(Value));
    return Value;
}

static uint32_t read_u32(const uint8_t* Buf, size_t Offset) {
    uint32_t Value = 0;
    memcpy(&Value, Buf + Offset, sizeof(Value));
    return Value;
}

static uint64_t read_u64(const uint8_t* Buf, size_t Offset) {
    uint64_t Value = 0;
    memcpy(&Value, Buf + Offset, sizeof(Value));
    return Value;
}

static void test_guild_pack_style_all_classes(void) {
    struct {
        const char* Name;
        uint32_t RawStyle;
        uint8_t Nation;
        uint32_t ExpectedClass;
        uint32_t ExpectedRank;
        uint32_t ExpectedNation;
    } Cases[] = {
        { "Juliano", 0xa1004010U, 3, 1, 20, 0 }, /* GM nation is shown as neutral */
        { "Muss",    0x4b004015U, 1, 3,  9, 1 },
        { "Games",   0x0c004011U, 2, 4,  1, 2 },
        { "DONNA",   0x0800c015U, 0, 8,  1, 0 },
        { "Mistral", 0x3180c015U, 1, 9,  6, 1 },
    };

    for (size_t i = 0; i < sizeof(Cases) / sizeof(Cases[0]); i++) {
        uint32_t Packed = GuildPackMemberStyle(Cases[i].RawStyle, Cases[i].Nation);
        uint32_t ClientClass = (Packed & 0x7U) + ((Packed & (1U << 11)) ? 8U : 0U);
        uint32_t ClientNation = (Packed >> 3) & 0x7U;
        uint32_t ClientRank = (Packed >> 6) & 0x1FU;
        assert(ClientClass == Cases[i].ExpectedClass);
        assert(ClientNation == Cases[i].ExpectedNation);
        assert(ClientRank == Cases[i].ExpectedRank);
    }
    printf("test_guild_pack_style_all_classes: PASSED\n");
}

static void test_guild_exinfo_502_layout(void) {
    uint8_t Buf[GUILD_EXINFO_502_LENGTH];
    uint64_t CreatedAt = 1795384184ULL;
    size_t Len = GuildWriteExInfo502(Buf, 1, 6, 0, 150, 185000, 300000, 1, 0, 0, CreatedAt);
    assert(Len == 63);
    assert(read_u16(Buf, 0x00) == 0xb7e2);
    assert(read_u16(Buf, 0x02) == 63);
    assert(read_u16(Buf, 0x04) == 502);
    assert(read_u32(Buf, 0x06) == 1);
    assert(read_u32(Buf, 0x0a) == 6);
    assert(Buf[0x0e] == 0);
    assert(read_u32(Buf, 0x0f) == 150);
    assert(read_u32(Buf, 0x13) == 185000);
    assert(read_u32(Buf, 0x18) == 300000);
    assert(Buf[0x1c] == 1);
    assert(read_u64(Buf, 0x2f) == CreatedAt);
    for (size_t i = 0x37; i < sizeof(Buf); i++) assert(Buf[i] == 0);
    printf("test_guild_exinfo_502_layout: PASSED\n");
}

static void test_guild_member_417_and_425_levels(void) {
    GuildMemberWireInfo Cases[3] = {
        {
            .CharacterIndex = 7U * 16U + 5U,
            .Presence = 0,
            .ChatID = 0,
            .ServerID = 1,
            .ChannelID = 0,
            .WorldID = 2,
            .RawStyle = 0x3180c015U,
            .Nation = 1,
            .BasicLevel = 74,
            .OverlordLevel = 0,
            .MythRebirthCount = 0,
            .MythHolyPower = 0,
            .MythLevel = 0,
            .GroupIndex = 3,
            .LogoutTime = 1795137014ULL,
            .Name = "Mistral",
        },
        {
            .CharacterIndex = 9U * 16U + 2U,
            .Presence = 1,
            .ChatID = 4,
            .ServerID = 1,
            .ChannelID = 1,
            .WorldID = 1,
            .RawStyle = 0x4b004015U,
            .Nation = 2,
            .BasicLevel = 200,
            .OverlordLevel = 65,
            .MythRebirthCount = 0,
            .MythHolyPower = 0,
            .MythLevel = 0,
            .GroupIndex = 2,
            .LogoutTime = 0,
            .Name = "OverPlayer",
        },
        {
            .CharacterIndex = 1U * 16U + 0U,
            .Presence = 1,
            .ChatID = 1,
            .ServerID = 1,
            .ChannelID = 1,
            .WorldID = 7,
            .RawStyle = 0xa1004010U,
            .Nation = 3,
            .BasicLevel = 200,
            .OverlordLevel = 100,
            .MythRebirthCount = 2,
            .MythHolyPower = 6972,
            .MythLevel = 26,
            .GroupIndex = 1,
            .LogoutTime = 0,
            .Name = "Juliano",
        }
    };

    for (size_t i = 0; i < 3; i++) {
        uint8_t Buf417[256];
        size_t NameLen = strlen(Cases[i].Name);
        size_t EntryLen = GuildWriteMemberEntry417(Buf417, sizeof(Buf417), &Cases[i]);
        assert(EntryLen == 59 + NameLen);
        assert(read_u32(Buf417, 0x00) == Cases[i].CharacterIndex);
        assert(Buf417[0x04] == Cases[i].Presence);
        assert(read_u32(Buf417, 0x10) == GuildPackMemberStyle(Cases[i].RawStyle, Cases[i].Nation));
        assert(Buf417[0x14] == Cases[i].BasicLevel);
        assert(Buf417[0x15] == Cases[i].OverlordLevel);
        assert(read_u32(Buf417, 0x16) == Cases[i].MythRebirthCount);
        assert(read_u32(Buf417, 0x1a) == Cases[i].MythHolyPower);
        assert(read_u32(Buf417, 0x1e) == Cases[i].MythLevel);
        assert(read_u32(Buf417, 0x22) == Cases[i].GroupIndex);
        assert(read_u64(Buf417, 0x27) == Cases[i].LogoutTime);
        assert(read_u16(Buf417, 0x39) == NameLen);
        assert(memcmp(Buf417 + 0x3b, Cases[i].Name, NameLen) == 0);

        uint8_t Buf425[256];
        size_t Len425 = GuildWriteMemberJoined425(Buf425, sizeof(Buf425), 1, &Cases[i]);
        assert(Len425 == 57 + NameLen);
        assert(read_u16(Buf425, 0x00) == 0xb7e2);
        assert(read_u16(Buf425, 0x02) == Len425);
        assert(read_u16(Buf425, 0x04) == 425);
        assert(read_u32(Buf425, 0x06) == Cases[i].CharacterIndex);
        assert(read_u32(Buf425, 0x0a) == 1);
        assert(read_u32(Buf425, 0x19) == GuildPackMemberStyle(Cases[i].RawStyle, Cases[i].Nation));
        assert(Buf425[0x1d] == Cases[i].BasicLevel);
        assert(Buf425[0x1e] == Cases[i].OverlordLevel);
        assert(read_u32(Buf425, 0x1f) == Cases[i].MythRebirthCount);
        assert(read_u32(Buf425, 0x23) == Cases[i].MythHolyPower);
        assert(read_u32(Buf425, 0x27) == Cases[i].MythLevel);
        assert(Buf425[0x34] == Cases[i].Presence);
        assert(read_u16(Buf425, 0x35) == 2 + NameLen);
        assert(read_u16(Buf425, 0x37) == NameLen);
        assert(memcmp(Buf425 + 0x39, Cases[i].Name, NameLen) == 0);
    }
    printf("test_guild_member_417_and_425_levels: PASSED\n");
}

static void test_guild_change_state_410_layout(void) {
    uint8_t Buf[49];
    uint16_t Flags = GUILD_STATE_FLAG_PRESENCE | GUILD_STATE_FLAG_CHANNEL | GUILD_STATE_FLAG_WORLD |
                     GUILD_STATE_FLAG_LEVEL | GUILD_STATE_FLAG_CHATID | GUILD_STATE_FLAG_NATION |
                     GUILD_STATE_FLAG_OVERLORD | GUILD_STATE_FLAG_MYTH_REBIRTH |
                     GUILD_STATE_FLAG_MYTH_HOLY | GUILD_STATE_FLAG_MYTH_LEVEL;
    size_t Len = GuildWriteChangeState410(Buf, 7, Flags, 117, 1, 2, 7, 0, 0, 0, 0, 200, 3, 100, 2, 6972, 26);
    assert(Len == 49);
    assert(read_u16(Buf, 0x00) == 0xb7e2);
    assert(read_u16(Buf, 0x02) == 49);
    assert(read_u16(Buf, 0x04) == 410);
    assert(read_u32(Buf, 0x06) == 7);
    assert(read_u16(Buf, 0x0a) == Flags);
    assert(read_u32(Buf, 0x0c) == 117);
    assert(Buf[0x10] == 1);
    assert(Buf[0x11] == 2);
    assert(Buf[0x12] == 7);
    assert(Buf[0x18] == 200);
    assert(Buf[0x19] == 0); /* GM nation 3 is sent as neutral */
    assert(Buf[0x1b] == 100);
    assert(read_u32(Buf, 0x1c) == 2);
    assert(read_u32(Buf, 0x20) == 6972);
    assert(read_u32(Buf, 0x24) == 26);
    printf("test_guild_change_state_410_layout: PASSED\n");
}

static void test_guild_presence_and_ap_cap(void) {
    assert(GUILD_PRESENCE_ONLINE != 2 && GUILD_PRESENCE_ONLINE != 6);
    assert(GUILD_PRESENCE_OFFLINE == 2);
    assert(GuildDisplayNation(3) == 0 && GuildDisplayNation(1) == 1 && GuildDisplayNation(2) == 2);
    assert(GuildCapMonsterAP(1, 2) == 1);
    assert(GuildCapMonsterAP(2, 2) == 2);
    assert(GuildCapMonsterAP(20, 2) == 2);
    assert(GuildCapMonsterAP(20, 0) == 20);
    printf("test_guild_presence_and_ap_cap: PASSED\n");
}

int main(void) {
    test_character_spawn_guild_layout();
    test_guild_protocol_sizes();
    test_guild_pack_style_all_classes();
    test_guild_exinfo_502_layout();
    test_guild_member_417_and_425_levels();
    test_guild_change_state_410_layout();
    test_guild_presence_and_ap_cap();
    printf("ALL GUILD TESTS PASSED!\n");
    return 0;
}
