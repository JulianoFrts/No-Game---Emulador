#include "CharacterTimers.h"
#include "AuraMode.h"
#include "BattleMode.h"
#include "ClientProtocol.h"
#include "ClientSocket.h"
#include "DatabaseConnection.h"
#include "Server.h"
#include <stdio.h>
#include <string.h>

#define CHARACTER_TIMERS_VERSION 1
#define CHARACTER_TIMERS_MAX_LEVEL 20
#define CHARACTER_TIMERS_MIN_COOLDOWN_MS 1000
#define CHARACTER_TIMERS_BUFFER_SIZE 8192
#define CHARACTER_TIMERS_COOLTIME_MAX_SKILL 2200
#define CHARACTER_TIMERS_MAX_LINKS 8
#define CHARACTER_TIMERS_INITIALIZE_COOLDOWN_OFFSET 8516
#define CHARACTER_TIMERS_RECORD_SIZE 96

static UInt32 sCooltime[CHARACTER_TIMERS_COOLTIME_MAX_SKILL][CHARACTER_TIMERS_MAX_LEVEL];
static Int32 sSkillCooltimeID[CHARACTER_TIMERS_COOLTIME_MAX_SKILL];
static Int32 sCooltimeLinks[CHARACTER_TIMERS_COOLTIME_MAX_SKILL][CHARACTER_TIMERS_MAX_LINKS];

Bool CharacterTimersLoadData(CString ServerDataPath) {
    memset(sCooltime, 0, sizeof(sCooltime));
    memset(sSkillCooltimeID, 0, sizeof(sSkillCooltimeID));
    memset(sCooltimeLinks, 0, sizeof(sCooltimeLinks));
    if (!ServerDataPath) return false;
    Archive Archive = { 0 };
    if (!ArchiveLoadFromFile(&Archive, PathCombineNoAlloc(ServerDataPath, "server_skill_cooltime_data.xml"), false)) {
        LogMessage(LOG_LEVEL_ERROR, "Skill cooltime data unavailable: server_skill_cooltime_data.xml");
        return false;
    }
    Int32 Count = 0;
    Int32 Root = ArchiveNodeGetChildByPath(&Archive, -1, "skills");
    ArchiveIterator* Iterator = Root >= 0 ? ArchiveQueryNodeIteratorFirst(&Archive, Root, "skill") : NULL;
    while (Iterator) {
        Int32 SkillID = 0;
        if (ParseAttributeInt32(&Archive, Iterator->Index, "SkillIdx", &SkillID) && SkillID > 0 && SkillID < CHARACTER_TIMERS_COOLTIME_MAX_SKILL) {
            for (Int32 Level = 0; Level < CHARACTER_TIMERS_MAX_LEVEL; Level++) {
                Char Name[8];
                Int32 Value = 0;
                snprintf(Name, sizeof(Name), "Lv%d", Level + 1);
                if (ParseAttributeInt32(&Archive, Iterator->Index, Name, &Value) && Value > 0) sCooltime[SkillID][Level] = (UInt32)Value;
            }
            Char LinkStr[128] = { 0 };
            if (ParseAttributeString(&Archive, Iterator->Index, "LinkID", LinkStr, sizeof(LinkStr))) {
                Int32 LinkCount = 0;
                const Char* Ptr = LinkStr;
                while (*Ptr && LinkCount < CHARACTER_TIMERS_MAX_LINKS) {
                    Char* End = NULL;
                    long LinkID = strtol(Ptr, &End, 10);
                    if (End == Ptr) break;
                    if (LinkID > 0 && LinkID < CHARACTER_TIMERS_COOLTIME_MAX_SKILL && (Int32)LinkID != SkillID) {
                        sCooltimeLinks[SkillID][LinkCount++] = (Int32)LinkID;
                    }
                    Ptr = (*End == ',') ? End + 1 : End;
                }
            }
            Count++;
        }
        Iterator = ArchiveQueryNodeIteratorNext(&Archive, Iterator);
    }
    ArchiveIterator* MapIterator = Root >= 0 ? ArchiveQueryNodeIteratorFirst(&Archive, Root, "map") : NULL;
    while (MapIterator) {
        Int32 SkillID = 0;
        Int32 CooltimeID = 0;
        if (ParseAttributeInt32(&Archive, MapIterator->Index, "SkillID", &SkillID) &&
            ParseAttributeInt32(&Archive, MapIterator->Index, "CooltimeID", &CooltimeID) &&
            SkillID > 0 && SkillID < CHARACTER_TIMERS_COOLTIME_MAX_SKILL &&
            CooltimeID > 0 && CooltimeID < CHARACTER_TIMERS_COOLTIME_MAX_SKILL) {
            sSkillCooltimeID[SkillID] = CooltimeID;
        }
        MapIterator = ArchiveQueryNodeIteratorNext(&Archive, MapIterator);
    }
    ArchiveUnload(&Archive);
    LogMessageFormat(LOG_LEVEL_INFO, "Skill cooltime data: %d skills", Count);
    return Count > 0;
}

static Int32 CharacterTimersResolveCooltimeID(Int32 SkillID) {
    if (SkillID > 0 && SkillID < CHARACTER_TIMERS_COOLTIME_MAX_SKILL && sSkillCooltimeID[SkillID] > 0) {
        return sSkillCooltimeID[SkillID];
    }
    return SkillID;
}

Timestamp CharacterTimersCooldownMs(Int32 SkillID, Int32 SkillLevel) {
    Int32 CooltimeID = CharacterTimersResolveCooltimeID(SkillID);
    if (CooltimeID <= 0 || CooltimeID >= CHARACTER_TIMERS_COOLTIME_MAX_SKILL) return 0;
    Int32 Level = SkillLevel < 1 ? 1 : SkillLevel > CHARACTER_TIMERS_MAX_LEVEL ? CHARACTER_TIMERS_MAX_LEVEL : SkillLevel;
    return sCooltime[CooltimeID][Level - 1];
}

Void CharacterTimersStartCooldown(RTCharacterRef Character, Int32 SkillID, Int32 SkillLevel, Timestamp Now) {
    if (!Character) return;
    Int32 CooltimeID = CharacterTimersResolveCooltimeID(SkillID);
    Timestamp Duration = CharacterTimersCooldownMs(SkillID, SkillLevel);
    if (!Duration || CooltimeID <= 0 || CooltimeID >= CHARACTER_TIMERS_COOLTIME_MAX_SKILL) return;
    RTSkillCooldownExpire(&Character->SkillCooldowns, Now);
    RTSkillCooldownSet(&Character->SkillCooldowns, CooltimeID, Now, Duration);
    for (Int32 Index = 0; Index < CHARACTER_TIMERS_MAX_LINKS; Index++) {
        Int32 LinkedID = sCooltimeLinks[CooltimeID][Index];
        if (LinkedID <= 0) break;
        Timestamp LinkedDuration = CharacterTimersCooldownMs(LinkedID, SkillLevel);
        RTSkillCooldownSet(&Character->SkillCooldowns, LinkedID, Now, LinkedDuration > 0 ? LinkedDuration : Duration);
    }
}

Bool CharacterTimersIsOnCooldown(RTCharacterRef Character, Int32 SkillID, Timestamp Now) {
    if (!Character || SkillID <= 0) return false;
    Int32 CooltimeID = CharacterTimersResolveCooltimeID(SkillID);
    if (CooltimeID <= 0 || CooltimeID >= CHARACTER_TIMERS_COOLTIME_MAX_SKILL) return false;
    return RTSkillCooldownRemaining(&Character->SkillCooldowns, CooltimeID, Now) > 0;
}

static Bool CharacterTimersIsBattleModeCooltimeOrSkill(Int32 SkillID) {
    return BattleModeLevel(SkillID) > 0 || SkillID == 647 || SkillID == 648 || SkillID == 650;
}

static Void CharacterTimersStartAllBattleModesAndAuras(RTCharacterRef Character, Timestamp Now) {
    if (!Character) return;
    CharacterTimersStartCooldown(Character, 333, 1, Now);

    static const Int32 ClassBm1[] = { 0, 340, 342, 344, 346, 348, 350, 512, 663, 352 };
    Int32 Style = (Int32)(Character->Info.Style.BattleStyle | (Character->Info.Style.ExtendedBattleStyle << 3));
    Bool StartedBm = false;
    if (Style >= 1 && Style <= 9) {
        CharacterTimersStartCooldown(Character, ClassBm1[Style], 1, Now);
        StartedBm = true;
    }

    UInt32 SlotCount = MIN(Character->SkillSlotInfo.Count, (UInt32)RUNTIME_CHARACTER_MAX_SKILL_SLOT_COUNT);
    for (UInt32 Index = 0; Index < SlotCount; Index++) {
        Int32 SkillID = (Int32)Character->SkillSlotInfo.Skills[Index].ID;
        if (BattleModeLevel(SkillID) > 0) {
            CharacterTimersStartCooldown(Character, SkillID, 1, Now);
            StartedBm = true;
        }
    }
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        Int32 SkillID = Character->BuffList.Buffs[Index].SkillID;
        if (BattleModeLevel(SkillID) > 0) {
            CharacterTimersStartCooldown(Character, SkillID, 1, Now);
            StartedBm = true;
        }
    }
    for (Int32 Index = 0; Index < Character->SkillCooldowns.Count; Index++) {
        Int32 SkillID = Character->SkillCooldowns.Entries[Index].SkillID;
        if (CharacterTimersIsBattleModeCooltimeOrSkill(SkillID)) {
            CharacterTimersStartCooldown(Character, SkillID, 1, Now);
            StartedBm = true;
        }
    }
    if (!StartedBm) {
        CharacterTimersStartCooldown(Character, 340, 1, Now);
    }
}

static Void Put32(UInt8* Buffer, Int32* Cursor, UInt32 Value) { memcpy(Buffer + *Cursor, &Value, 4); *Cursor += 4; }
static UInt32 Get32(const UInt8* Buffer, Int32* Cursor) { UInt32 Value; memcpy(&Value, Buffer + *Cursor, 4); *Cursor += 4; return Value; }

static UInt32 Remaining(Timestamp At, Timestamp Reference) {
    if (At <= Reference) return 0;
    Timestamp Left = At - Reference;
    return Left > UINT32_MAX ? UINT32_MAX : (UInt32)Left;
}

/* Formato v1: u8 versao, u32 combinacao Aura+BM restante (0: modos encerram ao sair), u16 buffs, buffs {...},
   u16 resfriamentos {skill, ms}. BM1/BM2/BM3, Auras, Asa e buffs com resfriamento voltam em resfriamento cheio. */
Int32 CharacterTimersEncode(RTCharacterRef Character, UInt32 OwnCharacterIndex, Timestamp Reference, UInt8* Buffer, Int32 Capacity) {
    if (!Character || !Buffer || Capacity < 9) return -1;
    Int32 Cursor = 0;
    Buffer[Cursor++] = CHARACTER_TIMERS_VERSION;
    Put32(Buffer, &Cursor, 0);
    Int32 CountAt = Cursor;
    Cursor += 2;
    CharacterTimersStartAllBattleModesAndAuras(Character, Reference);
    UInt16 Buffs = 0;
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        const struct _RTBuff* Buff = &Character->BuffList.Buffs[Index];
        UInt32 Left = Remaining(Buff->ExpireTimestamp, Reference);
        if (!Left) continue;
        Int32 Level = Buff->SkillLevel > 0 ? Buff->SkillLevel : 1;
        Timestamp Duration = CharacterTimersCooldownMs(Buff->SkillID, Level);
        if (Duration >= CHARACTER_TIMERS_MIN_COOLDOWN_MS) {
            CharacterTimersStartCooldown(Character, Buff->SkillID, Level, Reference);
        }
        if (BattleModeLevel(Buff->SkillID) || AuraModeIsAuraSkill(Buff->SkillID) ||
            Buff->SkillGroup == RUNTIME_SKILL_GROUP_WING) {
            continue;
        }
        Int32 Effects = Buff->EffectCount < 0 ? 0 : Buff->EffectCount > RUNTIME_SKILL_MAX_VALUE_COUNT ? RUNTIME_SKILL_MAX_VALUE_COUNT : Buff->EffectCount;
        if (Cursor + 28 + Effects * 12 > Capacity) return -1;
        Put32(Buffer, &Cursor, (UInt32)Buff->SkillID);
        Put32(Buffer, &Cursor, (UInt32)Buff->SkillLevel);
        Put32(Buffer, &Cursor, (UInt32)Buff->SkillGroup);
        Put32(Buffer, &Cursor, (UInt32)Buff->BuffType);
        Put32(Buffer, &Cursor, Buff->CasterIndex == OwnCharacterIndex ? 1 : 0);
        Put32(Buffer, &Cursor, Left);
        Put32(Buffer, &Cursor, (UInt32)Effects);
        for (Int32 Effect = 0; Effect < Effects; Effect++) {
            Put32(Buffer, &Cursor, (UInt32)Buff->Effects[Effect].Code);
            Put32(Buffer, &Cursor, (UInt32)Buff->Effects[Effect].Value);
            Put32(Buffer, &Cursor, (UInt32)Buff->Effects[Effect].ValueType);
        }
        Buffs++;
    }
    memcpy(Buffer + CountAt, &Buffs, 2);
    CountAt = Cursor;
    if (Cursor + 2 > Capacity) return -1;
    Cursor += 2;
    UInt16 Cooldowns = 0;
    for (Int32 Index = 0; Index < Character->SkillCooldowns.Count; Index++) {
        UInt32 Left = Remaining(Character->SkillCooldowns.Entries[Index].ReadyAt, Reference);
        if (Left < CHARACTER_TIMERS_MIN_COOLDOWN_MS) continue;
        Timestamp Duration = CharacterTimersCooldownMs(
            Character->SkillCooldowns.Entries[Index].SkillID,
            CHARACTER_TIMERS_MAX_LEVEL
        );
        if (Duration >= CHARACTER_TIMERS_MIN_COOLDOWN_MS && Left < Duration) {
            Character->SkillCooldowns.Entries[Index].ReadyAt = Reference + Duration;
            Left = Duration > UINT32_MAX ? UINT32_MAX : (UInt32)Duration;
        }
        if (Cursor + 8 > Capacity) return -1;
        Put32(Buffer, &Cursor, (UInt32)Character->SkillCooldowns.Entries[Index].SkillID);
        Put32(Buffer, &Cursor, Left);
        Cooldowns++;
    }
    memcpy(Buffer + CountAt, &Cooldowns, 2);
    return Cursor;
}

Int32 CharacterTimersDecode(RTRuntimeRef Runtime, RTCharacterRef Character, UInt32 OwnCharacterIndex, Timestamp Now,
                            const UInt8* Buffer, Int32 Length) {
    if (!Character || !Buffer || Length < 9 || Buffer[0] != CHARACTER_TIMERS_VERSION) return -1;
    Int32 Cursor = 1;
    (void)Get32(Buffer, &Cursor);
    UInt16 Buffs;
    memcpy(&Buffs, Buffer + Cursor, 2);
    Cursor += 2;
    Int32 Restored = 0;
    for (UInt16 Index = 0; Index < Buffs; Index++) {
        if (Cursor + 28 > Length) return -1;
        struct _RTBuff Buff;
        memset(&Buff, 0, sizeof(Buff));
        Buff.SkillID = (Int32)Get32(Buffer, &Cursor);
        Buff.SkillLevel = (Int32)Get32(Buffer, &Cursor);
        Buff.SkillGroup = (Int32)Get32(Buffer, &Cursor);
        Buff.BuffType = (Int32)Get32(Buffer, &Cursor);
        UInt32 Own = Get32(Buffer, &Cursor);
        UInt32 Left = Get32(Buffer, &Cursor);
        UInt32 Effects = Get32(Buffer, &Cursor);
        if (Effects > RUNTIME_SKILL_MAX_VALUE_COUNT || Cursor + (Int32)Effects * 12 > Length) return -1;
        Buff.EffectCount = (Int32)Effects;
        for (UInt32 Effect = 0; Effect < Effects; Effect++) {
            Buff.Effects[Effect].Code = (Int32)Get32(Buffer, &Cursor);
            Buff.Effects[Effect].Value = (Int32)Get32(Buffer, &Cursor);
            Buff.Effects[Effect].ValueType = (Int32)Get32(Buffer, &Cursor);
        }
        if (BattleModeLevel(Buff.SkillID) || AuraModeIsAuraSkill(Buff.SkillID) ||
            Buff.SkillGroup == RUNTIME_SKILL_GROUP_WING) {
            continue;
        }
        Buff.CasterIndex = Own ? OwnCharacterIndex : 0;
        Buff.ExpireTimestamp = Now + (Left > RUNTIME_BUFF_MAX_DURATION_MS ? RUNTIME_BUFF_MAX_DURATION_MS : Left);
        if (!Left || Buff.SkillID <= 0 || (Runtime && !RTRuntimeGetCharacterSkillDataByID(Runtime, Buff.SkillID))) continue;
        if (RTBuffListHas(&Character->BuffList, Buff.SkillID) || Character->BuffList.Count >= RUNTIME_BUFF_MAX_COUNT) continue;
        Character->BuffList.Buffs[Character->BuffList.Count++] = Buff;
        Restored++;
    }
    if (Cursor + 2 > Length) return -1;
    UInt16 Cooldowns;
    memcpy(&Cooldowns, Buffer + Cursor, 2);
    Cursor += 2;
    for (UInt16 Index = 0; Index < Cooldowns; Index++) {
        if (Cursor + 8 > Length) return -1;
        Int32 SkillID = (Int32)Get32(Buffer, &Cursor);
        UInt32 Left = Get32(Buffer, &Cursor);
        RTSkillCooldownSet(&Character->SkillCooldowns, SkillID, Now, Left);
        Restored++;
    }
    Character->BattleModeTimestamp = 0;
    Character->CombinedModeLimit = 0;
    return Restored;
}

Void CharacterTimersApplyDungeonReentryCooldowns(RTRuntimeRef Runtime, RTCharacterRef Character, Timestamp Now) {
    if (!Character) return;
    for (Int32 Index = 0; Index < Character->BuffList.Count; Index++) {
        const struct _RTBuff* Buff = &Character->BuffList.Buffs[Index];
        if (Buff->ExpireTimestamp <= Now) continue;
        Int32 Level = Buff->SkillLevel > 0 ? Buff->SkillLevel : 1;
        CharacterTimersStartCooldown(Character, Buff->SkillID, Level, Now);
    }

    Bool Removed = false;
    for (Int32 Skill = AURA_MODE_FIRST_SKILL; Skill <= AURA_MODE_LAST_SKILL; Skill++) {
        if (RTBuffListRemove(&Character->BuffList, Skill)) Removed = true;
    }
    Int32 BattleSkill = BattleModeActiveSkill(Character);
    if (BattleSkill && RTBuffListRemove(&Character->BuffList, BattleSkill)) Removed = true;
    if (RTBuffListRemove(&Character->BuffList, 698)) Removed = true;
    Character->BattleModeTimestamp = 0;
    Character->CombinedModeLimit = 0;
    memset(&Character->Bm3Combo, 0, sizeof(Character->Bm3Combo));
    if (Removed && Runtime) {
        RTCharacterRefreshEquipmentAttributes(Runtime, Character);
    }

    CharacterTimersStartAllBattleModesAndAuras(Character, Now);
    RTSkillCooldownExpire(&Character->SkillCooldowns, Now);
    for (Int32 Index = 0; Index < Character->SkillCooldowns.Count; Index++) {
        if (Character->SkillCooldowns.Entries[Index].ReadyAt <= Now) continue;
        Timestamp Duration = CharacterTimersCooldownMs(
            Character->SkillCooldowns.Entries[Index].SkillID,
            CHARACTER_TIMERS_MAX_LEVEL
        );
        if (Duration >= CHARACTER_TIMERS_MIN_COOLDOWN_MS) {
            Character->SkillCooldowns.Entries[Index].ReadyAt = Now + Duration;
        }
    }
}

/* Restante medido no inicio da pausa quando o calabouco esta pausado: a pausa congela buffs e resfriamentos */
static Timestamp TimersReference(RTRuntimeRef Runtime, RTCharacterRef Character) {
    RTWorldRef World = Runtime ? RTRuntimeGetWorldByCharacter(Runtime, Character) : NULL;
    Timestamp Now = GetMonotonicMilliseconds();
    return World && World->DungeonPaused && World->DungeonPausedAt && World->DungeonPausedAt < Now ? World->DungeonPausedAt : Now;
}

#ifdef CABAL_DATABASE_POSTGRESQL
static PGconn* TimersConnection(Void) {
    static PGconn* Connection;
    if (Connection && PQstatus(Connection) != CONNECTION_OK) { PQfinish(Connection); Connection = NULL; }
    if (!Connection) Connection = ServerOptionsConnectDatabase("cabal-character-timers");
    return Connection && PQstatus(Connection) == CONNECTION_OK ? Connection : NULL;
}
#endif

Bool CharacterTimersSave(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 OwnCharacterIndex) {
    if (!Character || CharacterID <= 0) return false;
    static UInt8 Buffer[CHARACTER_TIMERS_BUFFER_SIZE];
    Int32 Length = CharacterTimersEncode(Character, OwnCharacterIndex, TimersReference(Runtime, Character), Buffer, sizeof(Buffer));
    if (Length < 0) {
        LogMessageFormat(LOG_LEVEL_ERROR, "Character timers not saved: character=%d reason=encode", CharacterID);
        return false;
    }
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = TimersConnection();
    if (!DB) return false;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID, (const char*)Buffer };
    int Lengths[] = { 0, Length }, Formats[] = { 0, 1 };
    PGresult* Result = PQexecParams(DB,
        "INSERT INTO character_timer_state (character_id, data) VALUES ($1::int, $2::bytea) "
        "ON CONFLICT (character_id) DO UPDATE SET data = EXCLUDED.data, updated_at = now()",
        2, NULL, Values, Lengths, Formats, 0);
    Bool Ok = Result && PQresultStatus(Result) == PGRES_COMMAND_OK;
    PQclear(Result);
    LogMessageFormat(Ok ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR, "Character timers saved: character=%d bytes=%d buffs=%d cooldowns=%d ok=%d",
        CharacterID, Length, Character->BuffList.Count, Character->SkillCooldowns.Count, Ok ? 1 : 0);
    return Ok;
#else
    return false;
#endif
}

Int32 CharacterTimersFetch(Int32 CharacterID, UInt8* Buffer, Int32 Capacity) {
    if (CharacterID <= 0 || !Buffer || Capacity <= 0) return -1;
#ifdef CABAL_DATABASE_POSTGRESQL
    PGconn* DB = TimersConnection();
    if (!DB) return -1;
    char ID[16];
    snprintf(ID, sizeof ID, "%d", CharacterID);
    const char* Values[] = { ID };
    /* Lido uma vez: um login sem saida registrada (queda do canal) nao devolve os mesmos buffs de novo */
    PGresult* Rows = PQexecParams(DB, "DELETE FROM character_timer_state WHERE character_id = $1::int RETURNING data",
        1, NULL, Values, NULL, NULL, 1);
    Int32 Length = -1;
    if (Rows && PQresultStatus(Rows) == PGRES_TUPLES_OK) {
        Length = 0;
        if (PQntuples(Rows) == 1 && PQgetlength(Rows, 0, 0) <= Capacity) {
            Length = PQgetlength(Rows, 0, 0);
            memcpy(Buffer, PQgetvalue(Rows, 0, 0), (size_t)Length);
        }
    }
    PQclear(Rows);
    if (Length < 0) LogMessageFormat(LOG_LEVEL_ERROR, "Character timers unavailable: character=%d", CharacterID);
    return Length;
#else
    return -1;
#endif
}

Int32 CharacterTimersRestore(RTRuntimeRef Runtime, RTCharacterRef Character, Int32 CharacterID, UInt32 OwnCharacterIndex,
                             const UInt8* Buffer, Int32 Length) {
    if (!Character || !Buffer || Length <= 0) return 0;
    memset(&Character->SkillCooldowns, 0, sizeof(Character->SkillCooldowns));
    Int32 Restored = CharacterTimersDecode(Runtime, Character, OwnCharacterIndex, GetMonotonicMilliseconds(), Buffer, Length);
    LogMessageFormat(Restored >= 0 ? LOG_LEVEL_CONNECTION : LOG_LEVEL_ERROR,
        "Character timers restored: character=%d entries=%d buffs=%d cooldowns=%d", CharacterID, Restored,
        Character->BuffList.Count, Character->SkillCooldowns.Count);
    return Restored;
}

/* O INITIALIZE legado e montado antes do personagem existir no runtime: os resfriamentos saem direto dos dados lidos do banco */
Int32 CharacterTimersAppendCooldowns(const UInt8* Buffer, Int32 Length, Timestamp Now) {
    if (!Buffer || Length <= 0) return 0;
    static struct _RTCharacter Temporary;
    memset(&Temporary, 0, sizeof(Temporary));
    if (CharacterTimersDecode(NULL, &Temporary, 0, Now, Buffer, Length) < 0) return 0;
    Int32 Count = 0;
    for (Int32 Index = 0; Index < Temporary.SkillCooldowns.Count && Count < UINT16_MAX; Index++) {
        UInt32 Left = Remaining(Temporary.SkillCooldowns.Entries[Index].ReadyAt, Now);
        if (!Left || Temporary.SkillCooldowns.Entries[Index].SkillID > UINT16_MAX) continue;
        PacketAppendValue(UInt16, (UInt16)Temporary.SkillCooldowns.Entries[Index].SkillID);
        PacketAppendValue(UInt32, Left);
        Count++;
    }
    return Count;
}

Void CharacterTimersWriteCooldownCount(UInt8* Frame, Int32 Count) {
    if (!Frame) return;
    UInt16 Value = (UInt16)(Count < 0 ? 0 : Count);
    memcpy(Frame + CHARACTER_TIMERS_INITIALIZE_COOLDOWN_OFFSET, &Value, sizeof(Value));
}

static UInt8 AuraCode(Int32 SkillID) {
    switch (SkillID) {
        case 333: return 1;
        case 336: return 2;
        case 338: return 3;
        case 334: return 4;
        case 337: return 5;
        default: return 0;
    }
}

static UInt32 ModeBarLeft(struct _RTBuff* Buff, Timestamp Duration, Timestamp Now) {
    if (!Buff || !Duration || Buff->ExpireTimestamp <= Now) return 0;
    Timestamp Left = Buff->ExpireTimestamp - Now;
    return Left >= Duration ? 5000 : (UInt32)(Left * 5000 / Duration);
}

static Void AppendRecord(Int32 SkillID, Int32 Level, UInt32 Left) {
    UInt8* Record = (UInt8*)PacketAppendMemory(CHARACTER_TIMERS_RECORD_SIZE);
    memset(Record, 0, CHARACTER_TIMERS_RECORD_SIZE);
    memcpy(Record, &SkillID, 4);
    memcpy(Record + 4, &Level, 4);
    memcpy(Record + 8, &Left, 4);
}

Void CharacterTimersSendBuffList(ServerContextRef Server, SocketConnectionRef Connection, RTCharacterRef Character, Timestamp Now) {
    if (!Server || !Connection || !Character) return;
    S2C_DATA_CHARACTER_EFFECT_LIST* Response = PacketInit(S2C_DATA_CHARACTER_EFFECT_LIST);
    Response->Command = S2C_CHARACTER_EFFECT_LIST;
    Response->CurrentHP = (UInt64)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT]);
    Response->CurrentMP = (UInt32)MAX(0, Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT]);
    Response->Unknown2 = -1;
    Int32 Battle = BattleModeActiveSkill(Character);
    Int32 Aura = AuraModeActiveSkill(Character);
    struct _RTBuff* BattleBuff = Battle ? RTBuffListFind(&Character->BuffList, Battle) : NULL;
    struct _RTBuff* AuraBuff = Aura ? RTBuffListFind(&Character->BuffList, Aura) : NULL;
    if (BattleBuff && BattleBuff->ExpireTimestamp > Now) {
        Response->BattleModeLevel = (UInt8)BattleModeLevel(Battle);
        Response->BattleModeRank = (UInt8)Character->Info.Style.BattleRank;
        Response->ModeSP += ModeBarLeft(BattleBuff, BATTLE_MODE_DURATION_MS, Now);
    }
    if (AuraBuff && AuraBuff->ExpireTimestamp > Now && AuraCode(Aura)) {
        Response->AuraCode = AuraCode(Aura);
        Response->AuraRank = (UInt8)Character->Info.Style.BattleRank;
        Response->ModeSP += ModeBarLeft(AuraBuff, AURA_MODE_DURATION_MS, Now);
    }
    /* Lista 0: buffs de skill; lista 2: buffs de item (BuffType 3). Aura e BM vao so no cabecalho, como no oficial. */
    Int32 Lists[2] = { 0, 3 };
    Int32 CountIndex[2] = { 0, 2 };
    for (Int32 List = 0; List < 2; List++) {
        for (Int32 Index = 0; Index < Character->BuffList.Count && Response->Counts[CountIndex[List]] < UINT8_MAX; Index++) {
            struct _RTBuff* Buff = &Character->BuffList.Buffs[Index];
            if (Buff->ExpireTimestamp <= Now || Buff->BuffType != Lists[List] || Buff->SkillGroup == RUNTIME_SKILL_GROUP_WING ||
                BattleModeLevel(Buff->SkillID) || AuraModeIsAuraSkill(Buff->SkillID)) continue;
            AppendRecord(Buff->SkillID, Buff->SkillLevel, Remaining(Buff->ExpireTimestamp, Now));
            Response->Counts[CountIndex[List]] += 1;
        }
    }
    SocketSend(Server->ClientSocket, Connection, Response);
}
