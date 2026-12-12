#include "WorldSvr/FieldBossRaid.h"
#include "WorldSvr/ClientProtocol.h"
#include "WorldSvr/Server.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SocketConnectionRef Connection;
    UInt16 Command;
    UInt16 Length;
    UInt8 Bytes[1536];
} CapturedPacket;

typedef struct {
    Char Recipient[32];
    UInt64 BaseItemID;
    UInt64 BaseOptions;
    UInt64 RankItemID;
    UInt64 RankOptions;
    Int32 ItemCount;
} CapturedMail;

static CapturedPacket Packets[64];
static Int32 PacketCount = 0;
static CapturedMail Mails[16];
static Int32 MailCount = 0;

Void SocketSend(SocketRef Socket, SocketConnectionRef Connection, Void* Packet) {
    (void)Socket;
    UInt16 Length = 0;
    UInt16 Command = 0;
    memcpy(&Length, (UInt8*)Packet + 2, 2);
    memcpy(&Command, (UInt8*)Packet + 4, 2);
    assert(PacketCount < 64);
    assert(Length <= sizeof(Packets[0].Bytes));
    Packets[PacketCount].Connection = Connection;
    Packets[PacketCount].Command = Command;
    Packets[PacketCount].Length = Length;
    memcpy(Packets[PacketCount].Bytes, Packet, Length);
    PacketCount++;
}

Void GMSendNotice(ServerContextRef Server, ClientContextRef Client, const Char* Text) {
    (void)Server; (void)Client; (void)Text;
}

static Bool MockSendSystemMail(
    const Char* SenderName,
    const Char* Recipient,
    const Char* Title,
    const Char* Body,
    UInt64 Alz,
    const struct _RTItemSlot* Items,
    Int32 ItemCount
) {
    (void)SenderName; (void)Title; (void)Body; (void)Alz;
    assert(MailCount < 16);
    CapturedMail* M = &Mails[MailCount++];
    memset(M, 0, sizeof(*M));
    snprintf(M->Recipient, sizeof(M->Recipient), "%s", Recipient);
    M->ItemCount = ItemCount;
    if (ItemCount >= 1) {
        M->BaseItemID = Items[0].Item.Serial;
        M->BaseOptions = Items[0].ItemOptions;
    }
    if (ItemCount >= 2) {
        M->RankItemID = Items[1].Item.Serial;
        M->RankOptions = Items[1].ItemOptions;
    }
    return true;
}

static const CapturedPacket* FindLastPacket(SocketConnectionRef Conn, UInt16 Command) {
    for (Int32 I = PacketCount - 1; I >= 0; I--) {
        if (Packets[I].Connection == Conn && Packets[I].Command == Command) return &Packets[I];
    }
    return NULL;
}

static Int32 FindPacketIndex(SocketConnectionRef Conn, UInt16 Command) {
    for (Int32 I = 0; I < PacketCount; I++) {
        if (Packets[I].Connection == Conn && Packets[I].Command == Command) return I;
    }
    return -1;
}

int main(void) {
    assert(FieldBossRaidCalculatePoints(1, 1000) == 2900);
    assert(FieldBossRaidCalculatePoints(7, 1000) == 16400);
    assert(FieldBossRaidCalculatePoints(1, 0) == 0);

    FieldBossRaidResetState();
    RTRuntimeRef Runtime = calloc(1, sizeof(*Runtime));
    ServerContextRef Server = calloc(1, sizeof(*Server));
    Server->Runtime = Runtime;
    Server->ClientSocket = &Server->Memory.ClientSocketMemory;
    Server->OnSendSystemMail = MockSendSystemMail;
    ArrayInitializeEmpty(&Server->ClientSocket->Connections, sizeof(struct _SocketConnection), 8);

    Runtime->WorldCount = 1;
    RTWorldRef World = &Runtime->Worlds[0];
    World->WorldIndex = 4;
    World->Type = RUNTIME_WORLD_TYPE_GLOBAL;
    World->MobTable.Mobs = calloc(4, sizeof(struct _RTMob));
    World->MobTable.Count = 1;
    World->MobTable.Capacity = 4;

    RTMobRef BossMob = &World->MobTable.Mobs[0];
    BossMob->ID.EntityIndex = 1;
    BossMob->ID.WorldIndex = 4;
    BossMob->ID.EntityType = RUNTIME_ENTITY_TYPE_MOB;
    BossMob->Spawn.MobSpeciesID = 3420;
    BossMob->IsSpawned = true;
    BossMob->IsDead = false;
    BossMob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = 100000;
    BossMob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 100000;

    FieldBossRaidConfigureBossForTest(4, 3420, 0, 5000, 1000, 1120, 2320, FIELD_BOSS_RAID_SPAWN);

    struct _ClientContext Clients[4];
    RTCharacterRef Chars[4];
    const char* Names[4] = { "Alice", "Bob", "Carol", "Dave" };
    Int32 Styles[4] = { 1, 2, 3, 4 };
    SocketConnectionRef Conns[4];

    for (Int32 I = 0; I < 4; I++) {
        memset(&Clients[I], 0, sizeof(Clients[I]));
        Chars[I] = calloc(1, sizeof(struct _RTCharacter));
        Chars[I]->ID.Serial = (UInt32)(100 + I);
        Chars[I]->CharacterIndex = (UInt32)(1000 + I);
        Chars[I]->Info.Position.WorldID = 4;
        Chars[I]->Info.Style.BattleStyle = Styles[I];

        SocketConnectionRef Conn = (SocketConnectionRef)ArrayAppendUninitializedElement(&Server->ClientSocket->Connections);
        memset(Conn, 0, sizeof(*Conn));
        Conn->Userdata = &Clients[I];
        Conns[I] = Conn;

        Clients[I].Connection = Conn;
        Clients[I].CharacterDatabaseID = 200 + I;
        Clients[I].CharacterIndex = (UInt32)(1000 + I);
        Clients[I].CharacterEntity = Chars[I]->ID;
        snprintf(Clients[I].CharacterName, sizeof(Clients[I].CharacterName), "%s", Names[I]);
    }

    /* Entrar no mapa durante o raid envia S2C 2921 ativo */
    FieldBossRaidOnCharacterEnterWorld(Server, &Clients[0], Chars[0]);
    const CapturedPacket* StatePkt = FindLastPacket(Conns[0], S2C_NFY_FIELD_BOSS_RAID_STATE);
    assert(StatePkt && StatePkt->Length == 42);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* StateData = (const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE*)StatePkt->Bytes;
    assert(StateData->State == FIELD_BOSS_RAID_SPAWN && StateData->WorldID == 4 && StateData->BossSpecies == 3420);
    assert(StateData->StartTime == 1000 && StateData->SpawnTime == 1120 && StateData->EndTime == 2320);

    /* Alice bate 5000 (WA: 5000*1.4+1500 = 8500 pts >= MinPoint 5000 -> Rank 2) */
    FieldBossRaidOnMobDamage(Server, &Clients[0], Chars[0], World, BossMob, 5000, true);
    /* Bob bate 12000 (BL: 12000*1.3+1500 = 17100 pts >= MinPoint 5000 -> Rank 1) */
    FieldBossRaidOnMobDamage(Server, &Clients[1], Chars[1], World, BossMob, 12000, true);
    /* Dave bate 100 (FA: 100*1.35+1500 = 1635 pts < MinPoint 5000 -> nao qualifica) */
    FieldBossRaidOnMobDamage(Server, &Clients[3], Chars[3], World, BossMob, 100, true);

    const CapturedPacket* BobScorePkt = FindLastPacket(Conns[1], S2C_NFY_FIELD_BOSS_RAID_SCORE);
    assert(BobScorePkt && BobScorePkt->Length == 30);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_SCORE* BobScore = (const S2C_DATA_NFY_FIELD_BOSS_RAID_SCORE*)BobScorePkt->Bytes;
    assert(BobScore->CurrentScore == 17100 && BobScore->MinScore == 5000 && BobScore->BossSpecies == 3420);

    /* Carol aplica o golpe final (WI: 3000*1.45+1500 = 5850 pts -> Rank 3) */
    BossMob->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = 0;
    BossMob->IsDead = true;
    FieldBossRaidOnMobDamage(Server, &Clients[2], Chars[2], World, BossMob, 3000, true);

    /* Verifica S2C 2920 para Rank 1 (Bob), Rank 2 (Alice), Rank 3 (Carol), e Nao-qualificado (Dave) */
    const CapturedPacket* BobResPkt = FindLastPacket(Conns[1], S2C_NFY_FIELD_BOSS_RAID_RESULT);
    assert(BobResPkt && BobResPkt->Length == 59 + 3 * 26);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT* BobRes = (const S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT*)BobResPkt->Bytes;
    assert(BobRes->MyRank == 1 && BobRes->MyScore == 17100 && BobRes->TopRankCount == 3);
    assert(BobRes->BaseRewardItemID == 34081307ULL && BobRes->BaseRewardItemOptions == 5);
    assert(BobRes->RankRewardItemID == 33556513ULL && BobRes->RankRewardItemOptions == 5);
    const S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY* Top = (const S2C_DATA_FIELD_BOSS_RAID_RANK_ENTRY*)(BobResPkt->Bytes + 59);
    /* Oficial (captura 20261128-212240): cada nome do ranking comeca com 1 byte = tamanho + 1 (inclui o terminador) */
    assert(Top[0].CharacterName[0] == 4 && strcmp(Top[0].CharacterName + 1, "Bob") == 0 && Top[0].Score == 17100);
    assert(Top[1].CharacterName[0] == 6 && strcmp(Top[1].CharacterName + 1, "Alice") == 0 && Top[1].Score == 8500);
    assert(Top[2].CharacterName[0] == 6 && strcmp(Top[2].CharacterName + 1, "Carol") == 0 && Top[2].Score == 5850);

    const CapturedPacket* DaveResPkt = FindLastPacket(Conns[3], S2C_NFY_FIELD_BOSS_RAID_RESULT);
    assert(DaveResPkt && DaveResPkt->Length == 59 + 3 * 26);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT* DaveRes = (const S2C_DATA_NFY_FIELD_BOSS_RAID_RESULT*)DaveResPkt->Bytes;
    assert(DaveRes->MyRank == 0 && DaveRes->MyScore == 1635 && DaveRes->BaseRewardItemID == 0 && DaveRes->RankRewardItemID == 0);
    /* Oficial: sem premio as opcoes do item vem como -1 */
    assert(DaveRes->BaseRewardItemOptions == UINT64_MAX && DaveRes->RankRewardItemOptions == UINT64_MAX);

    /* S2C 2921 State = 3 enviado aos participantes na derrota */
    const CapturedPacket* EndStatePkt = FindLastPacket(Conns[1], S2C_NFY_FIELD_BOSS_RAID_STATE);
    assert(EndStatePkt && ((const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE*)EndStatePkt->Bytes)->State == 3);

    /* Somente os 3 qualificados recebem System Mail com Token + Nucleo */
    assert(MailCount == 3);
    assert(strcmp(Mails[0].Recipient, "Bob") == 0 && Mails[0].BaseOptions == 5 && Mails[0].RankOptions == 5);
    assert(strcmp(Mails[1].Recipient, "Alice") == 0 && Mails[1].BaseOptions == 4 && Mails[1].RankOptions == 4);
    assert(strcmp(Mails[2].Recipient, "Carol") == 0 && Mails[2].BaseOptions == 3 && Mails[2].RankOptions == 3);

    /* ---- Cronograma semanal (2938) e proximo chefe no 2921, como no oficial (captura 20261128-212240) ---- */
    FieldBossRaidResetState();
    FieldBossRaidConfigureTimeForTest(9, 30, 120, 1200);
    FieldBossRaidConfigureTimeForTest(21, 30, 120, 1200);
    FieldBossRaidConfigureBossForTest(4, 3420, -1, 5000, 0, 0, 0, FIELD_BOSS_RAID_NONE);
    FieldBossRaidConfigureBossForTest(5, 3421, -1, 5000, 0, 0, 0, FIELD_BOSS_RAID_NONE);
    FieldBossRaidConfigureBossForTest(6, 3422, -1, 5000, 0, 0, 0, FIELD_BOSS_RAID_NONE);
    const UInt64 WeekStart = 1795392000ULL;                 /* segunda 23/11/2026 00:00 UTC (sem Config: deslocamento 0) */
    const UInt64 Morning = 9 * 3600 + 30 * 60, Evening = 21 * 3600 + 30 * 60;
    FieldBossRaidSetNowForTest((Int64)(WeekStart + 5 * 86400 + 12 * 3600)); /* sabado 12:00 */

    PacketCount = 0;
    FieldBossRaidOnCharacterEnterWorld(Server, &Clients[0], Chars[0]);
    Int32 SchedIndex = FindPacketIndex(Conns[0], S2C_NFY_FIELD_BOSS_RAID_SCHEDULE);
    Int32 StateIndex = FindPacketIndex(Conns[0], S2C_NFY_FIELD_BOSS_RAID_STATE);
    assert(SchedIndex >= 0 && StateIndex >= 0 && SchedIndex < StateIndex); /* o cronograma vem antes do estado */
    assert(Packets[SchedIndex].Length == 1362);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_SCHEDULE* Sched = (const S2C_DATA_NFY_FIELD_BOSS_RAID_SCHEDULE*)Packets[SchedIndex].Bytes;
    assert(Sched->ReferenceTime == WeekStart && Sched->Count == 14);
    assert(Sched->Entries[0].Time == WeekStart + Morning && Sched->Entries[1].Time == WeekStart + Evening);
    assert(Sched->Entries[13].Time == WeekStart + 6 * 86400 + Evening);
    for (Int32 I = 0; I < 14; I++) {
        Int32 Species = (Int32)Sched->Entries[I].BossSpecies;
        assert((Species == 3420 && Sched->Entries[I].WorldID == 4) || (Species == 3421 && Sched->Entries[I].WorldID == 5) ||
               (Species == 3422 && Sched->Entries[I].WorldID == 6));
    }
    for (Int32 I = 14; I < 84; I++) {
        assert(Sched->Entries[I].Time == 0 && Sched->Entries[I].WorldID == 0 && Sched->Entries[I].BossSpecies == 0);
    }
    /* Sem raid ativo o 2921 vem com state 0 e o proximo horario (sabado 21:30) com o chefe do cronograma */
    const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* Idle = (const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE*)Packets[StateIndex].Bytes;
    const UInt64 SaturdayEvening = WeekStart + 5 * 86400 + Evening;
    assert(Idle->State == FIELD_BOSS_RAID_NONE);
    assert(Idle->StartTime == SaturdayEvening && Idle->SpawnTime == SaturdayEvening + 120 && Idle->EndTime == SaturdayEvening + 1320);
    assert(Idle->WorldID == Sched->Entries[11].WorldID && Idle->BossSpecies == Sched->Entries[11].BossSpecies);

    /* Deterministico: a mesma data gera o mesmo cronograma */
    UInt8 FirstSchedule[1536];
    memcpy(FirstSchedule, Packets[SchedIndex].Bytes, Packets[SchedIndex].Length);
    PacketCount = 0;
    FieldBossRaidOnCharacterEnterWorld(Server, &Clients[0], Chars[0]);
    SchedIndex = FindPacketIndex(Conns[0], S2C_NFY_FIELD_BOSS_RAID_SCHEDULE);
    assert(SchedIndex >= 0 && memcmp(FirstSchedule, Packets[SchedIndex].Bytes, 1362) == 0);

    /* O aviso das 21:30 sorteia o chefe que o cliente ja viu no cronograma */
    FieldBossRaidSetNowForTest((Int64)SaturdayEvening);
    FieldBossRaidUpdate(Server);
    PacketCount = 0;
    FieldBossRaidOnCharacterEnterWorld(Server, &Clients[0], Chars[0]);
    StateIndex = FindPacketIndex(Conns[0], S2C_NFY_FIELD_BOSS_RAID_STATE);
    assert(StateIndex >= 0);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* Announced = (const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE*)Packets[StateIndex].Bytes;
    assert(Announced->State == FIELD_BOSS_RAID_ANNOUNCE && Announced->StartTime == SaturdayEvening);
    assert(Announced->WorldID == Sched->Entries[11].WorldID && Announced->BossSpecies == Sched->Entries[11].BossSpecies);

    /* No fim o 2921 state 0 traz o proximo horario (domingo 09:30) */
    FieldBossRaidSetNowForTest((Int64)(SaturdayEvening + 1320));
    PacketCount = 0;
    FieldBossRaidUpdate(Server);
    StateIndex = FindPacketIndex(Conns[0], S2C_NFY_FIELD_BOSS_RAID_STATE);
    assert(StateIndex >= 0);
    const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE* After = (const S2C_DATA_NFY_FIELD_BOSS_RAID_STATE*)Packets[StateIndex].Bytes;
    const UInt64 SundayMorning = WeekStart + 6 * 86400 + Morning;
    assert(After->State == FIELD_BOSS_RAID_NONE && After->StartTime == SundayMorning);
    assert(After->WorldID == Sched->Entries[12].WorldID && After->BossSpecies == Sched->Entries[12].BossSpecies);
    FieldBossRaidSetNowForTest(0);

    printf("PASS field boss raid\n");
    return 0;
}
