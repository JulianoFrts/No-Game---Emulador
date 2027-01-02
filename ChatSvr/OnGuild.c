#include "ClientProtocol.h"
#include "ClientProcs.h"
#include "Server.h"
#include "DatabaseConnection.h"
#include "GuildWire.h"
#include "GuildPresence.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef CABAL_DATABASE_POSTGRESQL
#include <libpq-fe.h>
extern PGconn* MailConnection;

static Void NotifyGuildRepChanged(PGconn* DB, Int32 AccountID) {
    if (!DB || AccountID <= 0) return;
    Char Param[16];
    snprintf(Param, sizeof(Param), "%d", AccountID);
    const Char* Params[] = { Param };
    PGresult* Res = PQexecParams(DB,
        "SELECT pg_notify('guild_rep_changed', $1::text)",
        1, NULL, Params, NULL, NULL, 0);
    if (Res) PQclear(Res);
}
#endif

static UInt32 EnsureGuildID(ClientContextRef Client) {
    if (Client->GuildID > 0) return Client->GuildID;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        Char Param[16];
        snprintf(Param, sizeof(Param), "%d", Client->CharacterID);
        const Char* Params[] = { Param };
        PGresult* Res = PQexecParams(MailConnection,
            "SELECT guild_id FROM guild_members WHERE character_id = $1::int LIMIT 1",
            1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
            Client->GuildID = (UInt32)atoi(PQgetvalue(Res, 0, 0));
        }
        if (Res) PQclear(Res);
    }
#endif
    return Client->GuildID;
}

static Void BroadcastToGuild(ServerContextRef Server, UInt32 GuildID, SocketConnectionRef Exclude, const Void* Buffer) {
    if (!Server || GuildID == 0 || !Buffer) return;
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        if (!Conn || (Conn->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        ClientContextRef Other = (ClientContextRef)Conn->Userdata;
        if (Other && (Other->Flags & CLIENT_FLAGS_AUTHENTICATED) && Other->GuildID == GuildID) {
            if (Exclude && Conn == Exclude) continue;
            SocketSend(Server->ClientSocket, Conn, (Void*)Buffer);
        }
    }
}

#ifdef CABAL_DATABASE_POSTGRESQL
static Bool LoadCharacterGuildStats(
    Int32 CharacterID,
    GuildMemberWireInfo* Out,
    Char* NameBuf,
    size_t NameCap
) {
    if (!Out || CharacterID <= 0 || !MailConnectionReady()) return false;

    Char Param[16];
    snprintf(Param, sizeof(Param), "%d", CharacterID);
    const Char* Params[] = { Param };
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT c.index, c.name, c.nation, COALESCE(c.updated_at, 0), "
        "       CASE WHEN octet_length(c.character_data) >= 4 THEN "
        "           get_byte(c.character_data, 0) + get_byte(c.character_data, 1) * 256 + "
        "           get_byte(c.character_data, 2) * 65536 + get_byte(c.character_data, 3)::bigint * 16777216 "
        "       ELSE 0 END, "
        "       CASE WHEN octet_length(c.character_data) >= 5 THEN get_byte(c.character_data, 4) ELSE 1 END, "
        "       CASE WHEN octet_length(c.character_data) >= 14 THEN get_byte(c.character_data, 13) ELSE 0 END, "
        "       CASE WHEN octet_length(c.character_data) > 111 THEN get_byte(c.character_data, 111) ELSE 1 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN get_byte(c.myth_data, 0) ELSE 0 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN "
        "           get_byte(c.myth_data, 13) + get_byte(c.myth_data, 14) * 256 + "
        "           get_byte(c.myth_data, 15) * 65536 + get_byte(c.myth_data, 16)::bigint * 16777216 "
        "       ELSE 0 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN "
        "           get_byte(c.myth_data, 17) + get_byte(c.myth_data, 18) * 256 + "
        "           get_byte(c.myth_data, 19) * 65536 + get_byte(c.myth_data, 20)::bigint * 16777216 "
        "       ELSE 0 END "
        "FROM characters c "
        "WHERE c.id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0);

    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK || PQntuples(Result) != 1) {
        if (Result) PQclear(Result);
        return false;
    }

    UInt32 SlotIndex = (UInt32)strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
    const Char* Name = PQgetvalue(Result, 0, 1);
    UInt8 Nation = (UInt8)atoi(PQgetvalue(Result, 0, 2));
    UInt64 UpdatedAt = (UInt64)strtoull(PQgetvalue(Result, 0, 3), NULL, 10);
    UInt32 RawStyle = (UInt32)strtoull(PQgetvalue(Result, 0, 4), NULL, 10);
    UInt8 BasicLevel = (UInt8)atoi(PQgetvalue(Result, 0, 5));
    UInt8 OverlordLevel = (UInt8)atoi(PQgetvalue(Result, 0, 6));
    UInt8 WorldID = (UInt8)atoi(PQgetvalue(Result, 0, 7));
    UInt32 MythLevel = (UInt32)strtoull(PQgetvalue(Result, 0, 8), NULL, 10);
    UInt32 MythHolyPower = (UInt32)strtoull(PQgetvalue(Result, 0, 9), NULL, 10);
    UInt32 MythRebirthCount = (UInt32)strtoull(PQgetvalue(Result, 0, 10), NULL, 10);

    if (OverlordLevel > 100) OverlordLevel = 100;
    if (MythLevel > 100) MythLevel = 100;
    if (WorldID == 0) WorldID = 1;

    Out->CharacterIndex = (UInt32)CharacterID * 16U + (SlotIndex & 0xFU);
    Out->Nation = Nation;
    Out->LogoutTime = UpdatedAt;
    Out->RawStyle = RawStyle;
    Out->BasicLevel = BasicLevel;
    Out->OverlordLevel = OverlordLevel;
    Out->WorldID = WorldID;
    Out->MythLevel = MythLevel;
    Out->MythHolyPower = MythHolyPower;
    Out->MythRebirthCount = MythRebirthCount;
    if (NameBuf && NameCap > 0) {
        strncpy(NameBuf, Name ? Name : "", NameCap - 1);
        NameBuf[NameCap - 1] = 0;
        Out->Name = NameBuf;
    }

    PQclear(Result);
    return true;
}
#endif

CLIENT_PROCEDURE_BINDING(OnGuildInfo, C2S_GUILD_INFO, C2S_DATA_GUILD_INFO) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = Packet->GuildID;
    if (GuildID == 0) GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char Param[16];
    snprintf(Param, sizeof(Param), "%u", GuildID);
    const Char* Params[] = { Param };
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT g.id, g.name, g.master_character_id, COALESCE(mc.index, 0), "
        "       g.level, g.guild_points, "
        "       GREATEST(g.member_capacity, COALESCE(cur_rule.member_capacity, g.member_capacity)), "
        "       g.notice, g.introduction, "
        "       EXTRACT(EPOCH FROM g.created_at)::bigint, "
        "       COALESCE(next_rule.point_threshold, cur_rule.point_threshold, 0) "
        "FROM guilds g "
        "LEFT JOIN characters mc ON mc.id = g.master_character_id "
        "LEFT JOIN guild_promotion_rules cur_rule ON cur_rule.target_level = g.level "
        "LEFT JOIN guild_promotion_rules next_rule ON next_rule.target_level = g.level + 1 "
        "WHERE g.id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0);

    if (!Result || PQresultStatus(Result) != PGRES_TUPLES_OK || PQntuples(Result) == 0) {
        if (Result) PQclear(Result);
        return;
    }

    const Char* GuildName = PQgetvalue(Result, 0, 1);
    Int32 MasterCharID = atoi(PQgetvalue(Result, 0, 2));
    UInt32 MasterCharSlot = (UInt32)strtoull(PQgetvalue(Result, 0, 3), NULL, 10);
    UInt32 MasterCharIndex = (UInt32)MasterCharID * 16U + (MasterCharSlot & 0xFU);
    UInt32 Level = (UInt32)strtoull(PQgetvalue(Result, 0, 4), NULL, 10);
    Int64 GuildPoints = strtoll(PQgetvalue(Result, 0, 5), NULL, 10);
    UInt32 MemberCapacity = (UInt32)strtoull(PQgetvalue(Result, 0, 6), NULL, 10);
    const Char* Notice = PQgetvalue(Result, 0, 7);
    const Char* Intro = PQgetvalue(Result, 0, 8);
    UInt64 CreatedAt = (UInt64)strtoull(PQgetvalue(Result, 0, 9), NULL, 10);
    UInt64 NextLevelPoints = (UInt64)strtoull(PQgetvalue(Result, 0, 10), NULL, 10);
    const Char* Url = "";

    UInt16 NameLen = (UInt16)strlen(GuildName);
    UInt16 IntroLen = (UInt16)strlen(Intro);
    UInt16 NoticeLen = (UInt16)strlen(Notice);
    UInt16 UrlLen = (UInt16)strlen(Url);
    UInt16 DataLen = 2 + NameLen + 2 + IntroLen + 2 + NoticeLen + 2 + UrlLen;

    UInt16 TotalLen416 = 33 + DataLen;
    UInt8 Buf416[1024] = { 0 };
    if (TotalLen416 <= sizeof(Buf416)) {
        UInt16 Magic = 0xb7e2, Cmd416 = 416;
        memcpy(Buf416, &Magic, 2);
        memcpy(Buf416 + 2, &TotalLen416, 2);
        memcpy(Buf416 + 4, &Cmd416, 2);
        memcpy(Buf416 + 0x06, &GuildID, 4);
        memcpy(Buf416 + 0x0a, &MasterCharIndex, 4);
        memcpy(Buf416 + 0x0e, &Packet->Reserved1, 4);
        Buf416[0x12] = 0; // GuildType
        UInt32 Color = 0, Emblem = 0;
        memcpy(Buf416 + 0x13, &Color, 4);
        memcpy(Buf416 + 0x17, &Emblem, 4);
        Buf416[0x1b] = 0;
        Buf416[0x1c] = 0;
        Buf416[0x1d] = 0;
        Buf416[0x1e] = 0; // Result = OK
        memcpy(Buf416 + 0x1f, &DataLen, 2);

        UInt8* Ptr = Buf416 + 0x21;
        memcpy(Ptr, &NameLen, 2); Ptr += 2;
        memcpy(Ptr, GuildName, NameLen); Ptr += NameLen;
        memcpy(Ptr, &IntroLen, 2); Ptr += 2;
        memcpy(Ptr, Intro, IntroLen); Ptr += IntroLen;
        memcpy(Ptr, &NoticeLen, 2); Ptr += 2;
        memcpy(Ptr, Notice, NoticeLen); Ptr += NoticeLen;
        memcpy(Ptr, &UrlLen, 2); Ptr += 2;
        memcpy(Ptr, Url, UrlLen); Ptr += UrlLen;

        SocketSend(Socket, Connection, Buf416);
    }

    // Send S2C 502 (NFY_GUILDEX_EXINFO, 55 bytes)
    UInt32 Pts32 = GuildPoints <= 0 ? 0 : (GuildPoints > (Int64)UINT32_MAX ? UINT32_MAX : (UInt32)GuildPoints);
    UInt32 NextPts32 = NextLevelPoints > (UInt64)UINT32_MAX ? UINT32_MAX : (UInt32)NextLevelPoints;
    UInt8 Buf502[GUILD_EXINFO_502_LENGTH];
    GuildWriteExInfo502(Buf502, GuildID, Level, 0, MemberCapacity, Pts32, NextPts32, 1, 0, 0, CreatedAt);
    SocketSend(Socket, Connection, Buf502);

    PQclear(Result);
#endif
}

CLIENT_PROCEDURE_BINDING(OnGuildGroups, C2S_GUILD_GROUPS, C2S_DATA_GUILD_GROUPS) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = Packet->GuildID;
    if (GuildID == 0) GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char Param[16];
    snprintf(Param, sizeof(Param), "%u", GuildID);
    const Char* Params[] = { Param };
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT group_index, name, permissions FROM guild_groups WHERE guild_id = $1::int ORDER BY group_index",
        1, NULL, Params, NULL, NULL, 0);

    UInt8 EntriesBuf[1024] = { 0 };
    UInt8* Ptr = EntriesBuf;
    UInt16 DataLen = 0;

    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) > 0) {
        for (Int32 Row = 0; Row < PQntuples(Result); Row++) {
            UInt32 GroupIdx = (UInt32)atoi(PQgetvalue(Result, Row, 0));
            const Char* GroupName = PQgetvalue(Result, Row, 1);
            UInt32 Perms = (UInt32)atoi(PQgetvalue(Result, Row, 2));
            UInt16 NameLen = (UInt16)strlen(GroupName);
            UInt32 ParentIdx = 0;

            if (Ptr + 14 + NameLen <= EntriesBuf + sizeof(EntriesBuf)) {
                memcpy(Ptr, &GroupIdx, 4); Ptr += 4;
                memcpy(Ptr, &ParentIdx, 4); Ptr += 4;
                memcpy(Ptr, &Perms, 4); Ptr += 4;
                memcpy(Ptr, &NameLen, 2); Ptr += 2;
                memcpy(Ptr, GroupName, NameLen); Ptr += NameLen;
            }
        }
        PQclear(Result);
    } else {
        if (Result) PQclear(Result);
        struct {
            UInt32 Index;
            UInt32 Perms;
            const Char* Name;
        } Defaults[] = {
            { 1, 262127, "GuildMaster" },   // 0x0003FFEF
            { 2, 229375, "GuildManagers" }, // 0x00037FFF
            { 3, 24, "GuildMembers" }       // 0x00000018
        };
        for (Int32 i = 0; i < 3; i++) {
            UInt32 GroupIdx = Defaults[i].Index;
            UInt32 ParentIdx = 0;
            UInt32 Perms = Defaults[i].Perms;
            UInt16 NameLen = (UInt16)strlen(Defaults[i].Name);
            if (Ptr + 14 + NameLen <= EntriesBuf + sizeof(EntriesBuf)) {
                memcpy(Ptr, &GroupIdx, 4); Ptr += 4;
                memcpy(Ptr, &ParentIdx, 4); Ptr += 4;
                memcpy(Ptr, &Perms, 4); Ptr += 4;
                memcpy(Ptr, &NameLen, 2); Ptr += 2;
                memcpy(Ptr, Defaults[i].Name, NameLen); Ptr += NameLen;
            }
        }
    }

    DataLen = (UInt16)(Ptr - EntriesBuf);
    UInt16 TotalLen418 = 17 + DataLen;
    UInt8 Buf418[1200] = { 0 };
    if (TotalLen418 <= sizeof(Buf418)) {
        UInt16 Magic = 0xb7e2, Cmd418 = 418;
        memcpy(Buf418, &Magic, 2);
        memcpy(Buf418 + 2, &TotalLen418, 2);
        memcpy(Buf418 + 4, &Cmd418, 2);
        memcpy(Buf418 + 0x06, &GuildID, 4);
        memcpy(Buf418 + 0x0a, &Packet->Reserved1, 4);
        Buf418[0x0e] = 0; // Result = OK
        memcpy(Buf418 + 0x0f, &DataLen, 2);
        memcpy(Buf418 + 0x11, EntriesBuf, DataLen);
        SocketSend(Socket, Connection, Buf418);
    }
#endif
}

#ifdef CABAL_DATABASE_POSTGRESQL
static UInt16 GuildBuildMemberRoster(
    ServerContextRef Server,
    UInt32 GuildID,
    UInt32 Reserved1,
    UInt8* Buf417,
    size_t Capacity
) {
    if (!Server || !Buf417 || Capacity < 17 || !MailConnectionReady()) return 0;

    Char Param[16];
    snprintf(Param, sizeof(Param), "%u", GuildID);
    const Char* Params[] = { Param };
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT gm.character_id, c.index, gm.group_index, c.name, c.nation, "
        "       COALESCE(c.updated_at, 0), "
        "       CASE WHEN octet_length(c.character_data) >= 4 THEN "
        "           get_byte(c.character_data, 0) + get_byte(c.character_data, 1) * 256 + "
        "           get_byte(c.character_data, 2) * 65536 + get_byte(c.character_data, 3)::bigint * 16777216 "
        "       ELSE 0 END, "
        "       CASE WHEN octet_length(c.character_data) >= 5 THEN get_byte(c.character_data, 4) ELSE 1 END, "
        "       CASE WHEN octet_length(c.character_data) >= 14 THEN get_byte(c.character_data, 13) ELSE 0 END, "
        "       CASE WHEN octet_length(c.character_data) > 111 THEN get_byte(c.character_data, 111) ELSE 1 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN get_byte(c.myth_data, 0) ELSE 0 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN "
        "           get_byte(c.myth_data, 13) + get_byte(c.myth_data, 14) * 256 + "
        "           get_byte(c.myth_data, 15) * 65536 + get_byte(c.myth_data, 16)::bigint * 16777216 "
        "       ELSE 0 END, "
        "       CASE WHEN c.myth_data IS NOT NULL AND octet_length(c.myth_data) >= 21 THEN "
        "           get_byte(c.myth_data, 17) + get_byte(c.myth_data, 18) * 256 + "
        "           get_byte(c.myth_data, 19) * 65536 + get_byte(c.myth_data, 20)::bigint * 16777216 "
        "       ELSE 0 END "
        "FROM guild_members gm "
        "JOIN characters c ON c.id = gm.character_id "
        "WHERE gm.guild_id = $1::int "
        "ORDER BY gm.group_index, gm.joined_at",
        1, NULL, Params, NULL, NULL, 0);

    UInt8 EntriesBuf[16384] = { 0 };
    UInt8* Ptr = EntriesBuf;
    if (Result && PQresultStatus(Result) == PGRES_TUPLES_OK) {
        Int32 Count = PQntuples(Result);
        for (Int32 Row = 0; Row < Count; Row++) {
            Int32 MemberCharID = atoi(PQgetvalue(Result, Row, 0));
            UInt32 MemberSlot = (UInt32)strtoull(PQgetvalue(Result, Row, 1), NULL, 10);
            UInt32 GroupIdx = (UInt32)strtoull(PQgetvalue(Result, Row, 2), NULL, 10);
            const Char* MemberName = PQgetvalue(Result, Row, 3);
            UInt8 Nation = (UInt8)atoi(PQgetvalue(Result, Row, 4));
            UInt64 DbUpdatedAt = (UInt64)strtoull(PQgetvalue(Result, Row, 5), NULL, 10);
            UInt32 RawStyle = (UInt32)strtoull(PQgetvalue(Result, Row, 6), NULL, 10);
            UInt8 BasicLevel = (UInt8)atoi(PQgetvalue(Result, Row, 7));
            UInt8 OverlordLevel = (UInt8)atoi(PQgetvalue(Result, Row, 8));
            UInt8 DbWorldID = (UInt8)atoi(PQgetvalue(Result, Row, 9));
            UInt32 MythLevel = (UInt32)strtoull(PQgetvalue(Result, Row, 10), NULL, 10);
            UInt32 MythHolyPower = (UInt32)strtoull(PQgetvalue(Result, Row, 11), NULL, 10);
            UInt32 MythRebirthCount = (UInt32)strtoull(PQgetvalue(Result, Row, 12), NULL, 10);

            if (OverlordLevel > 100) OverlordLevel = 100;
            if (MythLevel > 100) MythLevel = 100;
            if (DbWorldID == 0) DbWorldID = 1;

            SocketConnectionRef OnlineConn = NULL;
            ClientContextRef OnlineClient = GuildFindCurrentOnlineClient(Server, MemberCharID, &OnlineConn);
            GuildMemberWireInfo Info = { 0 };
            Info.CharacterIndex = (UInt32)MemberCharID * 16U + (MemberSlot & 0xFU);
            Info.RawStyle = RawStyle;
            Info.Nation = Nation;
            Info.BasicLevel = BasicLevel;
            Info.OverlordLevel = OverlordLevel;
            Info.MythRebirthCount = MythRebirthCount;
            Info.MythHolyPower = MythHolyPower;
            Info.MythLevel = MythLevel;
            Info.GroupIndex = GroupIdx;
            Info.Name = MemberName;

            if (OnlineClient) {
                Info.Presence = GUILD_PRESENCE_ONLINE;
                Info.ChatID = OnlineConn->ID > 0 ? (UInt32)OnlineConn->ID : 1U;
                Info.ServerID = OnlineClient->ServerID ? OnlineClient->ServerID : 1;
                Info.ChannelID = OnlineClient->ChannelID ? OnlineClient->ChannelID : 1;
                Info.WorldID = OnlineClient->WorldID ? OnlineClient->WorldID : DbWorldID;
                Info.LogoutTime = 0;
            } else {
                Info.Presence = GUILD_PRESENCE_OFFLINE;
                Info.ChatID = 0;
                Info.ServerID = 1;
                Info.ChannelID = 0;
                Info.WorldID = DbWorldID;
                Info.LogoutTime = DbUpdatedAt;
            }

            size_t Remaining = sizeof(EntriesBuf) - (size_t)(Ptr - EntriesBuf);
            size_t Written = GuildWriteMemberEntry417(Ptr, Remaining, &Info);
            if (Written == 0) break;
            Ptr += Written;
        }
        PQclear(Result);
    }

    UInt16 DataLen = (UInt16)(Ptr - EntriesBuf);
    UInt16 TotalLen417 = (UInt16)(17 + DataLen);
    if (TotalLen417 > Capacity) return 0;

    UInt16 Magic = 0xb7e2, Cmd417 = 417;
    memset(Buf417, 0, TotalLen417);
    memcpy(Buf417, &Magic, 2);
    memcpy(Buf417 + 2, &TotalLen417, 2);
    memcpy(Buf417 + 4, &Cmd417, 2);
    memcpy(Buf417 + 0x06, &GuildID, 4);
    memcpy(Buf417 + 0x0a, &Reserved1, 4);
    Buf417[0x0e] = 0;
    memcpy(Buf417 + 0x0f, &DataLen, 2);
    memcpy(Buf417 + 0x11, EntriesBuf, DataLen);
    return TotalLen417;
}
#endif

CLIENT_PROCEDURE_BINDING(OnGuildMembers, C2S_GUILD_MEMBERS, C2S_DATA_GUILD_MEMBERS) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = Packet->GuildID;
    if (GuildID == 0) GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    Client->GuildRosterRequested = true;
    Client->GuildRosterReserved1 = Packet->Reserved1;
    UInt8 Buf417[16500] = { 0 };
    UInt16 Len417 = GuildBuildMemberRoster(Server, GuildID, Packet->Reserved1, Buf417, sizeof(Buf417));
    if (Len417 == 0) return;

    UInt8 Buf2012[7] = { 0 };
    UInt16 Magic = 0xb7e2, Len2012 = 7, Cmd2012 = 2012;
    memcpy(Buf2012, &Magic, 2);
    memcpy(Buf2012 + 2, &Len2012, 2);
    memcpy(Buf2012 + 4, &Cmd2012, 2);
    SocketSend(Socket, Connection, Buf2012);
    SocketSend(Socket, Connection, Buf417);
#endif
}

CLIENT_PROCEDURE_BINDING(OnGuild2044, C2S_GUILD_2044, C2S_DATA_GUILD_2044) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt8 Buf2044[45] = { 0 };
    UInt16 Magic = 0xb7e2, Len2044 = 45, Cmd2044 = 2044;
    memcpy(Buf2044, &Magic, 2);
    memcpy(Buf2044 + 2, &Len2044, 2);
    memcpy(Buf2044 + 4, &Cmd2044, 2);
    SocketSend(Socket, Connection, Buf2044);
}

// Opcode 436: Create Guild Group
CLIENT_PROCEDURE_BINDING(OnGuildCreateGroup, C2S_GUILD_CREATE_GROUP, C2S_DATA_GUILD_CREATE_GROUP) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    UInt16 NameLen = Packet->NameLen;
    if (NameLen == 0 || NameLen > 32) return;
    Char GroupName[40] = { 0 };
    memcpy(GroupName, Packet->Name, NameLen);

    // Find next group index between 2 and 8
    Char ParamGid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    const Char* CheckParams[] = { ParamGid };
    PGresult* Check = PQexecParams(MailConnection,
        "SELECT group_index FROM guild_groups WHERE guild_id = $1::int ORDER BY group_index",
        1, NULL, CheckParams, NULL, NULL, 0);

    Bool UsedIndices[9] = { false };
    Int32 GroupCount = 0;
    if (Check && PQresultStatus(Check) == PGRES_TUPLES_OK) {
        GroupCount = PQntuples(Check);
        for (Int32 i = 0; i < GroupCount; i++) {
            Int32 idx = atoi(PQgetvalue(Check, i, 0));
            if (idx >= 1 && idx <= 8) UsedIndices[idx] = true;
        }
        PQclear(Check);
    }

    if (GroupCount >= 8) {
        // Limit reached
        LogMessageFormat(LOG_LEVEL_WARNING, "Guild %u already has maximum groups (%d)", GuildID, GroupCount);
        return;
    }

    UInt32 NewIdx = 0;
    for (UInt32 i = 2; i <= 8; i++) {
        if (!UsedIndices[i]) { NewIdx = i; break; }
    }
    if (NewIdx == 0) return;

    Char ParamIdx[16], ParamPerm[16];
    snprintf(ParamIdx, sizeof(ParamIdx), "%u", NewIdx);
    snprintf(ParamPerm, sizeof(ParamPerm), "%u", Packet->Permissions);
    const Char* InsertParams[] = { ParamGid, ParamIdx, GroupName, ParamPerm };

    PGresult* Ins = PQexecParams(MailConnection,
        "INSERT INTO guild_groups(guild_id, group_index, name, permissions) "
        "VALUES ($1::int, $2::int, $3::text, $4::int) "
        "ON CONFLICT (guild_id, group_index) DO UPDATE SET name = EXCLUDED.name, permissions = EXCLUDED.permissions",
        4, NULL, InsertParams, NULL, NULL, 0);

    if (!Ins || PQresultStatus(Ins) != PGRES_COMMAND_OK) {
        if (Ins) PQclear(Ins);
        LogMessageFormat(LOG_LEVEL_ERROR, "Failed to insert guild group %u for guild %u", NewIdx, GuildID);
        return;
    }
    PQclear(Ins);

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u created group %u '%s' perms=0x%08X",
        GuildID, NewIdx, GroupName, Packet->Permissions);

    // Send S2C 436 (23 + NameLen) to creator
    UInt16 TotalLen436 = 23 + NameLen;
    UInt8 Buf436[256] = { 0 };
    UInt16 Magic = 0xb7e2, Cmd436 = 436;
    memcpy(Buf436, &Magic, 2);
    memcpy(Buf436 + 2, &TotalLen436, 2);
    memcpy(Buf436 + 4, &Cmd436, 2);
    memcpy(Buf436 + 0x06, &GuildID, 4);
    memcpy(Buf436 + 0x0a, &NewIdx, 4);
    Buf436[0x0e] = 0; // Result = OK
    memcpy(Buf436 + 0x0f, &Packet->Permissions, 4);
    UInt16 OutDataLen = 2 + NameLen;
    memcpy(Buf436 + 0x13, &OutDataLen, 2);
    memcpy(Buf436 + 0x15, &NameLen, 2);
    memcpy(Buf436 + 0x17, GroupName, NameLen);
    SocketSend(Socket, Connection, Buf436);

    // Broadcast S2C 438 (22 + NameLen) to other online guild members
    UInt16 TotalLen438 = 22 + NameLen;
    UInt8 Buf438[256] = { 0 };
    UInt16 Cmd438 = 438;
    memcpy(Buf438, &Magic, 2);
    memcpy(Buf438 + 2, &TotalLen438, 2);
    memcpy(Buf438 + 4, &Cmd438, 2);
    memcpy(Buf438 + 0x06, &GuildID, 4);
    memcpy(Buf438 + 0x0a, &NewIdx, 4);
    memcpy(Buf438 + 0x0e, &Packet->Permissions, 4);
    memcpy(Buf438 + 0x12, &OutDataLen, 2);
    memcpy(Buf438 + 0x14, &NameLen, 2);
    memcpy(Buf438 + 0x16, GroupName, NameLen);
    BroadcastToGuild(Server, GuildID, Connection, Buf438);
#endif
}

// Opcode 439: Delete Guild Group
CLIENT_PROCEDURE_BINDING(OnGuildDeleteGroup, C2S_GUILD_DELETE_GROUP, C2S_DATA_GUILD_DELETE_GROUP) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    UInt32 GroupIdx = Packet->GroupIdx;
    if (GroupIdx <= 1 || GroupIdx == 3) {
        // Cannot delete Master group or Default Members group
        return;
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamIdx[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamIdx, sizeof(ParamIdx), "%u", GroupIdx);
    const Char* Params[] = { ParamGid, ParamIdx };

    // Move any members in this group to group 3 (GuildMembers)
    PQclear(PQexecParams(MailConnection,
        "UPDATE guild_members SET group_index = 3 WHERE guild_id = $1::int AND group_index = $2::int",
        2, NULL, Params, NULL, NULL, 0));

    // Delete group
    PQclear(PQexecParams(MailConnection,
        "DELETE FROM guild_groups WHERE guild_id = $1::int AND group_index = $2::int",
        2, NULL, Params, NULL, NULL, 0));

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u deleted group %u", GuildID, GroupIdx);

    // Send S2C 439 (15 bytes) to deleter
    UInt8 Buf439[15] = { 0 };
    UInt16 Magic = 0xb7e2, Len439 = 15, Cmd439 = 439;
    memcpy(Buf439, &Magic, 2);
    memcpy(Buf439 + 2, &Len439, 2);
    memcpy(Buf439 + 4, &Cmd439, 2);
    memcpy(Buf439 + 0x06, &GuildID, 4);
    memcpy(Buf439 + 0x0a, &GroupIdx, 4);
    Buf439[0x0e] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf439);

    // Broadcast S2C 441 (14 bytes) to guild members
    UInt8 Buf441[14] = { 0 };
    UInt16 Len441 = 14, Cmd441 = 441;
    memcpy(Buf441, &Magic, 2);
    memcpy(Buf441 + 2, &Len441, 2);
    memcpy(Buf441 + 4, &Cmd441, 2);
    memcpy(Buf441 + 0x06, &GuildID, 4);
    memcpy(Buf441 + 0x0a, &GroupIdx, 4);
    BroadcastToGuild(Server, GuildID, Connection, Buf441);
#endif
}

// Opcode 442: Edit Guild Group (Name and/or Permissions)
CLIENT_PROCEDURE_BINDING(OnGuildEditGroup, C2S_GUILD_EDIT_GROUP, C2S_DATA_GUILD_EDIT_GROUP) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    UInt32 GroupIdx = Packet->GroupIdx;
    UInt8 ChangeFlag = Packet->ChangeFlag; // bit 1 = Name, bit 2 = Permissions
    UInt32 NewPerm = Packet->NewPerm;

    Char NewName[40] = { 0 };
    UInt16 NameLen = 0;
    if (ChangeFlag & 1) {
        // Name is present at +0x19 in raw packet (or Data + 2)
        if (Packet->DataLen >= 2) {
            memcpy(&NameLen, Packet->Data, 2);
            if (NameLen > 0 && NameLen < sizeof(NewName) && NameLen <= Packet->DataLen - 2) {
                memcpy(NewName, Packet->Data + 2, NameLen);
            }
        }
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamIdx[16], ParamPerm[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamIdx, sizeof(ParamIdx), "%u", GroupIdx);
    snprintf(ParamPerm, sizeof(ParamPerm), "%u", NewPerm);

    if ((ChangeFlag & 1) && NameLen > 0) {
        const Char* Params[] = { ParamGid, ParamIdx, NewName, ParamPerm };
        PQclear(PQexecParams(MailConnection,
            "UPDATE guild_groups SET name = $3::text, permissions = $4::int "
            "WHERE guild_id = $1::int AND group_index = $2::int",
            4, NULL, Params, NULL, NULL, 0));
    } else {
        const Char* Params[] = { ParamGid, ParamIdx, ParamPerm };
        PQclear(PQexecParams(MailConnection,
            "UPDATE guild_groups SET permissions = $3::int "
            "WHERE guild_id = $1::int AND group_index = $2::int",
            3, NULL, Params, NULL, NULL, 0));
    }

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u edited group %u flag=%u perms=0x%08X name='%s'",
        GuildID, GroupIdx, ChangeFlag, NewPerm, NewName);

    // Send S2C 442 to editor
    UInt16 OutDataLen = (ChangeFlag & 1) ? (2 + NameLen) : 0;
    UInt16 TotalLen442 = 20 + OutDataLen;
    UInt8 Buf442[256] = { 0 };
    UInt16 Magic = 0xb7e2, Cmd442 = 442;
    memcpy(Buf442, &Magic, 2);
    memcpy(Buf442 + 2, &TotalLen442, 2);
    memcpy(Buf442 + 4, &Cmd442, 2);
    memcpy(Buf442 + 0x06, &GuildID, 4);
    memcpy(Buf442 + 0x0a, &GroupIdx, 4);
    Buf442[0x0e] = 0; // Result = OK
    Buf442[0x0f] = ChangeFlag;
    memcpy(Buf442 + 0x10, &NewPerm, 4);
    memcpy(Buf442 + 0x14, &OutDataLen, 2);
    if ((ChangeFlag & 1) && NameLen > 0) {
        memcpy(Buf442 + 0x16, &NameLen, 2);
        memcpy(Buf442 + 0x18, NewName, NameLen);
    }
    SocketSend(Socket, Connection, Buf442);

    // Broadcast S2C 444 to guild
    UInt16 TotalLen444 = 19 + OutDataLen;
    UInt8 Buf444[256] = { 0 };
    UInt16 Cmd444 = 444;
    memcpy(Buf444, &Magic, 2);
    memcpy(Buf444 + 2, &TotalLen444, 2);
    memcpy(Buf444 + 4, &Cmd444, 2);
    memcpy(Buf444 + 0x06, &GuildID, 4);
    memcpy(Buf444 + 0x0a, &GroupIdx, 4);
    Buf444[0x0e] = ChangeFlag;
    memcpy(Buf444 + 0x0f, &NewPerm, 4);
    memcpy(Buf444 + 0x13, &OutDataLen, 2);
    if ((ChangeFlag & 1) && NameLen > 0) {
        memcpy(Buf444 + 0x15, &NameLen, 2);
        memcpy(Buf444 + 0x17, NewName, NameLen);
    }
    BroadcastToGuild(Server, GuildID, Connection, Buf444);
#endif
}

// Opcode 445: Change Member Group
CLIENT_PROCEDURE_BINDING(OnGuildChangeMemberGroup, C2S_GUILD_CHANGE_MEMBER_GROUP, C2S_DATA_GUILD_CHANGE_MEMBER_GROUP) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    Int32 TargetCharID = (Int32)(Packet->TargetCharIdx / 16);
    UInt32 FromGroupIdx = Packet->FromGroupIdx;
    UInt32 ToGroupIdx = Packet->ToGroupIdx;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamCid[16], ParamTo[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", TargetCharID);
    snprintf(ParamTo, sizeof(ParamTo), "%u", ToGroupIdx);
    const Char* Params[] = { ParamGid, ParamCid, ParamTo };

    PQclear(PQexecParams(MailConnection,
        "UPDATE guild_members SET group_index = $3::int WHERE guild_id = $1::int AND character_id = $2::int",
        3, NULL, Params, NULL, NULL, 0));

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u moved member %d from group %u to %u",
        GuildID, TargetCharID, FromGroupIdx, ToGroupIdx);

    // Send S2C 445 (23 bytes)
    UInt8 Buf445[23] = { 0 };
    UInt16 Magic = 0xb7e2, Len445 = 23, Cmd445 = 445;
    memcpy(Buf445, &Magic, 2);
    memcpy(Buf445 + 2, &Len445, 2);
    memcpy(Buf445 + 4, &Cmd445, 2);
    memcpy(Buf445 + 0x06, &GuildID, 4);
    memcpy(Buf445 + 0x0a, &Packet->TargetCharIdx, 4);
    memcpy(Buf445 + 0x0e, &FromGroupIdx, 4);
    memcpy(Buf445 + 0x12, &ToGroupIdx, 4);
    Buf445[0x16] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf445);

    // Broadcast S2C 447 (22 bytes)
    UInt8 Buf447[22] = { 0 };
    UInt16 Len447 = 22, Cmd447 = 447;
    memcpy(Buf447, &Magic, 2);
    memcpy(Buf447 + 2, &Len447, 2);
    memcpy(Buf447 + 4, &Cmd447, 2);
    memcpy(Buf447 + 0x06, &GuildID, 4);
    memcpy(Buf447 + 0x0a, &Packet->TargetCharIdx, 4);
    memcpy(Buf447 + 0x0e, &FromGroupIdx, 4);
    memcpy(Buf447 + 0x12, &ToGroupIdx, 4);
    BroadcastToGuild(Server, GuildID, Connection, Buf447);
#endif
}

// Opcode 448: Transfer Guild Master
CLIENT_PROCEDURE_BINDING(OnGuildTransferMaster, C2S_GUILD_TRANSFER_MASTER, C2S_DATA_GUILD_TRANSFER_MASTER) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    Int32 OldMasterCharID = Client->CharacterID;
    Int32 NewMasterCharID = (Int32)(Packet->TargetCharIdx / 16);

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamOld[16], ParamNew[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamOld, sizeof(ParamOld), "%d", OldMasterCharID);
    snprintf(ParamNew, sizeof(ParamNew), "%d", NewMasterCharID);

    // Update guilds master
    const Char* MasterParams[] = { ParamGid, ParamNew };
    PQclear(PQexecParams(MailConnection,
        "UPDATE guilds SET master_character_id = $2::int WHERE id = $1::int",
        2, NULL, MasterParams, NULL, NULL, 0));

    // Update new master group to 1
    const Char* NewGroupParams[] = { ParamGid, ParamNew };
    PQclear(PQexecParams(MailConnection,
        "UPDATE guild_members SET group_index = 1 WHERE guild_id = $1::int AND character_id = $2::int",
        2, NULL, NewGroupParams, NULL, NULL, 0));

    // Update old master group to 2 (manager)
    const Char* OldGroupParams[] = { ParamGid, ParamOld };
    PQclear(PQexecParams(MailConnection,
        "UPDATE guild_members SET group_index = 2 WHERE guild_id = $1::int AND character_id = $2::int",
        2, NULL, OldGroupParams, NULL, NULL, 0));

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u transferred master from %d to %d",
        GuildID, OldMasterCharID, NewMasterCharID);

    // Send S2C 448 (27 bytes)
    UInt8 Buf448[27] = { 0 };
    UInt16 Magic = 0xb7e2, Len448 = 27, Cmd448 = 448;
    memcpy(Buf448, &Magic, 2);
    memcpy(Buf448 + 2, &Len448, 2);
    memcpy(Buf448 + 4, &Cmd448, 2);
    memcpy(Buf448 + 0x06, &GuildID, 4);
    memcpy(Buf448 + 0x0a, &Client->CharacterIndex, 4);
    memcpy(Buf448 + 0x0e, &Packet->TargetCharIdx, 4);
    UInt32 MasterGrp = 1, NormalGrp = 2;
    memcpy(Buf448 + 0x12, &MasterGrp, 4);
    memcpy(Buf448 + 0x16, &NormalGrp, 4);
    Buf448[0x1a] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf448);

    // Broadcast S2C 450 (26 bytes)
    UInt8 Buf450[26] = { 0 };
    UInt16 Len450 = 26, Cmd450 = 450;
    memcpy(Buf450, &Magic, 2);
    memcpy(Buf450 + 2, &Len450, 2);
    memcpy(Buf450 + 4, &Cmd450, 2);
    memcpy(Buf450 + 0x06, &GuildID, 4);
    memcpy(Buf450 + 0x0a, &Client->CharacterIndex, 4);
    memcpy(Buf450 + 0x0e, &Packet->TargetCharIdx, 4);
    memcpy(Buf450 + 0x12, &MasterGrp, 4);
    memcpy(Buf450 + 0x16, &NormalGrp, 4);
    BroadcastToGuild(Server, GuildID, Connection, Buf450);
#endif
}

// Opcode 429: Set Notice / Introduction
CLIENT_PROCEDURE_BINDING(OnGuildSetNotice, C2S_GUILD_SET_NOTICE, C2S_DATA_GUILD_SET_NOTICE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char Introduce[242] = { 0 };
    Char Notice[242] = { 0 };
    Char Url[82] = { 0 };
    memcpy(Introduce, Packet->Introduce, 241);
    memcpy(Notice, Packet->Notice, 241);
    memcpy(Url, Packet->Url, 81);

    Char ParamGid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    const Char* Params[] = { ParamGid, Introduce, Notice };

    PQclear(PQexecParams(MailConnection,
        "UPDATE guilds SET introduction = $2::text, notice = $3::text WHERE id = $1::int",
        3, NULL, Params, NULL, NULL, 0));

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u updated notice/intro", GuildID);

    // Send S2C 429 (570 bytes) to author
    UInt8 Buf429[570] = { 0 };
    UInt16 Magic = 0xb7e2, Len429 = 570, Cmd429 = 429;
    memcpy(Buf429, &Magic, 2);
    memcpy(Buf429 + 2, &Len429, 2);
    memcpy(Buf429 + 4, &Cmd429, 2);
    Buf429[0x06] = 0; // Result = OK
    memcpy(Buf429 + 0x07, Introduce, 241);
    memcpy(Buf429 + 0xf8, Notice, 241);
    memcpy(Buf429 + 0x1e9, Url, 81);
    SocketSend(Socket, Connection, Buf429);

    // Broadcast S2C 430 (11 bytes) to guild
    UInt8 Buf430[11] = { 0 };
    UInt16 Len430 = 11, Cmd430 = 430;
    memcpy(Buf430, &Magic, 2);
    memcpy(Buf430 + 2, &Len430, 2);
    memcpy(Buf430 + 4, &Cmd430, 2);
    memcpy(Buf430 + 0x06, &GuildID, 4);
    Buf430[0x0a] = 1; // ChangeFlag
    BroadcastToGuild(Server, GuildID, Connection, Buf430);
#endif
}

// Opcode 434: Disband Guild
CLIENT_PROCEDURE_BINDING(OnGuildDisband, C2S_GUILD_DISBAND, C2S_DATA_GUILD_DISBAND) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    const Char* Params[] = { ParamGid };

    Int32 RepAccounts[256];
    Int32 RepAccountCount = 0;
    PGresult* RepRows = PQexecParams(MailConnection,
        "SELECT account_id FROM account_guild_representative WHERE guild_id = $1::int",
        1, NULL, Params, NULL, NULL, 0);
    if (RepRows && PQresultStatus(RepRows) == PGRES_TUPLES_OK) {
        Int32 Rows = PQntuples(RepRows);
        for (Int32 i = 0; i < Rows && RepAccountCount < 256; i++) {
            RepAccounts[RepAccountCount++] = atoi(PQgetvalue(RepRows, i, 0));
        }
    }
    if (RepRows) PQclear(RepRows);

    PQclear(PQexecParams(MailConnection, "DELETE FROM guilds WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0));

    for (Int32 i = 0; i < RepAccountCount; i++) {
        NotifyGuildRepChanged(MailConnection, RepAccounts[i]);
    }

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u disbanded", GuildID);

    // Send S2C 434 (11 bytes)
    UInt8 Buf434[11] = { 0 };
    UInt16 Magic = 0xb7e2, Len434 = 11, Cmd434 = 434;
    memcpy(Buf434, &Magic, 2);
    memcpy(Buf434 + 2, &Len434, 2);
    memcpy(Buf434 + 4, &Cmd434, 2);
    memcpy(Buf434 + 0x06, &GuildID, 4);
    Buf434[0x0a] = 0; // Result = OK

    BroadcastToGuild(Server, GuildID, NULL, Buf434);

    // Clear GuildID for all connected members
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        ClientContextRef Other = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (Other && Other->GuildID == GuildID) {
            Other->GuildID = 0;
        }
    }
#endif
}

// Opcode 426: Kick or Leave Guild
CLIENT_PROCEDURE_BINDING(OnGuildKickOrLeave, C2S_GUILD_KICK_OR_LEAVE, C2S_DATA_GUILD_KICK_OR_LEAVE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    Int32 TargetCharID = (Int32)(Packet->TargetCharIdx / 16);

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamCid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", TargetCharID);
    const Char* Params[] = { ParamGid, ParamCid };

    PQclear(PQexecParams(MailConnection,
        "DELETE FROM guild_members WHERE guild_id = $1::int AND character_id = $2::int",
        2, NULL, Params, NULL, NULL, 0));

    const Char* RepParams[] = { ParamCid };
    PGresult* RepRes = PQexecParams(MailConnection,
        "DELETE FROM account_guild_representative WHERE character_id = $1::int RETURNING account_id",
        1, NULL, RepParams, NULL, NULL, 0);
    Int32 NotifiedAccountID = 0;
    if (RepRes && PQresultStatus(RepRes) == PGRES_TUPLES_OK && PQntuples(RepRes) >= 1) {
        NotifiedAccountID = atoi(PQgetvalue(RepRes, 0, 0));
        NotifyGuildRepChanged(MailConnection, NotifiedAccountID);
    }
    if (RepRes) PQclear(RepRes);

    if (NotifiedAccountID <= 0) {
        PGresult* AcctRes = PQexecParams(MailConnection,
            "SELECT account_id FROM characters WHERE id = $1::int LIMIT 1",
            1, NULL, RepParams, NULL, NULL, 0);
        if (AcctRes && PQresultStatus(AcctRes) == PGRES_TUPLES_OK && PQntuples(AcctRes) == 1) {
            NotifyGuildRepChanged(MailConnection, atoi(PQgetvalue(AcctRes, 0, 0)));
        }
        if (AcctRes) PQclear(AcctRes);
    }

    LogMessageFormat(LOG_LEVEL_INFO, "Guild %u kicked/left character %d", GuildID, TargetCharID);

    // Send S2C 426 (15 bytes) to requester
    UInt8 Buf426[15] = { 0 };
    UInt16 Magic = 0xb7e2, Len426 = 15, Cmd426 = 426;
    memcpy(Buf426, &Magic, 2);
    memcpy(Buf426 + 2, &Len426, 2);
    memcpy(Buf426 + 4, &Cmd426, 2);
    memcpy(Buf426 + 0x06, &GuildID, 4);
    memcpy(Buf426 + 0x0a, &Packet->TargetCharIdx, 4);
    Buf426[0x0e] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf426);

    // Broadcast S2C 428 (14 bytes) to guild
    UInt8 Buf428[14] = { 0 };
    UInt16 Len428 = 14, Cmd428 = 428;
    memcpy(Buf428, &Magic, 2);
    memcpy(Buf428 + 2, &Len428, 2);
    memcpy(Buf428 + 4, &Cmd428, 2);
    memcpy(Buf428 + 0x06, &Packet->TargetCharIdx, 4);
    memcpy(Buf428 + 0x0a, &GuildID, 4);
    BroadcastToGuild(Server, GuildID, NULL, Buf428);

    // If target was connected, clear their GuildID
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        ClientContextRef Other = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (Other && Other->CharacterID == TargetCharID) {
            Other->GuildID = 0;
            break;
        }
    }
#endif
}

// Opcode 419: Invite Character to Guild
CLIENT_PROCEDURE_BINDING(OnGuildInvite, C2S_GUILD_INVITE, C2S_DATA_GUILD_INVITE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    if (GuildID == 0) return;

    UInt16 TargetNameLen = Packet->TargetNameLen;
    if (TargetNameLen == 0 || TargetNameLen > 24) return;
    Char TargetName[32] = { 0 };
    memcpy(TargetName, Packet->TargetName, TargetNameLen);

    // Look for target connection on ChatSvr
    ClientContextRef TargetClient = NULL;
    SocketConnectionRef TargetConn = NULL;
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        ClientContextRef Other = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (Other && (Other->Flags & CLIENT_FLAGS_AUTHENTICATED) && strcasecmp(Other->CharacterName, TargetName) == 0) {
            TargetClient = Other;
            TargetConn = Conn;
            break;
        }
    }

    UInt16 Magic = 0xb7e2;
    if (!TargetClient) {
        // Target not found / offline (Result 4 = not exist, 5 = offline)
        UInt8 Buf421[9] = { 0 };
        UInt16 Len421 = 9, Cmd421 = 421;
        memcpy(Buf421, &Magic, 2); memcpy(Buf421 + 2, &Len421, 2); memcpy(Buf421 + 4, &Cmd421, 2);
        Buf421[0x06] = 5; // OFFLINE
        SocketSend(Socket, Connection, Buf421);
        return;
    }

    if (EnsureGuildID(TargetClient) > 0) {
        // Target already in a guild (Result 7 = HASGUILD)
        UInt8 Buf421[9] = { 0 };
        UInt16 Len421 = 9, Cmd421 = 421;
        memcpy(Buf421, &Magic, 2); memcpy(Buf421 + 2, &Len421, 2); memcpy(Buf421 + 4, &Cmd421, 2);
        Buf421[0x06] = 7; // HASGUILD
        SocketSend(Socket, Connection, Buf421);
        return;
    }

    // Query Guild Name
#ifdef CABAL_DATABASE_POSTGRESQL
    Char GuildName[32] = "Guild";
    if (MailConnectionReady()) {
        Char ParamGid[16];
        snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
        const Char* Params[] = { ParamGid };
        PGresult* Res = PQexecParams(MailConnection, "SELECT name FROM guilds WHERE id = $1::int", 1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
            strncpy(GuildName, PQgetvalue(Res, 0, 0), sizeof(GuildName) - 1);
        }
        if (Res) PQclear(Res);
    }

    UInt16 GNameLen = (UInt16)strlen(GuildName);
    UInt16 TotalLen419 = 18 + GNameLen;
    UInt8 Buf419[256] = { 0 };
    UInt16 Cmd419 = 419;
    memcpy(Buf419, &Magic, 2);
    memcpy(Buf419 + 2, &TotalLen419, 2);
    memcpy(Buf419 + 4, &Cmd419, 2);
    memcpy(Buf419 + 0x06, &GuildID, 4);
    memcpy(Buf419 + 0x0a, &Client->CharacterIndex, 4);
    UInt16 OutDataLen = 2 + GNameLen;
    memcpy(Buf419 + 0x0e, &OutDataLen, 2);
    memcpy(Buf419 + 0x10, &GNameLen, 2);
    memcpy(Buf419 + 0x12, GuildName, GNameLen);
    SocketSend(Socket, TargetConn, Buf419);

    // Send S2C 421 (Result 12 = INVITING) to inviter
    UInt8 Buf421[9] = { 0 };
    UInt16 Len421 = 9, Cmd421 = 421;
    memcpy(Buf421, &Magic, 2); memcpy(Buf421 + 2, &Len421, 2); memcpy(Buf421 + 4, &Cmd421, 2);
    Buf421[0x06] = 12; // INVITING
    SocketSend(Socket, Connection, Buf421);
#endif
}

// Opcode 423: Answer Guild Invite
CLIENT_PROCEDURE_BINDING(OnGuildAnswerInvite, C2S_GUILD_ANSWER_INVITE, C2S_DATA_GUILD_ANSWER_INVITE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = Packet->GuildID;
    UInt32 InviterCharIdx = Packet->InviterCharIdx;
    UInt8 Accepted = Packet->Accepted;

    // Find inviter connection
    SocketConnectionRef InviterConn = NULL;
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        ClientContextRef Other = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (Other && Other->CharacterIndex == InviterCharIdx) {
            InviterConn = Conn;
            break;
        }
    }

    UInt16 Magic = 0xb7e2;

    if (!Accepted) {
        // Invite refused: send S2C 421 (Result 3 = REFUSE) to inviter
        if (InviterConn) {
            UInt8 Buf421[9] = { 0 };
            UInt16 Len421 = 9, Cmd421 = 421;
            memcpy(Buf421, &Magic, 2); memcpy(Buf421 + 2, &Len421, 2); memcpy(Buf421 + 4, &Cmd421, 2);
            Buf421[0x06] = 3; // REFUSE
            SocketSend(Socket, InviterConn, Buf421);
        }
        return;
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamCid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterID);
    const Char* Params[] = { ParamCid, ParamGid };

    PGresult* Ins = PQexecParams(MailConnection,
        "INSERT INTO guild_members(character_id, guild_id, group_index) VALUES ($1::int, $2::int, 3) "
        "ON CONFLICT DO NOTHING",
        2, NULL, Params, NULL, NULL, 0);
    if (!Ins || PQresultStatus(Ins) != PGRES_COMMAND_OK) {
        if (Ins) PQclear(Ins);
        return;
    }
    PQclear(Ins);

    Client->GuildID = GuildID;
    NotifyGuildRepChanged(MailConnection, Client->AccountID);

    // Send S2C 423 (11 bytes) to invitee
    UInt8 Buf423[11] = { 0 };
    UInt16 Len423 = 11, Cmd423 = 423;
    memcpy(Buf423, &Magic, 2); memcpy(Buf423 + 2, &Len423, 2); memcpy(Buf423 + 4, &Cmd423, 2);
    memcpy(Buf423 + 0x06, &GuildID, 4);
    Buf423[0x0a] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf423);

    // Broadcast S2C 425 to all guild members
    GuildMemberWireInfo Info = { 0 };
    Char NameBuf[32] = { 0 };
    if (!LoadCharacterGuildStats(Client->CharacterID, &Info, NameBuf, sizeof(NameBuf))) {
        strncpy(NameBuf, Client->CharacterName, sizeof(NameBuf) - 1);
        NameBuf[sizeof(NameBuf) - 1] = 0;
        Info.Name = NameBuf;
        Info.BasicLevel = 1;
        Info.WorldID = 1;
    }
    Info.CharacterIndex = Client->CharacterIndex;
    Info.GroupIndex = 3;
    Info.Presence = 1;
    Info.ChatID = Connection->ID > 0 ? (UInt32)Connection->ID : 1U;
    Info.ServerID = Client->ServerID ? Client->ServerID : 1;
    Info.ChannelID = Client->ChannelID ? Client->ChannelID : 1;
    if (Client->WorldID > 0) Info.WorldID = Client->WorldID;

    UInt8 Buf425[256] = { 0 };
    if (GuildWriteMemberJoined425(Buf425, sizeof(Buf425), GuildID, &Info) > 0) {
        BroadcastToGuild(Server, GuildID, NULL, Buf425);
    }

    // Send S2C 421 (Result 0 = OK) to inviter
    if (InviterConn) {
        UInt8 Buf421[9] = { 0 };
        UInt16 Len421 = 9, Cmd421 = 421;
        memcpy(Buf421, &Magic, 2); memcpy(Buf421 + 2, &Len421, 2); memcpy(Buf421 + 4, &Cmd421, 2);
        Buf421[0x06] = 0; // OK
        SocketSend(Socket, InviterConn, Buf421);
    }
#endif
}

// Opcode 503: Member View Set
CLIENT_PROCEDURE_BINDING(OnGuildMemberViewSet, C2S_GUILD_MEMBERVIEW_SET, C2S_DATA_GUILD_MEMBERVIEW_SET) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt8 Buf503[7] = { 0 };
    UInt16 Magic = 0xb7e2, Len503 = 7, Cmd503 = 503;
    memcpy(Buf503, &Magic, 2);
    memcpy(Buf503 + 2, &Len503, 2);
    memcpy(Buf503 + 4, &Cmd503, 2);
    Buf503[6] = 0; // Result = OK
    SocketSend(Socket, Connection, Buf503);
}

static Void GuildBroadcastMemberRoster(ServerContextRef Server, UInt32 GuildID) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!Server || !Server->ClientSocket || GuildID == 0) return;

    UInt8 Buf417[16500] = { 0 };
    UInt16 Length = GuildBuildMemberRoster(Server, GuildID, 0, Buf417, sizeof(Buf417));
    if (Length == 0) return;

    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(
            &Server->ClientSocket->Connections, Index);
        if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        ClientContextRef Recipient = (ClientContextRef)Connection->Userdata;
        if (!Recipient || !(Recipient->Flags & CLIENT_FLAGS_AUTHENTICATED) ||
            Recipient->GuildID != GuildID || !Recipient->GuildRosterRequested) continue;

        memcpy(Buf417 + 0x0a, &Recipient->GuildRosterReserved1, sizeof(Recipient->GuildRosterReserved1));
        SocketSend(Server->ClientSocket, Connection, Buf417);
        UInt32 Zero = 0;
        memcpy(Buf417 + 0x0a, &Zero, sizeof(Zero));
    }
#else
    (void)Server;
    (void)GuildID;
#endif
}

Void GuildBroadcastMemberPresence(ServerContextRef Server, ClientContextRef Client, UInt8 Presence) {
    if (!Server || !Client || Client->GuildID == 0 || Client->CharacterID <= 0) return;

    UInt8 Buf410[49];
    UInt32 ChatID = Client->Connection && Client->Connection->ID > 0 ? (UInt32)Client->Connection->ID : 1U;

    if (Presence != 0) {
        UInt16 Flags = GUILD_STATE_FLAG_PRESENCE | GUILD_STATE_FLAG_CHANNEL | GUILD_STATE_FLAG_WORLD |
                       GUILD_STATE_FLAG_LEVEL | GUILD_STATE_FLAG_CHATID | GUILD_STATE_FLAG_NATION |
                       GUILD_STATE_FLAG_OVERLORD | GUILD_STATE_FLAG_MYTH_REBIRTH |
                       GUILD_STATE_FLAG_MYTH_HOLY | GUILD_STATE_FLAG_MYTH_LEVEL;
        GuildMemberWireInfo Info = { 0 };
#ifdef CABAL_DATABASE_POSTGRESQL
        if (!LoadCharacterGuildStats(Client->CharacterID, &Info, NULL, 0)) {
            Info.BasicLevel = 1;
            Info.WorldID = Client->WorldID ? Client->WorldID : 1;
        }
#else
        Info.BasicLevel = 1;
        Info.WorldID = Client->WorldID ? Client->WorldID : 1;
#endif
        UInt8 Channel = Client->ChannelID ? Client->ChannelID : 1;
        UInt8 World = Client->WorldID ? Client->WorldID : (Info.WorldID ? Info.WorldID : 1);
        GuildWriteChangeState410(
            Buf410,
            ChatID,
            Flags,
            Client->CharacterIndex,
            GUILD_PRESENCE_ONLINE,
            Channel,
            World,
            0,
            0,
            0,
            0,
            Info.BasicLevel,
            Info.Nation,
            Info.OverlordLevel,
            Info.MythRebirthCount,
            Info.MythHolyPower,
            Info.MythLevel
        );
    } else {
        GuildWriteChangeState410(
            Buf410,
            0,
            GUILD_STATE_FLAG_PRESENCE | GUILD_STATE_FLAG_CHANNEL,
            Client->CharacterIndex,
            GUILD_PRESENCE_OFFLINE,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0,
            0
        );
    }

    BroadcastToGuild(Server, Client->GuildID, Client->Connection, Buf410);
    GuildBroadcastMemberRoster(Server, Client->GuildID);
}

// Opcode 410: Character Game State Change
CLIENT_PROCEDURE_BINDING(OnGuildChangeState, C2S_GUILD_CHANGE_STATE, C2S_DATA_GUILD_CHANGE_STATE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    if (Packet->Signature.Length < 26) return;

    UInt32 InChatID = 0;
    UInt16 InFlags = 0;
    memcpy(&InChatID, Packet->Payload + 0, 4);
    memcpy(&InFlags, Packet->Payload + 4, 2);
    UInt8 Presence = Packet->Payload[6];
    UInt8 Channel = Packet->Payload[7];
    UInt8 World = Packet->Payload[8];
    UInt16 DungeonIdx = 0;
    memcpy(&DungeonIdx, Packet->Payload + 9, 2);
    UInt8 BasicLevel = Packet->Payload[11];
    UInt8 Nation = 0; /* Payload[12] traz a nacao que o cliente diz ter (3 = GM): vale so a do banco, abaixo */
    UInt8 DungeonFlag = Packet->Payload[13];
    UInt8 ChFlag1 = Packet->Payload[14];
    UInt8 ChFlag2 = Packet->Payload[15];

    if ((InFlags & GUILD_STATE_FLAG_CHANNEL) && Channel > 0) Client->ChannelID = Channel;
    if ((InFlags & GUILD_STATE_FLAG_WORLD) && World > 0) Client->WorldID = World;

    UInt32 GuildID = EnsureGuildID(Client);
    UInt16 OutFlags = InFlags & (UInt16)~GUILD_STATE_FLAG_NATION;
    UInt8 OverlordLevel = 0;
    UInt32 MythRebirthCount = 0;
    UInt32 MythHolyPower = 0;
    UInt32 MythLevel = 0;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (InFlags & (GUILD_STATE_FLAG_LEVEL | GUILD_STATE_FLAG_PRESENCE | GUILD_STATE_FLAG_NATION)) {
        GuildMemberWireInfo Info = { 0 };
        if (LoadCharacterGuildStats(Client->CharacterID, &Info, NULL, 0)) {
            if (BasicLevel == 0 || Info.BasicLevel > BasicLevel) BasicLevel = Info.BasicLevel;
            Nation = Info.Nation;
            OverlordLevel = Info.OverlordLevel;
            MythRebirthCount = Info.MythRebirthCount;
            MythHolyPower = Info.MythHolyPower;
            MythLevel = Info.MythLevel;
            OutFlags |= GUILD_STATE_FLAG_OVERLORD | GUILD_STATE_FLAG_MYTH_REBIRTH |
                        GUILD_STATE_FLAG_MYTH_HOLY | GUILD_STATE_FLAG_MYTH_LEVEL |
                        GUILD_STATE_FLAG_NATION;
        }
    }
#endif

    UInt32 OutChatID = InChatID ? InChatID : (Connection->ID > 0 ? (UInt32)Connection->ID : 1U);
    UInt8 Buf410[49];
    GuildWriteChangeState410(
        Buf410,
        OutChatID,
        OutFlags,
        Client->CharacterIndex,
        Presence,
        Channel ? Channel : Client->ChannelID,
        World ? World : Client->WorldID,
        ChFlag1,
        ChFlag2,
        DungeonIdx,
        DungeonFlag,
        BasicLevel,
        Nation,
        OverlordLevel,
        MythRebirthCount,
        MythHolyPower,
        MythLevel
    );

    if (GuildID > 0) {
        BroadcastToGuild(Server, GuildID, NULL, Buf410);
    } else {
        SocketSend(Socket, Connection, Buf410);
    }
}

// Opcode 2072 (0x0818): Designate Guild Representative (Main Character) and restore BP to 10000
CLIENT_PROCEDURE_BINDING(OnGuildRepresentativeSet, C2S_GUILD_REPRESENTATIVE_SET, C2S_DATA_GUILD_REPRESENTATIVE_SET) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    (void)Packet;

    UInt8 ResultCode = 1;
    UInt32 GuildID = EnsureGuildID(Client);

#ifdef CABAL_DATABASE_POSTGRESQL
    if (GuildID > 0 && Client->CharacterID > 0 && MailConnectionReady()) {
        Char ParamCid[16], ParamGid[16], ParamNow[32];
        snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterID);
        snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
        snprintf(ParamNow, sizeof(ParamNow), "%lld", (long long)time(NULL));

        const Char* LookupParams[] = { ParamCid, ParamGid };
        PGresult* CharRes = PQexecParams(MailConnection,
            "SELECT c.account_id FROM characters c "
            "JOIN guild_members gm ON gm.character_id = c.id "
            "WHERE c.id = $1::int AND gm.guild_id = $2::int LIMIT 1",
            2, NULL, LookupParams, NULL, NULL, 0);

        if (CharRes && PQresultStatus(CharRes) == PGRES_TUPLES_OK && PQntuples(CharRes) == 1) {
            Int32 AccountID = atoi(PQgetvalue(CharRes, 0, 0));
            PQclear(CharRes);

            if (AccountID > 0) {
                Char ParamAid[16];
                snprintf(ParamAid, sizeof(ParamAid), "%d", AccountID);
                const Char* UpsertParams[] = { ParamAid, ParamCid, ParamGid, ParamNow };
                PGresult* UpRes = PQexecParams(MailConnection,
                    "INSERT INTO account_guild_representative "
                    "(account_id, character_id, guild_id, current_bp, bp_updated_at, updated_at) "
                    "VALUES ($1::int, $2::int, $3::int, 10000, $4::bigint, now()) "
                    "ON CONFLICT (account_id) DO UPDATE SET "
                    "character_id = EXCLUDED.character_id, guild_id = EXCLUDED.guild_id, "
                    "current_bp = 10000, bp_updated_at = EXCLUDED.bp_updated_at, updated_at = now()",
                    4, NULL, UpsertParams, NULL, NULL, 0);

                Bool Ok = UpRes && PQresultStatus(UpRes) == PGRES_COMMAND_OK;
                if (UpRes) PQclear(UpRes);

                if (Ok) {
                    const Char* TsParams[] = { ParamGid };
                    PGresult* TsRes = PQexecParams(MailConnection,
                        "INSERT INTO guild_treasure_state (guild_id) VALUES ($1::int) ON CONFLICT DO NOTHING",
                        1, NULL, TsParams, NULL, NULL, 0);
                    if (TsRes) PQclear(TsRes);

                    NotifyGuildRepChanged(MailConnection, AccountID);
                    ResultCode = 0;
                    LogMessageFormat(LOG_LEVEL_INFO,
                        "Guild representative set: account=%d character=%d guild=%u bp=10000",
                        AccountID, Client->CharacterID, GuildID);
                }
            }
        } else {
            if (CharRes) PQclear(CharRes);
        }
    }
#else
    (void)GuildID;
#endif

    UInt8 Buf2072[7] = { 0 };
    UInt16 Magic = 0xb7e2, Len2072 = 7, Cmd2072 = S2C_GUILD_REPRESENTATIVE_SET;
    memcpy(Buf2072, &Magic, 2);
    memcpy(Buf2072 + 2, &Len2072, 2);
    memcpy(Buf2072 + 4, &Cmd2072, 2);
    Buf2072[6] = ResultCode;
    SocketSend(Socket, Connection, Buf2072);
}

static UInt32 GuildLoadCharacterIndex(Int32 CharacterID) {
    UInt32 CharacterIndex = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (CharacterID > 0 && MailConnectionReady()) {
        Char ParamCid[16];
        snprintf(ParamCid, sizeof(ParamCid), "%d", CharacterID);
        const Char* Params[] = { ParamCid };
        PGresult* Res = PQexecParams(MailConnection,
            "SELECT COALESCE(\"index\", 0) FROM characters WHERE id = $1::int LIMIT 1",
            1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
            UInt32 Slot = (UInt32)strtoull(PQgetvalue(Res, 0, 0), NULL, 10);
            CharacterIndex = (UInt32)CharacterID * 16U + (Slot & 0xFU);
        }
        if (Res) PQclear(Res);
    }
#else
    (void)CharacterID;
#endif
    return CharacterIndex;
}

static Bool GuildLoadTreasureGradeState(
    UInt32 GuildID,
    UInt32* OutGrade,
    UInt64* OutExp,
    UInt32* OutGoldBoxPoints
) {
    UInt32 Grade = 1;
    UInt64 TreasureExp = 0;
    UInt32 GoldBoxPoints = 0;
    Bool Found = false;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (GuildID > 0 && MailConnectionReady()) {
        Char ParamGid[16];
        snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
        const Char* Params[] = { ParamGid };
        PGresult* Res = PQexecParams(MailConnection,
            "SELECT grade, treasure_exp, gold_box_points FROM guild_treasure_state WHERE guild_id = $1::int LIMIT 1",
            1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
            Grade = (UInt32)strtoull(PQgetvalue(Res, 0, 0), NULL, 10);
            TreasureExp = (UInt64)strtoull(PQgetvalue(Res, 0, 1), NULL, 10);
            GoldBoxPoints = (UInt32)strtoull(PQgetvalue(Res, 0, 2), NULL, 10);
            if (Grade < 1) Grade = 1;
            Found = true;
        }
        if (Res) PQclear(Res);
    }
#else
    (void)GuildID;
#endif
    if (OutGrade) *OutGrade = Grade;
    if (OutExp) *OutExp = TreasureExp;
    if (OutGoldBoxPoints) *OutGoldBoxPoints = GoldBoxPoints;
    return Found;
}

static Bool GuildBuildTreasureWeeklyRank(UInt32 GuildID, UInt8* OutBuf, size_t OutCap, UInt16* OutLen) {
    if (!OutBuf || OutCap < 10) return false;
    memset(OutBuf, 0, OutCap);

    Int32 Count = 0;
#ifdef CABAL_DATABASE_POSTGRESQL
    if (GuildID > 0 && MailConnectionReady()) {
        Char ParamGid[16];
        snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
        const Char* Params[] = { ParamGid };
        PGresult* Res = PQexecParams(MailConnection,
            "SELECT b.creator_character_id, COALESCE(c.\"index\", 0), COALESCE(SUM(b.gold_box_points), 0)::bigint "
            "FROM guild_treasure_boxes b "
            "JOIN characters c ON c.id = b.creator_character_id "
            "WHERE b.guild_id = $1::int "
            "  AND b.created_time >= floor(extract(epoch FROM date_trunc('week', statement_timestamp() - interval '30 minutes') + interval '30 minutes'))::bigint "
            "GROUP BY b.creator_character_id, c.\"index\" "
            "HAVING SUM(b.gold_box_points) > 0 "
            "ORDER BY SUM(b.gold_box_points) DESC, b.creator_character_id ASC",
            1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK) {
            Int32 MaxCount = (Int32)((OutCap - 10) / 16);
            Int32 Rows = PQntuples(Res);
            if (Rows > MaxCount) Rows = MaxCount;
            for (Int32 Index = 0; Index < Rows; Index++) {
                Int32 CharID = atoi(PQgetvalue(Res, Index, 0));
                UInt32 CharSlot = (UInt32)strtoull(PQgetvalue(Res, Index, 1), NULL, 10);
                UInt64 RawScore = strtoull(PQgetvalue(Res, Index, 2), NULL, 10);
                UInt32 CharIndex = (UInt32)CharID * 16U + (CharSlot & 0xFU);
                UInt32 Rank = (UInt32)(Index + 1);
                UInt32 Score = RawScore > (UInt64)UINT32_MAX ? UINT32_MAX : (UInt32)RawScore;
                UInt8* Entry = OutBuf + 10 + (size_t)Index * 16;
                memcpy(Entry + 0x00, &GuildID, 4);
                memcpy(Entry + 0x04, &CharIndex, 4);
                memcpy(Entry + 0x08, &Score, 4);
                memcpy(Entry + 0x0C, &Rank, 4);
                Count++;
            }
        }
        if (Res) PQclear(Res);
    }
#else
    (void)GuildID;
#endif

    UInt16 Magic = 0xb7e2, Len2076 = (UInt16)(10 + Count * 16), Cmd2076 = S2C_MESSENGER_2076;
    memcpy(OutBuf + 0, &Magic, 2);
    memcpy(OutBuf + 2, &Len2076, 2);
    memcpy(OutBuf + 4, &Cmd2076, 2);
    memcpy(OutBuf + 6, &Count, 4);
    if (OutLen) *OutLen = Len2076;
    return true;
}

Void GuildSendTreasureWeeklyRank(ClientContextRef Client, SocketRef Socket, SocketConnectionRef Connection) {
    if (!Client || !Socket || !Connection) return;
    UInt32 GuildID = EnsureGuildID(Client);
    UInt8 Buf2076[4096];
    if (GuildBuildTreasureWeeklyRank(GuildID, Buf2076, sizeof(Buf2076), NULL)) {
        SocketSend(Socket, Connection, Buf2076);
    }
}

// Opcode 2073 (0x0819): Query Guild Treasure Grade Info
CLIENT_PROCEDURE_BINDING(OnGuildTreasureGradeInfo, C2S_GUILD_TREASURE_GRADE_INFO, C2S_DATA_GUILD_TREASURE_GRADE_INFO) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    (void)Packet;

    UInt32 Grade = 1;
    UInt64 TreasureExp = 0;
    UInt32 GoldBoxPoints = 0;
    UInt32 GuildID = EnsureGuildID(Client);
    GuildLoadTreasureGradeState(GuildID, &Grade, &TreasureExp, &GoldBoxPoints);

    UInt8 Buf2073[22] = { 0 };
    UInt16 Magic = 0xb7e2, Len2073 = 22, Cmd2073 = S2C_GUILD_TREASURE_GRADE_INFO;
    memcpy(Buf2073, &Magic, 2);
    memcpy(Buf2073 + 2, &Len2073, 2);
    memcpy(Buf2073 + 4, &Cmd2073, 2);
    memcpy(Buf2073 + 0x06, &Grade, 4);
    memcpy(Buf2073 + 0x0A, &TreasureExp, 8);
    memcpy(Buf2073 + 0x12, &GoldBoxPoints, 4);
    SocketSend(Socket, Connection, Buf2073);
}

#ifdef CABAL_DATABASE_POSTGRESQL
#define GUILD_SEARCH_SELECT \
    "SELECT g.id, g.level, g.name, c.name, EXTRACT(EPOCH FROM g.created_at)::bigint, c.nation, " \
    "       (SELECT COUNT(*) + 1 FROM guilds o WHERE o.guild_points > g.guild_points)::int " \
    "FROM guilds g JOIN characters c ON c.id = g.master_character_id "

static Void GuildFillSearchRecord(PGresult* Res, Int32 Row, S2C_DATA_GUILD_SEARCH_RECORD* Rec) {
    memset(Rec, 0, sizeof(*Rec));
    Rec->GuildID = (UInt32)strtoul(PQgetvalue(Res, Row, 0), NULL, 10);
    Rec->Level = (UInt32)strtoul(PQgetvalue(Res, Row, 1), NULL, 10);
    strncpy(Rec->GuildName, PQgetvalue(Res, Row, 2), sizeof(Rec->GuildName) - 1);
    strncpy(Rec->MasterName, PQgetvalue(Res, Row, 3), sizeof(Rec->MasterName) - 1);
    Rec->CreatedDate = (UInt64)strtoull(PQgetvalue(Res, Row, 4), NULL, 10);
    Rec->Nation = (UInt8)atoi(PQgetvalue(Res, Row, 5));
    Rec->Ranking = (UInt32)strtoul(PQgetvalue(Res, Row, 6), NULL, 10);
}
#endif

// Every guild by ranking (the client keeps at most 100). Also pushed after the messenger login because the client does not ask
// for the list when the Search tab opens (official capture 20261124-134726 has no request before a typed search).
Void GuildSendSearchList(SocketRef Socket, SocketConnectionRef Connection) {
    UInt16 Magic = 0xb7e2;
    UInt16 S2CCmd = S2C_GUILD_SEARCH_USING_COND;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    PGresult* Res = PQexec(MailConnection, GUILD_SEARCH_SELECT "ORDER BY g.guild_points DESC, g.id ASC LIMIT 100");

    Int32 Count = (Res && PQresultStatus(Res) == PGRES_TUPLES_OK) ? PQntuples(Res) : 0;
    UInt16 PacketLen = 9 + (UInt16)Count * sizeof(S2C_DATA_GUILD_SEARCH_RECORD);
    UInt8* Buffer = (UInt8*)calloc(1, PacketLen);
    if (!Buffer) {
        if (Res) PQclear(Res);
        return;
    }

    memcpy(Buffer, &Magic, 2);
    memcpy(Buffer + 2, &PacketLen, 2);
    memcpy(Buffer + 4, &S2CCmd, 2);
    Buffer[6] = 0; // Result = OK
    UInt16 CountWord = (UInt16)Count;
    memcpy(Buffer + 7, &CountWord, 2);

    for (Int32 i = 0; i < Count; i++) {
        GuildFillSearchRecord(Res, i,
            (S2C_DATA_GUILD_SEARCH_RECORD*)(Buffer + 9 + i * sizeof(S2C_DATA_GUILD_SEARCH_RECORD)));
    }
    if (Res) PQclear(Res);

    SocketSend(Socket, Connection, Buffer);
    free(Buffer);
#else
    UInt8 Empty[9] = { 0 };
    memcpy(Empty, &Magic, 2);
    UInt16 Len = 9;
    memcpy(Empty + 2, &Len, 2);
    memcpy(Empty + 4, &S2CCmd, 2);
    SocketSend(Socket, Connection, Empty);
#endif
}

// Opcode 2028: Search Guild Using Conditions
CLIENT_PROCEDURE_BINDING(OnGuildSearchUsingCond, C2S_GUILD_SEARCH_USING_COND, C2S_DATA_GUILD_SEARCH_USING_COND) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    (void)Packet;
    GuildSendSearchList(Socket, Connection);
}

// Opcode 2029: Search Guild Using Name
CLIENT_PROCEDURE_BINDING(OnGuildSearchUsingName, C2S_GUILD_SEARCH_USING_NAME, C2S_DATA_GUILD_SEARCH_USING_NAME) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt16 Magic = 0xb7e2;
    UInt16 S2CCmd = S2C_GUILD_SEARCH_USING_COND; // S2C 2028 is the official response opcode

    Char NamePattern[32] = { 0 };
    strncpy(NamePattern, Packet->NameWord, sizeof(Packet->NameWord));
    NamePattern[sizeof(Packet->NameWord)] = 0;
    for (Int32 i = (Int32)strlen(NamePattern) - 1; i >= 0 && (NamePattern[i] == ' ' || NamePattern[i] == '\t' || NamePattern[i] == '\r' || NamePattern[i] == '\n'); i--) {
        NamePattern[i] = 0;
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    PGresult* Res = NULL;
    if (strlen(NamePattern) == 0) {
        Res = PQexec(MailConnection, GUILD_SEARCH_SELECT "ORDER BY g.guild_points DESC, g.id ASC LIMIT 100");
    } else {
        Char Pattern[48];
        snprintf(Pattern, sizeof(Pattern), "%%%s%%", NamePattern);
        const Char* Params[] = { Pattern };
        Res = PQexecParams(MailConnection,
            GUILD_SEARCH_SELECT "WHERE g.name ILIKE $1::text ORDER BY g.guild_points DESC, g.id ASC LIMIT 100",
            1, NULL, Params, NULL, NULL, 0);
    }

    Int32 Count = (Res && PQresultStatus(Res) == PGRES_TUPLES_OK) ? PQntuples(Res) : 0;
    UInt16 PacketLen = 9 + (UInt16)Count * sizeof(S2C_DATA_GUILD_SEARCH_RECORD);
    UInt8* Buffer = (UInt8*)calloc(1, PacketLen);
    if (!Buffer) {
        if (Res) PQclear(Res);
        return;
    }

    memcpy(Buffer, &Magic, 2);
    memcpy(Buffer + 2, &PacketLen, 2);
    memcpy(Buffer + 4, &S2CCmd, 2);
    Buffer[6] = 0; // Result = OK
    UInt16 CountWord = (UInt16)Count;
    memcpy(Buffer + 7, &CountWord, 2);

    for (Int32 i = 0; i < Count; i++) {
        GuildFillSearchRecord(Res, i,
            (S2C_DATA_GUILD_SEARCH_RECORD*)(Buffer + 9 + i * sizeof(S2C_DATA_GUILD_SEARCH_RECORD)));
    }
    if (Res) PQclear(Res);

    SocketSend(Socket, Connection, Buffer);
    free(Buffer);
#else
    UInt8 Empty[9] = { 0 };
    memcpy(Empty, &Magic, 2);
    UInt16 Len = 9;
    memcpy(Empty + 2, &Len, 2);
    memcpy(Empty + 4, &S2CCmd, 2);
    SocketSend(Socket, Connection, Empty);
#endif
}

// Client checks this group permission bit before sending C2S 2025 (EP42 0x1407E3274 tests 0x800).
enum { GUILD_PERMISSION_MANAGE_APPLICANTS = 0x800 };

static Bool GuildClientCanManageApplicants(ClientContextRef Client, UInt32 GuildID) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!Client || GuildID == 0 || Client->CharacterID <= 0 || !MailConnectionReady()) return false;
    Char ParamGid[16], ParamCid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterID);
    const Char* Params[] = { ParamGid, ParamCid };
    Char ParamBit[16];
    snprintf(ParamBit, sizeof(ParamBit), "%d", GUILD_PERMISSION_MANAGE_APPLICANTS);
    const Char* AllParams[] = { Params[0], Params[1], ParamBit };
    PGresult* Res = PQexecParams(MailConnection,
        "SELECT 1 FROM guild_members gm "
        "JOIN guilds g ON g.id = gm.guild_id "
        "LEFT JOIN guild_groups gg ON gg.guild_id = gm.guild_id AND gg.group_index = gm.group_index "
        "WHERE gm.guild_id = $1::int AND gm.character_id = $2::int "
        "  AND (g.master_character_id = gm.character_id OR (COALESCE(gg.permissions, 0) & $3::int) <> 0) "
        "LIMIT 1",
        3, NULL, AllParams, NULL, NULL, 0);
    Bool Allowed = Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1;
    if (Res) PQclear(Res);
    return Allowed;
#else
    (void)Client;
    (void)GuildID;
    return false;
#endif
}

#ifdef CABAL_DATABASE_POSTGRESQL
// Managers get the requests to their guild; a character without guild gets its own pending request (the client keeps a single
// record as "my request").
static UInt8* GuildBuildCandidateList(UInt32 GuildID, Int32 ApplicantID, UInt16* OutLength) {
    *OutLength = 0;
    if (!MailConnectionReady() || (GuildID == 0 && ApplicantID <= 0)) return NULL;

#define GUILD_CANDIDATE_SELECT \
    "SELECT ga.guild_id, ga.character_id, c.index, c.name, c.nation, " \
    "       CASE WHEN octet_length(c.character_data) >= 4 THEN " \
    "           get_byte(c.character_data, 0) + get_byte(c.character_data, 1) * 256 + " \
    "           get_byte(c.character_data, 2) * 65536 + get_byte(c.character_data, 3)::bigint * 16777216 " \
    "       ELSE 0 END, " \
    "       CASE WHEN octet_length(c.character_data) >= 5 THEN get_byte(c.character_data, 4) ELSE 1 END, " \
    "       EXTRACT(EPOCH FROM ga.created_at)::bigint, ga.message, " \
    "       g.level, mc.nation, " \
    "       (SELECT COUNT(*) FROM guild_members gm WHERE gm.guild_id = g.id)::int, " \
    "       g.name, mc.name, g.member_capacity, EXTRACT(EPOCH FROM g.created_at)::bigint " \
    "FROM guild_applicants ga " \
    "JOIN characters c ON c.id = ga.character_id " \
    "JOIN guilds g ON g.id = ga.guild_id " \
    "JOIN characters mc ON mc.id = g.master_character_id "

    Char Param[16];
    snprintf(Param, sizeof(Param), "%d", GuildID ? (Int32)GuildID : ApplicantID);
    const Char* Params[] = { Param };
    PGresult* Res = PQexecParams(MailConnection,
        GuildID
            ? GUILD_CANDIDATE_SELECT "WHERE ga.guild_id = $1::int ORDER BY ga.created_at DESC LIMIT 50"
            : GUILD_CANDIDATE_SELECT "WHERE ga.character_id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0);

    Int32 Count = (Res && PQresultStatus(Res) == PGRES_TUPLES_OK) ? PQntuples(Res) : 0;
    UInt16 PacketLen = (UInt16)(8 + Count * sizeof(S2C_DATA_GUILD_CANDIDATE_RECORD));
    UInt8* Buffer = (UInt8*)calloc(1, PacketLen);
    if (!Buffer) {
        if (Res) PQclear(Res);
        return NULL;
    }

    UInt16 Magic = 0xb7e2, Command = S2C_GUILD_CANDIDATE_LIST, CountWord = (UInt16)Count;
    memcpy(Buffer, &Magic, 2);
    memcpy(Buffer + 2, &PacketLen, 2);
    memcpy(Buffer + 4, &Command, 2);
    memcpy(Buffer + 6, &CountWord, 2);

    for (Int32 Row = 0; Row < Count; Row++) {
        S2C_DATA_GUILD_CANDIDATE_RECORD* Rec =
            (S2C_DATA_GUILD_CANDIDATE_RECORD*)(Buffer + 8 + Row * sizeof(S2C_DATA_GUILD_CANDIDATE_RECORD));
        Int32 CharacterID = atoi(PQgetvalue(Res, Row, 1));
        UInt32 Slot = (UInt32)atoi(PQgetvalue(Res, Row, 2));
        UInt32 Style = (UInt32)strtoul(PQgetvalue(Res, Row, 5), NULL, 10);
        UInt64 ApplyTime = (UInt64)strtoull(PQgetvalue(Res, Row, 7), NULL, 10);

        Rec->GuildID = (UInt32)strtoul(PQgetvalue(Res, Row, 0), NULL, 10);
        Rec->CharacterIndex = (UInt32)CharacterID * 16U + (Slot & 0xFU);
        strncpy(Rec->CharacterName, PQgetvalue(Res, Row, 3), sizeof(Rec->CharacterName) - 1);
        Rec->Style = Style;
        Rec->Nation = (UInt8)atoi(PQgetvalue(Res, Row, 4));
        Rec->Gender = (UInt8)((Style >> 7) & 1);
        Rec->ApplyTime = ApplyTime;
        Rec->Level = (UInt8)atoi(PQgetvalue(Res, Row, 6));
        strncpy(Rec->Message, PQgetvalue(Res, Row, 8), sizeof(Rec->Message) - 1);
        Rec->GuildApplyTime = ApplyTime;
        Rec->GuildLevel = (UInt32)strtoul(PQgetvalue(Res, Row, 9), NULL, 10);
        Rec->GuildNation = (UInt8)atoi(PQgetvalue(Res, Row, 10));
        Rec->GuildMemberCount = (UInt32)strtoul(PQgetvalue(Res, Row, 11), NULL, 10);
        strncpy(Rec->GuildName, PQgetvalue(Res, Row, 12), sizeof(Rec->GuildName) - 1);
        strncpy(Rec->MasterName, PQgetvalue(Res, Row, 13), sizeof(Rec->MasterName) - 1);
        Rec->GuildMemberCapacity = (UInt32)strtoul(PQgetvalue(Res, Row, 14), NULL, 10);
        Rec->GuildCreatedAt = (UInt64)strtoull(PQgetvalue(Res, Row, 15), NULL, 10);
    }
    if (Res) PQclear(Res);
    *OutLength = PacketLen;
    return Buffer;
}
#endif

static Void GuildSendCandidateList(ServerContextRef Server, SocketConnectionRef Connection, ClientContextRef Client) {
    UInt32 GuildID = EnsureGuildID(Client);
    Client->GuildCandidatesRequested = true;
#ifdef CABAL_DATABASE_POSTGRESQL
    // Members without the permission see an empty list, like the client expects when the bit is missing.
    Bool Manager = GuildID > 0 && GuildClientCanManageApplicants(Client, GuildID);
    UInt16 Length = 0;
    UInt8* Buffer = GuildID > 0
        ? (Manager ? GuildBuildCandidateList(GuildID, 0, &Length) : NULL)
        : GuildBuildCandidateList(0, Client->CharacterID, &Length);
    if (Buffer) {
        SocketSend(Server->ClientSocket, Connection, Buffer);
        free(Buffer);
        return;
    }
#endif
    UInt8 Empty[8] = { 0 };
    UInt16 Magic = 0xb7e2, Len = 8, Command = S2C_GUILD_CANDIDATE_LIST;
    memcpy(Empty, &Magic, 2);
    memcpy(Empty + 2, &Len, 2);
    memcpy(Empty + 4, &Command, 2);
    SocketSend(Server->ClientSocket, Connection, Empty);
}

// Opcode 2023: Guild Candidate List
CLIENT_PROCEDURE_BINDING(OnGuildCandidateList, C2S_GUILD_CANDIDATE_LIST, C2S_DATA_GUILD_CANDIDATE_LIST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
    (void)Packet;
    GuildSendCandidateList(Server, Connection, Client);
}

static Void GuildRefreshCandidateLists(ServerContextRef Server, UInt32 GuildID) {
    if (!Server || !Server->ClientSocket || GuildID == 0) return;
    for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
        SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
        if (!Connection || (Connection->Flags & SOCKET_CONNECTION_FLAGS_DISCONNECTED)) continue;
        ClientContextRef Client = (ClientContextRef)Connection->Userdata;
        if (!Client || !(Client->Flags & CLIENT_FLAGS_AUTHENTICATED) || !Client->GuildCandidatesRequested) continue;
        // Applicants without guild also refresh: their own request may have been accepted, refused or removed.
        if (Client->GuildID != GuildID && Client->GuildID != 0) continue;
        GuildSendCandidateList(Server, Connection, Client);
    }
}

// Opcode 2024: Guild Join Request
CLIENT_PROCEDURE_BINDING(OnGuildJoinRequest, C2S_GUILD_JOIN_REQUEST, C2S_DATA_GUILD_JOIN_REQUEST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 TargetGuildID = Packet->GuildID;
    UInt16 Magic = 0xb7e2, S2CCmd = S2C_GUILD_JOIN_REQUEST;
    UInt8 Buf2024[11] = { 0 };
    UInt16 Len2024 = 11;
    memcpy(Buf2024, &Magic, 2);
    memcpy(Buf2024 + 2, &Len2024, 2);
    memcpy(Buf2024 + 4, &S2CCmd, 2);
    memcpy(Buf2024 + 6, &TargetGuildID, 4);

    if (Client->GuildID > 0) {
        Buf2024[10] = 1; // Error: already in guild
        SocketSend(Socket, Connection, Buf2024);
        return;
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamCid[16], MsgBuf[241] = { 0 };
    snprintf(ParamGid, sizeof(ParamGid), "%u", TargetGuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterID);
    strncpy(MsgBuf, Packet->Message, sizeof(Packet->Message));
    MsgBuf[sizeof(Packet->Message)] = 0;

    const Char* Params[] = { ParamGid, ParamCid, MsgBuf };

    // The database skips the row when the character is already a member (0073), so success requires an affected row.
    PGresult* Ins = PQexecParams(MailConnection,
        "INSERT INTO guild_applicants(guild_id, character_id, message, created_at) "
        "SELECT $1::int, $2::int, $3::text, now() "
        "WHERE EXISTS (SELECT 1 FROM guilds WHERE id = $1::int) "
        "  AND NOT EXISTS (SELECT 1 FROM guild_members WHERE character_id = $2::int) "
        "ON CONFLICT (character_id) DO UPDATE SET guild_id = $1::int, message = $3::text, created_at = now()",
        3, NULL, Params, NULL, NULL, 0);

    Bool Ok = Ins && PQresultStatus(Ins) == PGRES_COMMAND_OK && atoi(PQcmdTuples(Ins)) == 1;
    if (Ins) PQclear(Ins);

    Buf2024[10] = Ok ? 0 : 1;
    SocketSend(Socket, Connection, Buf2024);
#endif
}

// Opcode 2025: Guild Join Response
CLIENT_PROCEDURE_BINDING(OnGuildJoinResponse, C2S_GUILD_JOIN_RESPONSE, C2S_DATA_GUILD_JOIN_RESPONSE) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = EnsureGuildID(Client);
    UInt32 CandidateCharIndex = Packet->CandidateCharID;
    UInt8 Accept = Packet->Accept;
    Int32 CandidateCharID = (Int32)(CandidateCharIndex / 16U);
    if (CandidateCharID == 0) CandidateCharID = (Int32)CandidateCharIndex;

    UInt16 Magic = 0xb7e2, S2CCmd = S2C_GUILD_JOIN_RESPONSE;
    UInt8 Buf2025[11] = { 0 };
    UInt16 Len2025 = 11;
    memcpy(Buf2025, &Magic, 2);
    memcpy(Buf2025 + 2, &Len2025, 2);
    memcpy(Buf2025 + 4, &S2CCmd, 2);
    memcpy(Buf2025 + 6, &CandidateCharIndex, 4);

    if (GuildID == 0) {
        Buf2025[10] = 1;
        SocketSend(Socket, Connection, Buf2025);
        return;
    }

#ifdef CABAL_DATABASE_POSTGRESQL
    if (!MailConnectionReady()) return;

    Char ParamGid[16], ParamCid[16];
    snprintf(ParamGid, sizeof(ParamGid), "%u", GuildID);
    snprintf(ParamCid, sizeof(ParamCid), "%d", CandidateCharID);
    const Char* DelParams[] = { ParamCid };
    const Char* GuildParams[] = { ParamGid, ParamCid };

    if (!GuildClientCanManageApplicants(Client, GuildID)) {
        Buf2025[10] = 1;
        SocketSend(Socket, Connection, Buf2025);
        return;
    }

    if (!Accept) {
        PGresult* Del = PQexecParams(MailConnection,
            "DELETE FROM guild_applicants WHERE guild_id = $1::int AND character_id = $2::int",
            2, NULL, GuildParams, NULL, NULL, 0);
        Bool Removed = Del && PQresultStatus(Del) == PGRES_COMMAND_OK && atoi(PQcmdTuples(Del)) == 1;
        if (Del) PQclear(Del);
        Buf2025[10] = Removed ? 0 : 1;
        SocketSend(Socket, Connection, Buf2025);
        return;
    }

    PGresult* AcceptResult = PQexecParams(MailConnection,
        "SELECT guild_accept_applicant($1::int, $2::int)",
        2, NULL, GuildParams, NULL, NULL, 0);
    Int32 AcceptCode = -1;
    if (AcceptResult && PQresultStatus(AcceptResult) == PGRES_TUPLES_OK && PQntuples(AcceptResult) == 1) {
        AcceptCode = atoi(PQgetvalue(AcceptResult, 0, 0));
    }
    if (AcceptResult) PQclear(AcceptResult);

    if (AcceptCode != 0) {
        LogMessageFormat(LOG_LEVEL_CONNECTION, "Guild request not accepted: guild=%u candidate=%d actor=%d code=%d",
            GuildID, CandidateCharID, Client->CharacterID, AcceptCode);
        Buf2025[10] = 1;
        SocketSend(Socket, Connection, Buf2025);
        return;
    }

    Buf2025[10] = 0;
    SocketSend(Socket, Connection, Buf2025);

    SocketConnectionRef CandConn = NULL;
    ClientContextRef CandClient = NULL;
    for (Int32 i = 0; i < Server->ClientSocket->Connections.Count; i++) {
        SocketConnectionRef Conn = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, i);
        ClientContextRef Other = Conn ? (ClientContextRef)Conn->Userdata : NULL;
        if (Other && (Other->CharacterID == CandidateCharID || Other->CharacterIndex == CandidateCharIndex)) {
            CandConn = Conn;
            CandClient = Other;
            break;
        }
    }

    Int32 CandidateAccountID = 0;
    if (CandClient) {
        CandClient->GuildID = GuildID;
        CandidateAccountID = CandClient->AccountID;

        UInt8 Buf423[11] = { 0 };
        UInt16 Len423 = 11, Cmd423 = 423;
        memcpy(Buf423, &Magic, 2); memcpy(Buf423 + 2, &Len423, 2); memcpy(Buf423 + 4, &Cmd423, 2);
        memcpy(Buf423 + 0x06, &GuildID, 4);
        Buf423[0x0a] = 0;
        SocketSend(Socket, CandConn, Buf423);
    } else {
        PGresult* AcctRes = PQexecParams(MailConnection,
            "SELECT account_id FROM characters WHERE id = $1::int LIMIT 1",
            1, NULL, DelParams, NULL, NULL, 0);
        if (AcctRes && PQresultStatus(AcctRes) == PGRES_TUPLES_OK && PQntuples(AcctRes) == 1) {
            CandidateAccountID = atoi(PQgetvalue(AcctRes, 0, 0));
        }
        if (AcctRes) PQclear(AcctRes);
    }

    GuildMemberWireInfo Info = { 0 };
    Char NameBuf[32] = { 0 };
    if (!LoadCharacterGuildStats(CandidateCharID, &Info, NameBuf, sizeof(NameBuf))) {
        Info.CharacterIndex = CandidateCharIndex;
        Info.BasicLevel = 1;
        Info.WorldID = 1;
    }
    Info.GroupIndex = 3;
    Info.Presence = CandClient ? GUILD_PRESENCE_ONLINE : GUILD_PRESENCE_OFFLINE;
    Info.ChatID = (CandConn && CandConn->ID > 0) ? (UInt32)CandConn->ID : 1U;
    Info.ServerID = CandClient ? CandClient->ServerID : 1;
    Info.ChannelID = CandClient ? CandClient->ChannelID : 1;
    if (CandClient && CandClient->WorldID > 0) Info.WorldID = CandClient->WorldID;

    UInt8 Buf425[256] = { 0 };
    if (GuildWriteMemberJoined425(Buf425, sizeof(Buf425), GuildID, &Info) > 0) {
        BroadcastToGuild(Server, GuildID, NULL, Buf425);
    }

    if (CandidateAccountID > 0) {
        NotifyGuildRepChanged(MailConnection, CandidateAccountID);
    }
#endif
}

// Opcode 2026: Guild Join Cancel
CLIENT_PROCEDURE_BINDING(OnGuildJoinCancel, C2S_GUILD_JOIN_CANCEL, C2S_DATA_GUILD_JOIN_CANCEL) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt32 GuildID = Packet->GuildID;
    UInt16 Magic = 0xb7e2, S2CCmd = S2C_GUILD_JOIN_CANCEL;
    UInt8 Buf2026[11] = { 0 };
    UInt16 Len2026 = 11;
    memcpy(Buf2026, &Magic, 2);
    memcpy(Buf2026 + 2, &Len2026, 2);
    memcpy(Buf2026 + 4, &S2CCmd, 2);
    Buf2026[6] = 0; // Result = OK
    memcpy(Buf2026 + 7, &GuildID, 4);

#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady()) {
        Char ParamCid[16];
        snprintf(ParamCid, sizeof(ParamCid), "%d", Client->CharacterID);
        const Char* Params[] = { ParamCid };
        PGresult* Del = PQexecParams(MailConnection,
            "DELETE FROM guild_applicants WHERE character_id = $1::int",
            1, NULL, Params, NULL, NULL, 0);
        if (Del) PQclear(Del);
    }
#endif

    SocketSend(Socket, Connection, Buf2026);
}

// Opcode 2030: Guild Search Detail Info
CLIENT_PROCEDURE_BINDING(OnGuildSearchDetailInfo, C2S_GUILD_SEARCH_DETAILINFO, C2S_DATA_GUILD_SEARCH_DETAILINFO) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    // EP42 receiver 0x1408862BC: 7 guild id, 15 master style, 19/20 level limit, 21 master level (inferred), 25/29 interest and
    // play time (inferred), 33 master name[17], 50 members, 54 capacity, 58 created (u64), 66 guild name[21], 90 introduction[241].
    UInt16 Magic = 0xb7e2, Len = 331, Cmd = S2C_GUILD_SEARCH_DETAILINFO;
    UInt8 Buf331[331] = { 0 };
    memcpy(Buf331, &Magic, 2);
    memcpy(Buf331 + 2, &Len, 2);
    memcpy(Buf331 + 4, &Cmd, 2);
    Buf331[6] = 1;

#ifdef CABAL_DATABASE_POSTGRESQL
    if (MailConnectionReady() && Packet->GuildID > 0) {
        Char Param[16];
        snprintf(Param, sizeof(Param), "%u", Packet->GuildID);
        const Char* Params[] = { Param };
        PGresult* Res = PQexecParams(MailConnection,
            "SELECT g.id, mc.id * 16 + mc.index, "
            "       CASE WHEN octet_length(mc.character_data) >= 4 THEN "
            "           get_byte(mc.character_data, 0) + get_byte(mc.character_data, 1) * 256 + "
            "           get_byte(mc.character_data, 2) * 65536 + get_byte(mc.character_data, 3)::bigint * 16777216 "
            "       ELSE 0 END, "
            "       mc.nation, "
            "       CASE WHEN octet_length(mc.character_data) >= 5 THEN get_byte(mc.character_data, 4) ELSE 1 END, "
            "       mc.name, (SELECT COUNT(*) FROM guild_members gm WHERE gm.guild_id = g.id)::int, "
            "       g.member_capacity, EXTRACT(EPOCH FROM g.created_at)::bigint, g.name, g.introduction "
            "FROM guilds g JOIN characters mc ON mc.id = g.master_character_id WHERE g.id = $1::int",
            1, NULL, Params, NULL, NULL, 0);
        if (Res && PQresultStatus(Res) == PGRES_TUPLES_OK && PQntuples(Res) == 1) {
            UInt32 GuildID = (UInt32)strtoul(PQgetvalue(Res, 0, 0), NULL, 10);
            UInt32 MasterIndex = (UInt32)strtoul(PQgetvalue(Res, 0, 1), NULL, 10);
            UInt32 MasterStyle = GuildPackMemberStyle((UInt32)strtoul(PQgetvalue(Res, 0, 2), NULL, 10),
                (UInt8)atoi(PQgetvalue(Res, 0, 3)));
            UInt32 MasterLevel = (UInt32)strtoul(PQgetvalue(Res, 0, 4), NULL, 10);
            UInt32 Members = (UInt32)strtoul(PQgetvalue(Res, 0, 6), NULL, 10);
            UInt32 Capacity = (UInt32)strtoul(PQgetvalue(Res, 0, 7), NULL, 10);
            UInt64 Created = (UInt64)strtoull(PQgetvalue(Res, 0, 8), NULL, 10);
            Buf331[6] = 0;
            memcpy(Buf331 + 7, &GuildID, 4);
            memcpy(Buf331 + 11, &MasterIndex, 4);
            memcpy(Buf331 + 15, &MasterStyle, 4);
            memcpy(Buf331 + 21, &MasterLevel, 4);
            strncpy((Char*)Buf331 + 33, PQgetvalue(Res, 0, 5), 16);
            memcpy(Buf331 + 50, &Members, 4);
            memcpy(Buf331 + 54, &Capacity, 4);
            memcpy(Buf331 + 58, &Created, 8);
            strncpy((Char*)Buf331 + 66, PQgetvalue(Res, 0, 9), 20);
            strncpy((Char*)Buf331 + 90, PQgetvalue(Res, 0, 10), 240);
        }
        if (Res) PQclear(Res);
    }
#endif
    SocketSend(Socket, Connection, Buf331);
}

// Opcode 2031: Guild Dungeon List
CLIENT_PROCEDURE_BINDING(OnGuildDungeonList, C2S_GUILD_DUNGEON_LIST, C2S_DATA_GUILD_DUNGEON_LIST) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt16 Magic = 0xb7e2, Len = 2017, Cmd = S2C_GUILD_DUNGEON_LIST;
    UInt8* Buf = (UInt8*)calloc(1, Len);
    if (!Buf) return;
    memcpy(Buf, &Magic, 2);
    memcpy(Buf + 2, &Len, 2);
    memcpy(Buf + 4, &Cmd, 2);
    SocketSend(Socket, Connection, Buf);
    free(Buf);
}

// Opcode 2077: Guild Member Memo Get
CLIENT_PROCEDURE_BINDING(OnGuildMemberMemoGet, C2S_GUILD_MEMBER_MEMO_GET, C2S_DATA_GUILD_MEMBER_MEMO_GET) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);

    UInt16 Magic = 0xb7e2, Len = 17712, Cmd = S2C_GUILD_MEMBER_MEMO_GET;
    UInt8* Buf = (UInt8*)calloc(1, Len);
    if (!Buf) return;
    memcpy(Buf, &Magic, 2);
    memcpy(Buf + 2, &Len, 2);
    memcpy(Buf + 4, &Cmd, 2);
    SocketSend(Socket, Connection, Buf);
    free(Buf);
}

// Opcode 2078: Guild Member Memo Set
CLIENT_PROCEDURE_BINDING(OnGuildMemberMemoSet, C2S_GUILD_MEMBER_MEMO_SET, C2S_DATA_GUILD_MEMBER_MEMO_SET) {
    if (!(Client->Flags & CLIENT_FLAGS_AUTHENTICATED)) return SocketDisconnect(Socket, Connection);
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* GuildListenConnection = NULL;
static Timestamp GuildListenRetryAt = 0;

static Bool GuildBuildExInfo502(UInt32 GuildID, UInt8 Out[GUILD_EXINFO_502_LENGTH]) {
    if (GuildID == 0 || !MailConnectionReady()) return false;

    Char Param[16];
    snprintf(Param, sizeof(Param), "%u", GuildID);
    const Char* Params[] = { Param };
    PGresult* Result = PQexecParams(MailConnection,
        "SELECT g.level, g.guild_points, "
        "       GREATEST(g.member_capacity, COALESCE(cur_rule.member_capacity, g.member_capacity)), "
        "       EXTRACT(EPOCH FROM g.created_at)::bigint, "
        "       COALESCE(next_rule.point_threshold, cur_rule.point_threshold, 0) "
        "FROM guilds g "
        "LEFT JOIN guild_promotion_rules cur_rule ON cur_rule.target_level = g.level "
        "LEFT JOIN guild_promotion_rules next_rule ON next_rule.target_level = g.level + 1 "
        "WHERE g.id = $1::int LIMIT 1",
        1, NULL, Params, NULL, NULL, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_TUPLES_OK && PQntuples(Result) == 1;
    if (Ok) {
        UInt32 Level = (UInt32)strtoull(PQgetvalue(Result, 0, 0), NULL, 10);
        Int64 Points = strtoll(PQgetvalue(Result, 0, 1), NULL, 10);
        UInt32 Capacity = (UInt32)strtoull(PQgetvalue(Result, 0, 2), NULL, 10);
        UInt64 CreatedAt = (UInt64)strtoull(PQgetvalue(Result, 0, 3), NULL, 10);
        UInt64 NextPoints = (UInt64)strtoull(PQgetvalue(Result, 0, 4), NULL, 10);
        UInt32 Points32 = Points <= 0 ? 0 : (Points > (Int64)UINT32_MAX ? UINT32_MAX : (UInt32)Points);
        UInt32 Next32 = NextPoints > (UInt64)UINT32_MAX ? UINT32_MAX : (UInt32)NextPoints;
        GuildWriteExInfo502(Out, GuildID, Level, 0, Capacity, Points32, Next32, 1, 0, 0, CreatedAt);
    }
    if (Result) PQclear(Result);
    return Ok;
}

static Void GuildSendExInfoToOnlineMembers(ServerContextRef Server, UInt32 GuildID) {
    UInt8 Buf502[GUILD_EXINFO_502_LENGTH];
    if (!GuildBuildExInfo502(GuildID, Buf502)) return;
    BroadcastToGuild(Server, GuildID, NULL, Buf502);
}

static Void GuildBroadcastTreasureUpdate(ServerContextRef Server, UInt32 GuildID, Int32 CreatorCharID, UInt8 Category) {
    if (!Server || GuildID == 0) return;

    UInt32 Grade = 1;
    UInt64 TreasureExp = 0;
    UInt32 GoldBoxPoints = 0;
    GuildLoadTreasureGradeState(GuildID, &Grade, &TreasureExp, &GoldBoxPoints);

    UInt8 Buf2074[23] = { 0 };
    UInt16 Magic = 0xb7e2, Len2074 = 23, Cmd2074 = S2C_GUILD_TREASURE_GRADE_NFY;
    memcpy(Buf2074 + 0, &Magic, 2);
    memcpy(Buf2074 + 2, &Len2074, 2);
    memcpy(Buf2074 + 4, &Cmd2074, 2);
    memcpy(Buf2074 + 0x06, &Grade, 4);
    memcpy(Buf2074 + 0x0A, &TreasureExp, 8);
    memcpy(Buf2074 + 0x12, &GoldBoxPoints, 4);
    Buf2074[0x16] = 0;
    BroadcastToGuild(Server, GuildID, NULL, Buf2074);

    UInt32 CreatorCharIndex = GuildLoadCharacterIndex(CreatorCharID);
    if (CreatorCharIndex > 0) {
        UInt8 Buf2075[11] = { 0 };
        UInt16 Len2075 = 11, Cmd2075 = S2C_GUILD_TREASURE_CREATE_NFY;
        memcpy(Buf2075 + 0, &Magic, 2);
        memcpy(Buf2075 + 2, &Len2075, 2);
        memcpy(Buf2075 + 4, &Cmd2075, 2);
        memcpy(Buf2075 + 0x06, &CreatorCharIndex, 4);
        Buf2075[0x0A] = Category;
        BroadcastToGuild(Server, GuildID, NULL, Buf2075);
    }

    UInt8 Buf2076[4096];
    if (GuildBuildTreasureWeeklyRank(GuildID, Buf2076, sizeof(Buf2076), NULL)) {
        BroadcastToGuild(Server, GuildID, NULL, Buf2076);
    }
}

static Bool GuildListenConnectionReady(Timestamp Now) {
    if (GuildListenConnection && PQstatus(GuildListenConnection) == CONNECTION_OK) return true;
    if (GuildListenConnection) {
        PQfinish(GuildListenConnection);
        GuildListenConnection = NULL;
    }
    if (Now < GuildListenRetryAt) return false;
    GuildListenRetryAt = Now + 5000;

    GuildListenConnection = ServerOptionsConnectDatabase("cabal-chat-guild-listen");
    if (!GuildListenConnection || PQstatus(GuildListenConnection) != CONNECTION_OK) {
        if (GuildListenConnection) PQfinish(GuildListenConnection);
        GuildListenConnection = NULL;
        return false;
    }
    PGresult* Result = PQexec(GuildListenConnection, "LISTEN guild_changed; LISTEN guild_applicants_changed; LISTEN guild_treasure_changed");
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    if (Result) PQclear(Result);
    if (!Ok) {
        PQfinish(GuildListenConnection);
        GuildListenConnection = NULL;
    }
    return Ok;
}
#endif

Void GuildPushUpdates(ServerContextRef Server) {
#ifdef CABAL_DATABASE_POSTGRESQL
    if (!Server || !Server->ClientSocket) return;
    Bool WasListening = GuildListenConnection != NULL;
    if (!GuildListenConnectionReady(GetMonotonicMilliseconds())) return;

    // Notifications sent while the listener was down are lost: resend every online guild once.
    if (!WasListening) {
        for (Int32 Index = 0; Index < Server->ClientSocket->Connections.Count; Index++) {
            SocketConnectionRef Connection = (SocketConnectionRef)ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Index);
            ClientContextRef Client = Connection ? (ClientContextRef)Connection->Userdata : NULL;
            if (!Client || !(Client->Flags & CLIENT_FLAGS_AUTHENTICATED) || Client->GuildID == 0) continue;
            UInt8 Buf502[GUILD_EXINFO_502_LENGTH];
            if (GuildBuildExInfo502(Client->GuildID, Buf502)) SocketSend(Server->ClientSocket, Connection, Buf502);
        }
    }

    if (!PQconsumeInput(GuildListenConnection) || PQstatus(GuildListenConnection) != CONNECTION_OK) {
        PQfinish(GuildListenConnection);
        GuildListenConnection = NULL;
        return;
    }

    enum { GUILD_PUSH_BATCH = 64 };
    typedef struct {
        UInt32 GuildID;
        Int32 CreatorCharID;
        UInt8 Category;
    } GuildTreasureNotifyItem;
    UInt32 PendingInfo[GUILD_PUSH_BATCH], PendingApplicants[GUILD_PUSH_BATCH];
    GuildTreasureNotifyItem PendingTreasure[GUILD_PUSH_BATCH];
    Int32 InfoCount = 0, ApplicantCount = 0, TreasureCount = 0;
    PGnotify* Notify = NULL;
    while ((Notify = PQnotifies(GuildListenConnection)) != NULL) {
        if (Notify->relname && strcmp(Notify->relname, "guild_treasure_changed") == 0) {
            UInt32 GuildID = 0;
            Int32 CreatorCharID = 0;
            UInt32 Category = 0;
            if (Notify->extra) sscanf(Notify->extra, "%u:%d:%u", &GuildID, &CreatorCharID, &Category);
            PQfreemem(Notify);
            if (GuildID > 0 && TreasureCount < GUILD_PUSH_BATCH) {
                PendingTreasure[TreasureCount].GuildID = GuildID;
                PendingTreasure[TreasureCount].CreatorCharID = CreatorCharID;
                PendingTreasure[TreasureCount].Category = (UInt8)Category;
                TreasureCount++;
            }
            continue;
        }
        UInt32 GuildID = Notify->extra ? (UInt32)strtoul(Notify->extra, NULL, 10) : 0;
        Bool Applicants = Notify->relname && strcmp(Notify->relname, "guild_applicants_changed") == 0;
        PQfreemem(Notify);
        if (GuildID == 0) continue;
        UInt32* Pending = Applicants ? PendingApplicants : PendingInfo;
        Int32* Count = Applicants ? &ApplicantCount : &InfoCount;
        Bool Seen = false;
        for (Int32 Index = 0; Index < *Count && !Seen; Index++) Seen = Pending[Index] == GuildID;
        if (!Seen && *Count < GUILD_PUSH_BATCH) Pending[(*Count)++] = GuildID;
    }
    for (Int32 Index = 0; Index < InfoCount; Index++) {
        GuildSendExInfoToOnlineMembers(Server, PendingInfo[Index]);
    }
    for (Int32 Index = 0; Index < ApplicantCount; Index++) {
        GuildRefreshCandidateLists(Server, PendingApplicants[Index]);
    }
    for (Int32 Index = 0; Index < TreasureCount; Index++) {
        GuildBroadcastTreasureUpdate(
            Server,
            PendingTreasure[Index].GuildID,
            PendingTreasure[Index].CreatorCharID,
            PendingTreasure[Index].Category
        );
    }
#else
    (void)Server;
#endif
}
