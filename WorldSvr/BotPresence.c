#include "BotPresence.h"
#include "ClientProtocol.h"
#include "Notification.h"
#include "CharacterSpawn.h"
#include "WarehouseState.h"
#include <time.h>

/* Bot options are read from [Bot] in WorldSvr.ini. */

#define BOT_CHARACTER_INDEX ((UInt32)ServerOptionsGet()->BotCharacterIndex)
#define BOT_MAX_WAYPOINTS 32
#define BOT_MAX_BUFFS 16
#define BOT_CLASS_STYLES 9
#define BOT_MAX_CLASS_GROUPS 4
#define BOT_MAX_VIEWERS 256
#define BOT_TICK_MS ServerOptionsGet()->BotTickMs
#define BOT_WAIT_AT_WAYPOINT_MS ServerOptionsGet()->BotWaypointWaitMs
#define BOT_FAREWELL_LEAD_MS ServerOptionsGet()->BotFarewellLeadMs

typedef struct {
    Bool Initialized, Enabled, Active, StyleKnown, FarewellSent;
    Int32 WorldID, UtcOffset;
    Int32 FirstMin, CycleMin, BuffDelayMin, LingerSec;
    Bool BuffCast, RawUtf8;
    Int32 ProbeMode;
    Timestamp NextAppear, NextTestShout, BuffAt;
    Int32 TestShoutMs;
    Bool Announced[3];
    Char Name[MAX_CHARACTER_NAME_LENGTH + 1];
    RTPosition Route[BOT_MAX_WAYPOINTS];
    Int32 RouteCount, RouteNext;
    Int32 Buffs[BOT_MAX_BUFFS], BuffCount, BuffLevel;
    Int32 ClassBuffs[BOT_MAX_CLASS_GROUPS][BOT_CLASS_STYLES], ClassGroupCount;
    Int32 BuffTestMs, BuffBurstMs;
    UInt32 Style;
    RTEntity Entity;
    Bool EntityCreated;
    Timestamp LastTick, SessionEnd, NextBuff, LegStart, LegDuration, WaitUntil;
    RTPosition LegBegin, LegEnd;
    Bool Walking;
    Int32 CloneID;
    Bool HasDirection;
    Float32 Direction;
    UInt32 Viewers[BOT_MAX_VIEWERS];
    Int32 ViewerCount;
} BotState;

static BotState Bot;


static Int32 BotParseList(CString Text, Int32* Out, Int32 Max) {
    Int32 Count = 0;
    while (Text && *Text && Count < Max) {
        Out[Count++] = atoi(Text);
        Text = strchr(Text, ',');
        if (Text) Text++;
    }
    return Count;
}

static Void BotInitialize(ServerContextRef Server) {
    Bot.Initialized = true;
    CString Flag = (ServerOptionsGet()->BotEnabled ? "1" : "0");
    Bot.Enabled = Flag && strcmp(Flag, "1") == 0;
    if (!Bot.Enabled) return;

    Bot.WorldID = ServerOptionsGet()->BotWorld;
    Bot.FirstMin = MAX(ServerOptionsGet()->BotFirstMin, 0);
    Bot.BuffDelayMin = MAX(ServerOptionsGet()->BotBuffDelayMin, 1);
    Bot.LingerSec = MAX(ServerOptionsGet()->BotLingerSec, 15);
    Bot.CycleMin = MAX(ServerOptionsGet()->BotCycleMin, Bot.BuffDelayMin + Bot.LingerSec / 60 + 1);
    Bot.UtcOffset = ServerOptionsGet()->BotUtcOffset;
    Bot.TestShoutMs = ServerOptionsGet()->BotTestShoutSec * 1000;
    Bot.BuffLevel = ServerOptionsGet()->BotBuffLevel;
    CString Name = ServerOptionsGet()->BotName;
    snprintf(Bot.Name, sizeof(Bot.Name), "%s", Name && *Name ? Name : "GM_Bot");
    CString Buffs = ServerOptionsGet()->BotBuffs;
    if (Buffs && *Buffs) Bot.BuffCount = BotParseList(Buffs, Bot.Buffs, BOT_MAX_BUFFS);
    /* Bot.ClassBuffs="g1s1,...,g1s9|g2s1,...": one group per '|', one skill per battle style 1..9 */
    CString Groups = ServerOptionsGet()->BotClassBuffs;
    while (Groups && *Groups && Bot.ClassGroupCount < BOT_MAX_CLASS_GROUPS) {
        BotParseList(Groups, Bot.ClassBuffs[Bot.ClassGroupCount], BOT_CLASS_STYLES);
        Bot.ClassGroupCount++;
        Groups = strchr(Groups, '|');
        if (Groups) Groups++;
    }
    /* Test: recast every buff each N seconds while the bot is in the map (off by default) */
    Bot.BuffTestMs = ServerOptionsGet()->BotBuffTestSec * 1000;
    /* The buff is sent every second for this long (players who arrive meanwhile still get it), then the bot waits to leave */
    Bot.BuffBurstMs = MAX(ServerOptionsGet()->BotBuffBurstSec, 0) * 1000;
    CString Style = ServerOptionsGet()->BotStyle;
    if (Style && *Style) { Bot.Style = (UInt32)strtoul(Style, NULL, 0); Bot.StyleKnown = true; }

    Bot.CloneID = ServerOptionsGet()->BotClone;
    CString Direction = ServerOptionsGet()->BotDirection;
    if (Direction && *Direction) { Bot.Direction = (Float32)atof(Direction); Bot.HasDirection = true; }

    CString Route = ServerOptionsGet()->BotRoute;
    while (Route && *Route && Bot.RouteCount < BOT_MAX_WAYPOINTS) {
        Int32 X, Y;
        if (sscanf(Route, "%d,%d", &X, &Y) != 2) break;
        Bot.Route[Bot.RouteCount].X = X; Bot.Route[Bot.RouteCount].Y = Y; Bot.RouteCount++;
        Route = strchr(Route, ';');
        if (Route) Route++;
    }
    if (!Bot.RouteCount) {
        LogMessage(LOG_LEVEL_ERROR, "Bot disabled: Bot.Route needs at least one \"x,y\" waypoint");
        Bot.Enabled = false;
        return;
    }
    /* Helps choosing Bot.Buffs: the first buff-group skills of the loaded SkillData */
    Char Candidates[160] = "";
    Int32 Listed = 0;
    for (Int32 Index = 0; Index < Server->Runtime->CharacterSkillDataCount && Listed < 20; Index++) {
        RTCharacterSkillDataRef Skill = &Server->Runtime->CharacterSkillData[Index];
        if (Skill->SkillGroup != RUNTIME_SKILL_GROUP_BUFF) continue;
        Int32 Used = (Int32)strlen(Candidates);
        snprintf(Candidates + Used, sizeof(Candidates) - Used, "%d ", Skill->SkillID);
        Listed++;
    }
    LogMessageFormat(LOG_LEVEL_ERROR, "Bot buff skill candidates: %s", Candidates);
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Bot ready: name=%s world=%d waypoints=%d buffs=%d first=%dmin cycle=%dmin buffdelay=%dmin linger=%ds",
        Bot.Name, Bot.WorldID, Bot.RouteCount, Bot.BuffCount, Bot.FirstMin, Bot.CycleMin, Bot.BuffDelayMin, Bot.LingerSec);
}

static Bool BotViewerReady(ClientContextRef Client, RTCharacterRef Character) {
    return Client && Client->ClientVersion == 681 && Client->Connection &&
        Client->CharacterEntity.Serial > 0 && Client->ViewChunkValid && Client->ViewRefreshTimestamp == 0 &&
        Character && Character->Info.Position.WorldID == Bot.WorldID;
}

static Bool BotInView(RTCharacterRef Bot_, RTCharacterRef Other) {
    Int32 BX = Bot_->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 BY = Bot_->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 OX = Other->Movement.PositionCurrent.X >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    Int32 OY = Other->Movement.PositionCurrent.Y >> RUNTIME_WORLD_CHUNK_SIZE_EXPONENT;
    return ABS(BX - OX) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS && ABS(BY - OY) <= SERVER_CHARACTER_CHUNK_VIEW_RADIUS;
}

static Int32 BotFindViewer(UInt32 Serial) {
    for (Int32 Index = 0; Index < Bot.ViewerCount; Index++) if (Bot.Viewers[Index] == Serial) return Index;
    return -1;
}

static Void BotSendSpawn(ServerContextRef Server, ClientContextRef Client, RTCharacterRef Character) {
    UInt8 Wire[8 + 0x9e + MAX_CHARACTER_NAME_LENGTH + 2 + 21 * RUNTIME_CHARACTER_MAX_EQUIPMENT_COUNT + 21 * 10];
    UInt32 Length = Ep42BuildCharacterSpawn(BOT_CHARACTER_INDEX, Bot.Name, Character, Wire, sizeof(Wire));
    if (Length) SocketSend(Server->ClientSocket, Client->Connection, Wire);
}

static Void BotSendDespawn(ServerContextRef Server, ClientContextRef Client) {
    S2C_DATA_CHARACTERS_DESPAWN* Notification = PacketInit(S2C_DATA_CHARACTERS_DESPAWN);
    Notification->Command = S2C_CHARACTERS_DESPAWN;
    Notification->CharacterIndex = BOT_CHARACTER_INDEX;
    Notification->DespawnType = 0x11; /* official player despawns use 0x11 or 0x12, never 0 */
    SocketSend(Server->ClientSocket, Client->Connection, Notification);
}

static ClientContextRef BotClientBySerial(ServerContextRef Server, UInt32 Serial) {
    for (Int32 C = 0; C < Server->ClientSocket->Connections.Count; C++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, C);
        ClientContextRef Client = Connection ? Connection->Userdata : NULL;
        if (Client && Client->Connection && Client->CharacterEntity.Serial == Serial) return Client;
    }
    return NULL;
}

static Void BotSendToViewers(ServerContextRef Server, Void* Packet) {
    for (Int32 Index = 0; Index < Bot.ViewerCount; Index++) {
        ClientContextRef Client = BotClientBySerial(Server, Bot.Viewers[Index]);
        if (Client) SocketSend(Server->ClientSocket, Client->Connection, Packet);
    }
}

static Void BotStartLeg(ServerContextRef Server, RTCharacterRef Character, Timestamp Now) {
    RTPosition Target = Bot.Route[Bot.RouteNext];
    Bot.RouteNext = (Bot.RouteNext + 1) % Bot.RouteCount;
    Int32 DX = Target.X - Character->Movement.PositionCurrent.X;
    Int32 DY = Target.Y - Character->Movement.PositionCurrent.Y;
    Float32 Distance = (Float32)sqrt((double)DX * DX + (double)DY * DY);
    if (Distance < 1.0f) { Bot.WaitUntil = Now + BOT_WAIT_AT_WAYPOINT_MS; return; }

    Bot.LegBegin = Character->Movement.PositionCurrent;
    Bot.LegEnd = Target;
    Bot.LegStart = Now;
    Bot.LegDuration = (Timestamp)(Distance / Character->Movement.Speed * 1000.0f);
    Bot.Walking = true;
    Character->Movement.IsMoving = true;
    Character->Movement.PositionBegin = Bot.LegBegin;
    Character->Movement.PositionEnd = Bot.LegEnd;

    S2C_DATA_MOVEMENT_BEGIN* Notification = PacketInit(S2C_DATA_MOVEMENT_BEGIN);
    Notification->Command = S2C_MOVEMENT_BEGIN;
    Notification->CharacterIndex = BOT_CHARACTER_INDEX;
    Notification->TickCount = (UInt32)Now;
    Notification->PositionBegin.X = Bot.LegBegin.X; Notification->PositionBegin.Y = Bot.LegBegin.Y;
    Notification->PositionEnd.X = Bot.LegEnd.X; Notification->PositionEnd.Y = Bot.LegEnd.Y;
    BotSendToViewers(Server, Notification);
}

static Void BotWalk(ServerContextRef Server, RTCharacterRef Character, Timestamp Now) {
    if (Bot.Walking) {
        Float32 Fraction = Bot.LegDuration ? (Float32)(Now - Bot.LegStart) / (Float32)Bot.LegDuration : 1.0f;
        if (Fraction >= 1.0f) {
            Character->Movement.PositionCurrent = Bot.LegEnd;
            Character->Movement.IsMoving = false;
            Bot.Walking = false;
            Bot.WaitUntil = Now + BOT_WAIT_AT_WAYPOINT_MS;
            S2C_DATA_MOVEMENT_END* Notification = PacketInit(S2C_DATA_MOVEMENT_END);
            Notification->Command = S2C_MOVEMENT_END;
            Notification->CharacterIndex = BOT_CHARACTER_INDEX;
            Notification->Position.X = Bot.LegEnd.X; Notification->Position.Y = Bot.LegEnd.Y;
            BotSendToViewers(Server, Notification);
        } else {
            Character->Movement.PositionCurrent.X = Bot.LegBegin.X + (Int32)((Bot.LegEnd.X - Bot.LegBegin.X) * Fraction);
            Character->Movement.PositionCurrent.Y = Bot.LegBegin.Y + (Int32)((Bot.LegEnd.Y - Bot.LegBegin.Y) * Fraction);
        }
    } else if (Bot.RouteCount > 1 && Now >= Bot.WaitUntil) {
        BotStartLeg(Server, Character, Now);
    }
}

/* Players enter and leave the bot's view like they do for each other (same chunk radius). */
static Void BotRefreshViewers(ServerContextRef Server, RTCharacterRef Character, Bool Despawning) {
    Bool Seen[BOT_MAX_VIEWERS] = { 0 };
    for (Int32 C = 0; C < Server->ClientSocket->Connections.Count; C++) {
        SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, C);
        ClientContextRef Client = Connection ? Connection->Userdata : NULL;
        if (!Client || Client->CharacterEntity.Serial == 0) continue;
        RTCharacterRef Other = RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity);
        if (!BotViewerReady(Client, Other)) continue;

        Int32 Known = BotFindViewer(Client->CharacterEntity.Serial);
        Bool Visible = !Despawning && BotInView(Character, Other);
        if (Visible && Known < 0 && Bot.ViewerCount < BOT_MAX_VIEWERS) {
            if (!Bot.StyleKnown) { Bot.Style = Other->Info.Style.RawValue; Bot.StyleKnown = true; Character->Info.Style.RawValue = Bot.Style; }
            BotSendSpawn(Server, Client, Character);
            if (Bot.HasDirection) {
                S2C_DATA_CHANGE_DIRECTION* Turn = PacketInit(S2C_DATA_CHANGE_DIRECTION);
                Turn->Command = S2C_CHANGE_DIRECTION;
                Turn->CharacterIndex = BOT_CHARACTER_INDEX;
                Turn->Direction = Bot.Direction;
                SocketSend(Server->ClientSocket, Client->Connection, Turn);
            }
            Known = Bot.ViewerCount++;
            Bot.Viewers[Known] = Client->CharacterEntity.Serial;
        } else if (!Visible && Known >= 0) {
            BotSendDespawn(Server, Client);
            Bot.Viewers[Known] = 0;
            continue;
        }
        if (Known >= 0) Seen[Known] = true;
    }

    /* Viewers that disconnected or changed world are dropped without a packet. */
    Int32 Kept = 0;
    for (Int32 Index = 0; Index < Bot.ViewerCount; Index++) {
        if (Bot.Viewers[Index] && Seen[Index]) Bot.Viewers[Kept++] = Bot.Viewers[Index];
    }
    Bot.ViewerCount = Kept;
}

/* Battle style 1..9 of a player (BattleStyle holds the low 3 bits, ExtendedBattleStyle the 4th) */
static Int32 BotTargetStyle(RTCharacterRef Target) {
    return (Int32)Target->Info.Style.BattleStyle + (Target->Info.Style.ExtendedBattleStyle ? 8 : 0);
}

/* OnlyStyle 0 = every viewer, otherwise only the viewers of that battle style */
/* During the buff burst the bot only reaches players who do not hold the buff yet (no icon flicker for the others) */
static Bool sBotSkipHolders;

static Void BotCastSkill(ServerContextRef Server, RTCharacterRef Character, RTWorldRef World, Int32 SkillID, Int32 OnlyStyle, Timestamp Now) {
    {
        RTCharacterSkillDataRef Skill = RTRuntimeGetCharacterSkillDataByID(Server->Runtime, SkillID);
        if (!Skill || Skill->SkillGroup != RUNTIME_SKILL_GROUP_BUFF) {
            LogMessageFormat(LOG_LEVEL_ERROR, "Bot buff %d skipped: unknown skill or not a buff", SkillID);
            return;
        }

        /* Recasting replaces the icon: the old one goes first (every packet reuses the builder buffer) */
        for (Int32 V = 0; V < Bot.ViewerCount; V++) {
            ClientContextRef Client = BotClientBySerial(Server, Bot.Viewers[V]);
            RTCharacterRef Target = Client ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
            if (!Target || (OnlyStyle && BotTargetStyle(Target) != OnlyStyle)) continue;
            if (sBotSkipHolders || !RTBuffListHas(&Target->BuffList, Skill->SkillID)) continue;
            S2C_DATA_REMOVE_BUFF* Removed = PacketInit(S2C_DATA_REMOVE_BUFF);
            Removed->Command = S2C_REMOVE_BUFF;
            Removed->Result = 1;
            Removed->CharacterIndex = Client->CharacterIndex;
            Removed->SkillIndex = (UInt32)Skill->SkillID;
            BroadcastToWorld(Server, World, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Removed);
        }

        Int32 Duration = RTBuffCalculateDuration(Skill, Bot.BuffLevel);
        S2C_DATA_NFY_SKILL_TO_TARGET_BUFF* Notification = PacketInit(S2C_DATA_NFY_SKILL_TO_TARGET_BUFF);
        Notification->Command = S2C_NFY_SKILL_TO_TARGET_BUFF;
        Notification->CharacterIndex = BOT_CHARACTER_INDEX;
        Notification->SkillIndex = Skill->SkillID;
        Notification->SkillLevel = (Int16)Bot.BuffLevel;
        Notification->Unknown1 = 0;
        Int32 Targets = 0;

        for (Int32 V = 0; V < Bot.ViewerCount; V++) {
            ClientContextRef Client = BotClientBySerial(Server, Bot.Viewers[V]);
            RTCharacterRef Target = Client ? RTRuntimeGetCharacter(Server->Runtime, Client->CharacterEntity) : NULL;
            if (!Target || (OnlyStyle && BotTargetStyle(Target) != OnlyStyle)) continue;
            if (sBotSkipHolders && RTBuffListHas(&Target->BuffList, Skill->SkillID)) continue;
            if (RTBuffListAdd(&Target->BuffList, Skill, Bot.BuffLevel, Now)) {
                RTBuffListFind(&Target->BuffList, Skill->SkillID)->CasterIndex = BOT_CHARACTER_INDEX;
                RTCharacterInitializeAttributes(Server->Runtime, Target);
                Target->SyncMask |= RUNTIME_CHARACTER_SYNC_INFO;
            }
            S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET* Item = PacketAppendStruct(S2C_DATA_SKILL_TO_TARGET_BUFF_TARGET);
            Item->TargetIndex = Client->CharacterIndex;
            Item->TargetType = RUNTIME_ENTITY_TYPE_CHARACTER;
            Item->Result = 1;
            Item->Duration = (UInt64)Duration;
            Targets++;
        }
        if (!Targets) return;
        Notification->TargetCount = (Int8)Targets;
        PacketAppendMemory(100);
        BroadcastToWorld(Server, World, kEntityNull, Character->Movement.PositionCurrent.X, Character->Movement.PositionCurrent.Y, Notification);
    }
}

static Void BotCastBuffs(ServerContextRef Server, RTCharacterRef Character, Timestamp Now) {
    if (!Bot.ViewerCount) return;
    RTWorldRef World = RTRuntimeGetWorldByID(Server->Runtime, Bot.WorldID);
    if (!World) return;

    for (Int32 Index = 0; Index < Bot.BuffCount; Index++) BotCastSkill(Server, Character, World, Bot.Buffs[Index], 0, Now);

    /* Class buffs: each group lists one skill per battle style (index = style - 1), cast only on that style */
    for (Int32 Group = 0; Group < Bot.ClassGroupCount; Group++) {
        for (Int32 Style = 1; Style <= BOT_CLASS_STYLES; Style++) {
            Int32 SkillID = Bot.ClassBuffs[Group][Style - 1];
            if (SkillID) BotCastSkill(Server, Character, World, SkillID, Style, Now);
        }
    }
}

/* "bom dia" 05-11h, "boa tarde" 12-17h, "boa noite" otherwise, at the configured UTC offset. */
static CString BotGreeting(Bool Capital) {
    time_t Wall = time(NULL) + (time_t)Bot.UtcOffset * 3600;
    struct tm Local;
#ifdef _WIN32
    gmtime_s(&Local, &Wall);
#else
    gmtime_r(&Wall, &Local);
#endif
    Int32 Hour = Local.tm_hour;
    if (Hour >= 5 && Hour < 12) return Capital ? "Bom dia" : "bom dia";
    if (Hour >= 12 && Hour < 18) return Capital ? "Boa tarde" : "boa tarde";
    return Capital ? "Boa noite" : "boa noite";
}

/* One line in the channel shout (S2C 394). The text is UTF-8 here and CP1252 on the wire.
   EP42 payload as the client sends it (captured /l): UInt16 length, FE FE A0 + 2 bytes (seen 1B 22 and 18 20), text, three zero bytes. */
static Void BotShout(ServerContextRef Server, CString Text) {
    UInt8 Line[300];
    Int32 Length = 0;
    for (CString Cursor = Text; *Cursor && Length < (Int32)sizeof(Line) - 1; Cursor++) {
        UInt8 Byte = (UInt8)*Cursor;
        if (Byte < 0x80 || Bot.RawUtf8) Line[Length++] = Byte;
        else if ((Byte & 0xE0) == 0xC0 && (Cursor[1] & 0xC0) == 0x80) {
            UInt32 Code = ((UInt32)(Byte & 0x1F) << 6) | ((UInt8)Cursor[1] & 0x3F);
            Line[Length++] = Code < 0x100 ? (UInt8)Code : '?';
            Cursor++;
        }
        else Line[Length++] = '?';
    }

    /* Probe modes (test shouts only): 1 = the receiver's own index and name (a copy of its own /l echo), 2 = its index with the bot name */
    for (Int32 Pass = 0; Pass < (Bot.ProbeMode ? Server->ClientSocket->Connections.Count : 1); Pass++) {
        ClientContextRef Receiver = NULL;
        if (Bot.ProbeMode) {
            SocketConnectionRef Connection = ArrayGetElementAtIndex(&Server->ClientSocket->Connections, Pass);
            Receiver = Connection ? Connection->Userdata : NULL;
            if (!Receiver || Receiver->CharacterEntity.Serial < 1) continue;
        }
        CString Name = (Receiver && Bot.ProbeMode == 1) ? Receiver->CharacterName : Bot.Name;
        UInt32 Index = Receiver ? Receiver->CharacterIndex : BOT_CHARACTER_INDEX;
        UInt8 NameLength = (UInt8)strnlen(Name, MAX_CHARACTER_NAME_LENGTH);
        UInt16 PayloadLength = (UInt16)(2 + 5 + Length + 3);
        UInt16 Inner = (UInt16)(5 + Length);
        S2C_DATA_NFY_MESSAGE_SHOUT* Notification = PacketInit(S2C_DATA_NFY_MESSAGE_SHOUT);
        Notification->Command = S2C_NFY_MESSAGE_SHOUT;
        Notification->CharacterIndex = Index;
        Notification->SenderNation = 1; /* Official S2C 394 capture 20261030-232402. */
        Notification->NameLength = NameLength;
        Notification->PayloadLength = PayloadLength;
        PacketAppendMemoryCopy(Name, NameLength);
        UInt8* Payload = PacketAppendMemory(PayloadLength);
        memset(Payload, 0, PayloadLength);
        memcpy(Payload, &Inner, 2);
        Payload[2] = 0xFE; Payload[3] = 0xFE; Payload[4] = 0xA0; Payload[5] = 0x1B; Payload[6] = 0x22;
        memcpy(Payload + 7, Line, Length);
        CString LogShout = (ServerOptionsGet()->LogShout ? "1" : "0");
        if (LogShout && strcmp(LogShout, "1") == 0) {
            Char Hex[160 * 3 + 1] = { 0 };
            Int32 Dump = MIN((Int32)Notification->Signature.Length, 160);
            for (Int32 Byte = 0; Byte < Dump; Byte++) snprintf(Hex + Byte * 3, 4, "%02x ", ((UInt8*)Notification)[Byte]);
            LogMessageFormat(LOG_LEVEL_ERROR, "BOT shout notification mode=%d %d bytes: %s", Bot.ProbeMode, (Int32)Notification->Signature.Length, Hex);
        }
        if (Receiver) SocketSend(Server->ClientSocket, Receiver->Connection, Notification);
        else BroadcastToServer(Server, Notification);
    }
}

static Void BotAnnounce(ServerContextRef Server, Int32 Step) {
    static const CString Labels[3] = { "7 minutos", "3 minutos", "60 segundos" };
    Char Line[256];
    snprintf(Line, sizeof(Line), "$2#Olá %s, senhores, Buff do GM em Tundra daqui a %s.", BotGreeting(false), Labels[Step]);
    BotShout(Server, Line);
    BotShout(Server, "$2#Não percam!");
}

static Void BotStartSession(ServerContextRef Server, Timestamp Now) {
    RTRuntimeRef Runtime = Server->Runtime;
    if (!Bot.EntityCreated) {
        RTCharacterRef Created = RTRuntimeCreateCharacter(Runtime);
        Bot.Entity = Created->ID;
        Bot.EntityCreated = true;
    }
    RTCharacterRef Character = RTRuntimeGetCharacter(Runtime, Bot.Entity);
    memset(&Character->Info, 0, sizeof(Character->Info));
    memset(&Character->Attributes, 0, sizeof(Character->Attributes));
    Character->CharacterIndex = BOT_CHARACTER_INDEX;
    Character->Info.Level[RUNTIME_CHARACTER_LEVEL_BASIC].Level = 200;
    Character->Info.Style.RawValue = Bot.Style;
    memset(&Character->EquipmentInfo, 0, sizeof(Character->EquipmentInfo));
    if (Bot.CloneID > 0) {
        // Dress the bot like a saved character: style, level, stats and the equipment other players see
        struct _RTCharacterInfo Info;
        struct _RTCharacterEquipmentInfo Equipment;
        if (CharacterTemplateLoad(Bot.CloneID, &Info, &Equipment)) {
            Character->Info = Info;
            Character->EquipmentInfo = Equipment;
            Bot.Style = Info.Style.RawValue;
            Bot.StyleKnown = true;
            LogMessageFormat(LOG_LEVEL_CONNECTION, "Bot looks copied from character %d (%d equipped items)", Bot.CloneID, (Int32)Equipment.Count);
        } else {
            LogMessageFormat(LOG_LEVEL_WARNING, "Bot: character %d could not be copied, using the default look", Bot.CloneID);
        }
    }
    Character->Info.Position.WorldID = Bot.WorldID;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_MAX] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_HP_CURRENT] = (Int32)ServerOptionsGet()->BotHealth;
    Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_MAX] = Character->Attributes.Values[RUNTIME_ATTRIBUTE_MP_CURRENT] = (Int32)ServerOptionsGet()->BotMana;
    RTMovementInitialize(Runtime, &Character->Movement, Bot.Route[0].X, Bot.Route[0].Y, RUNTIME_MOVEMENT_SPEED_BASE, 0);

    Bot.RouteNext = Bot.RouteCount > 1 ? 1 : 0;
    Bot.Walking = false;
    Bot.WaitUntil = Now + BOT_WAIT_AT_WAYPOINT_MS;
    Bot.ViewerCount = 0;
    Bot.BuffAt = Now + (Timestamp)Bot.BuffDelayMin * 60 * 1000;
    Bot.SessionEnd = Bot.BuffAt + (Timestamp)Bot.LingerSec * 1000;
    Bot.BuffCast = false;
    Bot.NextBuff = 0;
    Bot.FarewellSent = false;
    Bot.Active = true;
    LogMessageFormat(LOG_LEVEL_CONNECTION, "Bot session started: %s, buff in %d min, leaves %d s later", Bot.Name, Bot.BuffDelayMin, Bot.LingerSec);
}

Void BotPresenceUpdate(ServerContextRef Server) {
    if (!Bot.Initialized) BotInitialize(Server);
    if (!Bot.Enabled) return;

    Timestamp Now = GetMonotonicMilliseconds();
    if (Now - Bot.LastTick < BOT_TICK_MS) return;
    Bot.LastTick = Now;

    /* Diagnostic: a fixed shout every N seconds, independent of the cycle (Bot.TestShoutSec, off by default) */
    if (Bot.TestShoutMs > 0 && Now >= Bot.NextTestShout) {
        Bot.NextTestShout = Now + (Timestamp)Bot.TestShoutMs;
        /* Encoding probe: A = ASCII only, B = accents as CP1252 (what the announcements use), C = accents as raw UTF-8 */
        static Int32 Variant;
        CString Text = "Teste A: Ola, nao percam";
        if (Variant == 1) Text = "Teste B: Olá, não percam";
        if (Variant == 2) { Bot.RawUtf8 = true; Text = "Teste C: Olá, não percam"; }
        if (Variant == 3) { Bot.ProbeMode = 1; Text = "Teste D: indice e nome do receptor"; }
        if (Variant == 4) { Bot.ProbeMode = 2; Text = "Teste E: indice do receptor, nome do bot"; }
        BotShout(Server, Text);
        Bot.RawUtf8 = false;
        Bot.ProbeMode = 0;
        Variant = (Variant + 1) % 5;
    }

    /* Test control without restarting the channel: write "leave" or "enter" in the file (Bot.ControlFile, default /tmp/cabal-bot-control);
       it is read and removed. "leave" makes the bot disappear like the end of a session, "enter" starts a new session right away. */
    {
        CString Control = ServerOptionsGet()->BotControlFile;
        FILE* File = fopen(Control && *Control ? Control : "/tmp/cabal-bot-control", "r");
        if (File) {
            Char Command[16] = { 0 };
            if (fgets(Command, sizeof(Command), File)) { /* ok */ }
            fclose(File);
            remove(Control && *Control ? Control : "/tmp/cabal-bot-control");
            if (strncmp(Command, "leave", 5) == 0 && Bot.Active) {
                RTCharacterRef BotCharacter = RTRuntimeGetCharacter(Server->Runtime, Bot.Entity);
                BotRefreshViewers(Server, BotCharacter, true);
                Bot.Active = false;
                Bot.NextAppear = Now + (Timestamp)Bot.CycleMin * 60 * 1000;
                LogMessage(LOG_LEVEL_CONNECTION, "Bot left by the control file");
            } else if (strncmp(Command, "enter", 5) == 0 && !Bot.Active) {
                memset(Bot.Announced, 0, sizeof(Bot.Announced));
                BotStartSession(Server, Now);
                LogMessage(LOG_LEVEL_CONNECTION, "Bot entered by the control file");
            }
        }
    }

    if (!Bot.Active) {
        if (!Bot.NextAppear) Bot.NextAppear = Now + (Timestamp)Bot.FirstMin * 60 * 1000;
        if (Now >= Bot.NextAppear) {
            Bot.NextAppear = Now + (Timestamp)Bot.CycleMin * 60 * 1000;
            memset(Bot.Announced, 0, sizeof(Bot.Announced));
            BotStartSession(Server, Now);
        }
        return;
    }

    RTCharacterRef Character = RTRuntimeGetCharacter(Server->Runtime, Bot.Entity);

    /* The bot is already in the map during the countdown: shouts at 7 min, 3 min and 60 s before the buff.
       When several are already due (short delay), only the nearest is sent. */
    if (!Bot.BuffCast) {
        static const Timestamp Thresholds[3] = { 7 * 60 * 1000, 3 * 60 * 1000, 60 * 1000 };
        Timestamp Remaining = Bot.BuffAt > Now ? Bot.BuffAt - Now : 0;
        for (Int32 Step = 2; Step >= 0; Step--) {
            if (Remaining > Thresholds[Step] || Bot.Announced[Step]) continue;
            for (Int32 Mark = 0; Mark <= Step; Mark++) Bot.Announced[Mark] = true;
            if (Remaining > 0) BotAnnounce(Server, Step);
            break;
        }
    }

    if (!Bot.FarewellSent && Now + BOT_FAREWELL_LEAD_MS >= Bot.SessionEnd) {
        Bot.FarewellSent = true;
        Char Line[256];
        snprintf(Line, sizeof(Line), "$2#%s a todos! Obrigado por jogarem em nosso servidor. Até a próxima!", BotGreeting(true));
        BotShout(Server, Line);
    }
    if (Now >= Bot.SessionEnd) {
        BotRefreshViewers(Server, Character, true);
        Bot.Active = false;
        LogMessage(LOG_LEVEL_CONNECTION, "Bot session ended");
        return;
    }

    BotWalk(Server, Character, Now);
    BotRefreshViewers(Server, Character, false);
    if (Bot.BuffTestMs > 0 && Now >= Bot.NextBuff) {
        Bot.NextBuff = Now + (Timestamp)Bot.BuffTestMs;
        BotCastBuffs(Server, Character, Now);
    }
    if (Bot.BuffBurstMs > 0) {
        if (Now >= Bot.BuffAt && Now < Bot.BuffAt + (Timestamp)Bot.BuffBurstMs && Now >= Bot.NextBuff) {
            Bot.BuffCast = true;
            Bot.NextBuff = Now + 1000;
            sBotSkipHolders = true;
            BotCastBuffs(Server, Character, Now);
            sBotSkipHolders = false;
        }
    } else if (!Bot.BuffCast && Now >= Bot.BuffAt) {
        Bot.BuffCast = true;
        BotCastBuffs(Server, Character, Now);
    }
}
